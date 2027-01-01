#!/usr/bin/env python3
"""
levelbin_converter.py

Converts a level exported from Blender (File > Export > Madnight level) into the binary
LEVELBIN format described in docs-site/docs/guides/levelbin.md, and its meshes into meshbins.

Usage:
    python3 levelbin_converter.py store.json LEVELS/STORE.LVL --asset-root assets/

Everything is written under the asset root, the level at the path you give and each mesh at the
path the level loads it from. It prints the scenebin lines that load it all.

Make the TIMs first: each mesh's UVs are written for the size of its own texture, read from the TIM
in the asset root.
"""

import argparse
import importlib.util
import json
import struct
import sys
from pathlib import Path

MAGIC = b"LEVELBIN"
VERSION = 1
MAX_ENTRIES = 0xFFFF  # count is a uint16_t

TYPE_GAME_OBJECT = 0
TYPE_POINT_LIGHT = 1
# 2 is reserved for particle emitters

ONE_WORLD_UNIT = 128  # 1.0_ws
HALF_TURN = 1024  # 1.0_pi as a psyqo::Angle
BOX_TYPES = {"none": 0, "trigger": 1, "collision": 2}
RENDER_FLAGS = {"quick_advanced_fog": 2}  # RenderFlags in gameobject.hh
MAX_LODS = 2  # MAX_LOD_COUNT in gameobject.hh
MAX_NAME_LEN = 31  # MAX_GAMEOBJECT_NAME_LENGTH less the terminator
MAX_ARCHIVE_FILE_NAME_LEN = 255
MAX_GAME_OBJECTS = 500
MAX_POINT_LIGHTS = 8  # in lighting.hh


class LevelError(Exception):
    """Raised for problems in the exported level."""


def world(value):
    return round(value * ONE_WORLD_UNIT)


def angle(degrees):
    # -1.0_pi up to but not including 1.0_pi
    return (round(degrees / 180 * HALF_TURN) + HALF_TURN) % (2 * HALF_TURN) - HALF_TURN


def pack_string(text, limit):
    try:
        data = text.encode("ascii")
    except UnicodeEncodeError:
        raise LevelError(f"'{text}' has characters that are not ASCII")
    if len(data) > limit:
        raise LevelError(f"'{text}' is {len(data)} characters long, the most is {limit}")
    return struct.pack("<B", len(data)) + data


def pack_game_object(entry):
    lods = entry.get("lods", [])
    if len(lods) > MAX_LODS:
        raise LevelError(f"{len(lods)} LODs, the most is {MAX_LODS}")

    flags = sum(1 << RENDER_FLAGS[f] for f in entry.get("renderFlags", []))
    out = struct.pack("<3i3hHBB3iB",
                      *(world(v) for v in entry["position"]),
                      *(angle(v) for v in entry["rotation"]),
                      flags, entry.get("tag", 0), BOX_TYPES[entry.get("box", "none")],
                      *(world(v) for v in entry.get("boxSize", (0, 0, 0))),
                      len(lods))
    out += pack_string(entry["name"], MAX_NAME_LEN)
    out += pack_string(entry.get("mesh", ""), MAX_ARCHIVE_FILE_NAME_LEN)
    out += pack_string(entry.get("texture", ""), MAX_ARCHIVE_FILE_NAME_LEN)
    for lod in lods:
        out += struct.pack("<i", world(lod["distance"]))
        out += pack_string(lod["mesh"], MAX_ARCHIVE_FILE_NAME_LEN)
    # at the end, where an engine from before this skips them
    if any("colour" in lod for lod in lods):
        for lod in lods:
            out += struct.pack("<4B", *lod.get("colour", (0, 0, 0)), "colour" in lod)
    return out


def pack_point_light(entry):
    out = struct.pack("<4i4B", *(world(v) for v in entry["position"]), world(entry["radius"]), *entry["colour"],
                      entry["advanced"])
    return out + pack_string(entry.get("name", ""), MAX_NAME_LEN)


PACKERS = {"object": (TYPE_GAME_OBJECT, pack_game_object), "point_light": (TYPE_POINT_LIGHT, pack_point_light)}


def count_type(entries, name):
    return sum(entry["type"] == name for entry in entries)


def pack_level(entries):
    if len(entries) > MAX_ENTRIES:
        raise LevelError(f"{len(entries)} entries, the most is {MAX_ENTRIES}")
    if count_type(entries, "point_light") > MAX_POINT_LIGHTS:
        raise LevelError(f"{count_type(entries, 'point_light')} point lights, the engine has room for {MAX_POINT_LIGHTS}")

    out = bytearray(MAGIC + struct.pack("<BBH", VERSION, 0, len(entries)))
    for entry in entries:
        try:
            type_value, pack = PACKERS[entry["type"]]
            body = pack(entry)
        except KeyError as e:
            raise LevelError(f"{entry.get('name', '?')}: {e} is missing or not known")
        except (LevelError, struct.error) as e:
            raise LevelError(f"{entry.get('name', '?')}: {e}")
        out += struct.pack("<BBH", type_value, 0, len(body)) + body
    return bytes(out)


