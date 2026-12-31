#!/usr/bin/env python3
"""
scenebin_converter.py

Converts a human-editable scene manifest source file into the binary
SCENEBIN format described in SCENEBIN.md.

Source format (plain text, one entry per line):

    # comments and blank lines are ignored
    vag SFX/FCNTNA.VAG
    texture TEXTURES/LOGO.TIM 320 0 0 240
    texture_extra TEXTURES/SMS.TIM 320 0 0 240 1
    texture UI/CS_UI.TIM 320 129 0 241
    object MODELS/SBSKT.MB
    object MODELS/SCART.MB
    animation_keep ANIMS/PLAYER.AB

Usage:
    python scenebin_converter.py source.txt output.bin --asset-root assets/
"""

import argparse
import struct
import sys
from pathlib import Path

# Must match LoadFileType in C++. SCENE (255) is omitted because authoring nested
# scenes is not implemented here yet; both SceneLoader::LoadScene and
# FileLoader::LoadFiles already handle SCENE entries.
TYPE_MAP = {
    "object": 0,
    "texture": 1,
    "mod_file": 2,
    "animation": 3,
    "colbin": 4,
    "vag": 5,
	"texture_extra": 6,
	"font": 7,
    "level": 8,
    "animation_keep": 9,
}

MAX_ARCHIVE_FILE_NAME_LEN = 255  # keep in sync with the C++ constant

VRAM_WIDTH = 1024
VRAM_HEIGHT = 512

# keep in sync with TIM_POSITION_FROM_FILE in texture_manager.hh. 0 is a real
# coordinate, so the sentinel has to be one VRAM can never hold.
POSITION_FROM_FILE = 0xFFFF
POSITION_FROM_FILE_KEYWORD = "auto"

MAGIC = b"SCENEBIN"
VERSION = 2  # keep in sync with SCENEBIN_VERSION in scene_loader.hh
MAX_ENTRIES = 0xFFFF  # fileCount is a uint16_t


class SourceError(Exception):
    """Raised for problems in the human-editable source file."""


def parse_source(path: Path):
    entries = []

    with path.open("r", encoding="utf-8") as f:
        for lineno, raw_line in enumerate(f, start=1):
            line = raw_line.strip()

            if not line or line.startswith("#"):
                continue

            fields = line.split()
            type_name = fields[0].lower()

            if type_name == "scene":
                raise SourceError(
                    f"line {lineno}: authoring 'scene' entries is not implemented "
                    f"in this converter yet (the engine loads them fine)"
                )

            if type_name not in TYPE_MAP:
                raise SourceError(
                    f"line {lineno}: unknown type '{fields[0]}' "
                    f"(expected one of: {', '.join(TYPE_MAP)})"
                )

            if len(fields) < 2:
                raise SourceError(f"line {lineno}: missing file path")

            name = fields[1]
            extra_fields = fields[2:]

            if len(name) > MAX_ARCHIVE_FILE_NAME_LEN:
                raise SourceError(
                    f"line {lineno}: name '{name}' is {len(name)} chars, "
                    f"exceeds MAX_ARCHIVE_FILE_NAME_LEN ({MAX_ARCHIVE_FILE_NAME_LEN})"
                )

            entry = {"type": type_name, "name": name, "lineno": lineno}

            if type_name == "texture" or type_name == "font":
                if len(extra_fields) != 4:
                    raise SourceError(
                        f"line {lineno}: {type_name} requires 4 extra fields "
                        f"(vramX vramY clutX clutY), got {len(extra_fields)}"
                    )
                def placement(v):
                    if v.lower() == POSITION_FROM_FILE_KEYWORD:
                        return POSITION_FROM_FILE
                    return int(v)

                try:
                    vram_x, vram_y, clut_x, clut_y = (placement(v) for v in extra_fields)
                except ValueError:
                    raise SourceError(
                        f"line {lineno}: texture coordinates must be integers "
                        f"or '{POSITION_FROM_FILE_KEYWORD}'"
                    )

                for label, val, limit in (
                    ("vramX", vram_x, VRAM_WIDTH),
                    ("clutX", clut_x, VRAM_WIDTH),
                    ("vramY", vram_y, VRAM_HEIGHT),
                    ("clutY", clut_y, VRAM_HEIGHT),
                ):
                    if val == POSITION_FROM_FILE:
                        continue
                    if not (0 <= val < limit):
                        raise SourceError(
                            f"line {lineno}: {label}={val} out of range "
                            f"(expected 0..{limit - 1})"
                        )

                entry["placement"] = (vram_x, vram_y, clut_x, clut_y)
            elif type_name == "texture_extra":
                if len(extra_fields) != 5:
                    raise SourceError(
                        f"line {lineno}: texture_extra requires 5 extra fields "
                        f"(vramX vramY clutX clutY, flag), got {len(extra_fields)}"
                    )
                def placement(v):
                    if v.lower() == POSITION_FROM_FILE_KEYWORD:
                        return POSITION_FROM_FILE
                    return int(v)

                try:
                    vram_x, vram_y, clut_x, clut_y = (
                        placement(v) for v in extra_fields[:4]
                    )
                    flag = int(extra_fields[4]) if len(extra_fields) > 4 else 0
                except ValueError:
                    raise SourceError(
                        f"line {lineno}: texture coordinates must be integers "
                        f"or '{POSITION_FROM_FILE_KEYWORD}'"
                    )

                for label, val, limit in (
                    ("vramX", vram_x, VRAM_WIDTH),
                    ("clutX", clut_x, VRAM_WIDTH),
                    ("vramY", vram_y, VRAM_HEIGHT),
                    ("clutY", clut_y, VRAM_HEIGHT),
					("flag", flag, 2)
                ):
                    if val == POSITION_FROM_FILE:
                        continue
                    if not (0 <= val < limit):
                        raise SourceError(
                            f"line {lineno}: {label}={val} out of range "
                            f"(expected 0..{limit - 1})"
                        )

                entry["placement"] = (vram_x, vram_y, clut_x, clut_y, flag)
            else:
                if extra_fields:
                    raise SourceError(
                        f"line {lineno}: '{type_name}' takes no extra fields, "
                        f"got {len(extra_fields)}"
                    )

            entries.append(entry)

    if len(entries) > MAX_ENTRIES:
        raise SourceError(
            f"too many entries ({len(entries)}), fileCount is a uint16_t, max {MAX_ENTRIES}"
        )

    # the objects in a level use the other files, so those have to load first
    entries.sort(key=lambda entry: entry["type"] == "level")

    return entries