def load_mesh_converter():
    # the dashes in its name keep it from being a normal import
    path = Path(__file__).resolve().parent / "obj-to-meshbin.py"
    spec = importlib.util.spec_from_file_location("obj_to_meshbin", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def tim_rects(path):
    # colour mode, then where the TIM goes in VRAM as (x, y, width, height): its colours, None without
    # any, and its image
    data = path.read_bytes()
    try:
        magic, flags = struct.unpack_from("<II", data)
        if magic != 0x10:
            raise LevelError(f"{path} is not a TIM")
        offset, clut = 8, None
        if flags & 8:
            clut = struct.unpack_from("<4H", data, offset + 4)
            offset += struct.unpack_from("<I", data, offset)[0]
        return flags & 7, clut, struct.unpack_from("<4H", data, offset + 4)
    except struct.error:
        raise LevelError(f"{path} is cut short")


def tim_size(path):
    # width and height in texels
    mode, _, (_, _, width, height) = tim_rects(path)
    # the width is stored in 16 bit pixels, which hold four 4 bit texels or two 8 bit ones
    return width * {0: 4, 1: 2}.get(mode, 1), height


def texture_size(name, blender_size, asset_root):
    # the TIM is what the game loads, so its size is the one the UVs have to be in. the image in
    # Blender can be bigger
    path = asset_root / name
    if path.exists():
        width, height = tim_size(path)
        if width != height:
            print(f"Warning: {name} is {width}x{height}, meshbin UVs need a square texture")
        return width
    if blender_size > 256:
        raise LevelError(f"{name} is not in {asset_root} yet, and its image in Blender is {blender_size} wide "
                         "so it can't be used as is. Make the TIM first")
    print(f"Warning: {name} is not in {asset_root} yet, going by its {blender_size} wide image in Blender")
    return blender_size


def mesh_texture_size(mesh, sizes):
    found = {sizes[t] for t in mesh["textures"]}
    if len(found) > 1:
        raise LevelError(f"{mesh['name']} is used with textures of different sizes, and its UVs can only fit one: "
                         + ", ".join(f"{t} ({sizes[t]})" for t in mesh["textures"]))
    return found.pop() if found else 256


def convert_level(source, destination, asset_root, with_meshes=True):
    # returns the scenebin lines that load the level and everything in it
    level = json.loads(source.read_text(encoding="utf-8"))
    if level.get("version") != 1:
        raise LevelError(f"{source} is version {level.get('version')}, this tool reads version 1")
    entries, meshes = level["entries"], level["meshes"]
    data = pack_level(entries)

    if with_meshes and meshes:
        textures = {t: texture_size(t, size, asset_root) for t, size in level["textures"].items()}
        sizes = [mesh_texture_size(m, textures) for m in meshes]
        converter = load_mesh_converter()
        for mesh, size in zip(meshes, sizes):
            out = asset_root / mesh["name"]
            out.parent.mkdir(parents=True, exist_ok=True)
            converter.convert(str(source.parent / mesh["source"]), str(out), size)

    out = asset_root / destination
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)

    print(f"Wrote {len(entries)} entries ({len(data)} bytes) to {out}")
    objects = count_type(entries, "object")
    if objects > MAX_GAME_OBJECTS:
        print(f"Warning: {objects} objects, the engine has room for {MAX_GAME_OBJECTS}")
    # quick advanced fog needs the texture loaded with flag 1
    fogged = {e.get("texture") for e in entries if "quick_advanced_fog" in e.get("renderFlags", [])}
    return ([f"object {mesh['name']}" for mesh in meshes]
            + [f"texture_extra {t} auto auto auto auto 1" if t in fogged else f"texture {t} auto auto auto auto"
               for t in sorted({e["texture"] for e in entries if e.get("texture")})]
            + [f"level {destination}"])


def main():
    parser = argparse.ArgumentParser(description="Convert a level exported from Blender to LEVELBIN and meshbins.")
    parser.add_argument("source", type=Path, help="the .json written by the Blender exporter")
    parser.add_argument("destination", help="path of the level inside the asset root, e.g. LEVELS/STORE.LVL")
    parser.add_argument("--asset-root", type=Path, required=True, help="directory that becomes the archive")
    parser.add_argument("--no-meshes", action="store_true",
                        help="only write the level, for when objects moved but no mesh changed")
    args = parser.parse_args()

    try:
        lines = convert_level(args.source, args.destination, args.asset_root, not args.no_meshes)
    except (LevelError, OSError, json.JSONDecodeError) as e:
        sys.exit(f"error: {e}")

    print("\nFor the scenebin:")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