def validate_paths(entries, asset_root: Path):
    missing = []
    for entry in entries:
        full_path = asset_root / entry["name"]
        if not full_path.exists():
            missing.append(f"line {entry['lineno']}: {full_path}")

    if missing:
        raise SourceError(
            "referenced files not found on disk:\n  " + "\n  ".join(missing)
        )


def pack_binary(entries) -> bytes:
    out = bytearray()
    out += MAGIC
    # a 0 where version 1 had its uint8_t file count marks version 2
    out += struct.pack("<BBH", 0, VERSION, len(entries))

    for entry in entries:
        type_val = TYPE_MAP[entry["type"]]
        name_bytes = entry["name"].encode("ascii")

        out += struct.pack("<BB", type_val, len(name_bytes))
        out += name_bytes

        if entry["type"] == "texture" or entry["type"] == "font":
            vram_x, vram_y, clut_x, clut_y = entry["placement"]
            out += struct.pack("<HHHH", vram_x, vram_y, clut_x, clut_y)

        if entry["type"] == "texture_extra":
            vram_x, vram_y, clut_x, clut_y, flags = entry["placement"]
            out += struct.pack("<HHHHI", vram_x, vram_y, clut_x, clut_y, flags)

    return bytes(out)


def main():
    parser = argparse.ArgumentParser(description="Convert a scene manifest source file to SCENEBIN.")
    parser.add_argument("source", type=Path, help="Path to the human-editable source file")
    parser.add_argument("output", type=Path, help="Path to write the binary SCENEBIN file")
    parser.add_argument(
        "--asset-root",
        type=Path,
        default=None,
        help="Root directory to validate referenced paths against (skipped if omitted)",
    )

    args = parser.parse_args()

    try:
        entries = parse_source(args.source)

        if args.asset_root is not None:
            validate_paths(entries, args.asset_root)

        binary = pack_binary(entries)
        args.output.write_bytes(binary)

    except SourceError as e:
        print(f"scenebin_converter: error: {e}", file=sys.stderr)
        sys.exit(1)

    print(f"Wrote {len(entries)} entries to {args.output} ({len(binary)} bytes)")


if __name__ == "__main__":
    main()
