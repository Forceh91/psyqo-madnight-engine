#!/usr/bin/env python3
"""Pack a directory of assets into the image the engine loads them from.

For a PCDRV build, which reads the image straight off the host:

    python3 tools/make_image.py assets build/game.bin

With --exe, a bootable disc: a .bin with the program on it, and its .cue.
Build the program without PCDRV for this one.

    python3 tools/make_image.py assets build/game.cue --exe game.ps-exe

Every file under the directory goes in, named by its path relative to it, such as
MODELS/HALL.MB. That is the name to give the engine's Load functions. Files are stored
uncompressed.

The license sectors of the disc are left blank, so it is for emulators and for consoles that
boot burned discs. The formats are described in
https://psx-spx.consoledev.net/dev/ps1/cdr/cdromformat/
"""

import argparse
import functools
import os
import struct
import sys

RAW = 2352
DATA = 2048
HEADER = 24  # sync, header and subheader of a mode 2 form 1 sector
PREGAP = 150  # sectors: two seconds
TAIL = 9000  # blank sectors at the end of a disc, two minutes, as pcsx-redux's authoring tool does
SYNC = b"\0" + b"\xff" * 10 + b"\0"

# ArchiveHelper looks for the archive at sector 23, right after the root directory.
VOLUME, TERMINATOR, PATHS, ROOT, ARCHIVE = 16, 17, 18, 22, 23

END_OF_RECORD, DATA_SECTOR, END_OF_FILE = 0x01, 0x08, 0x80
LAST = DATA_SECTOR | END_OF_RECORD | END_OF_FILE

SYSTEM_CNF = b"BOOT = cdrom:\\PSX.EXE;1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFF00\r\n"


def sectors_for(size):
    return (size + DATA - 1) // DATA


# The archive


def djb_hash(name):
    h = 5381
    for c in name.encode():
        h = ((h << 5) + h ^ c) & 0xFFFFFFFFFFFFFFFF
    return h


def find_files(root):
    files = []
    for directory, subdirectories, names in os.walk(root):
        # Skip what the system leaves behind, such as .DS_Store.
        subdirectories[:] = [name for name in subdirectories if not name.startswith(".")]
        for name in names:
            if not name.startswith("."):
                path = os.path.join(directory, name)
                files.append((os.path.relpath(path, root).replace(os.sep, "/"), path))
    return sorted(files)


def make_archive(root, can_be_empty=False):
    files = find_files(root)
    if not files:
        if not can_be_empty:
            sys.exit("no files in %s" % root)
        print("no files in %s, only the program goes on the disc" % root)
    index_sectors = sectors_for((len(files) + 1) * 16)
    sector = ARCHIVE + index_sectors
    entries = {}
    blobs = []
    for name, path in files:
        with open(path, "rb") as f:
            data = f.read()
        count = sectors_for(len(data))
        if not data:
            sys.exit("%s is empty" % name)
        if len(data) >= 1 << 21 or count >= 1 << 10:
            sys.exit("%s is too big for an archive entry" % name)
        if sector >= 1 << 19:
            sys.exit("too much data for one archive")
        h = djb_hash(name)
        if h in entries:
            sys.exit("%s has the same hash as another file, rename it" % name)
        # The size with no padding, then the sector and the count. Method 0: stored.
        entries[h] = (len(data), sector | count << 19)
        blobs.append(data.ljust(count * DATA, b"\0"))
        print("%-24s %7d bytes at sector %d" % (name, len(data), sector))
        sector += count

    index = b"PSX-ARC1" + struct.pack("<II", len(files), sector)
    for h in sorted(entries):
        index += struct.pack("<QII", h, *entries[h])
    return index.ljust(index_sectors * DATA, b"\0") + b"".join(blobs)


# The sectors of a disc


def edc_table():
    table = []
    for value in range(256):
        for _ in range(8):
            value = value >> 1 ^ (0xD8018001 if value & 1 else 0)
        table.append(value)
    return table


EDC = edc_table()

# Multiplication by 2 in the field the error correction works in, and division by 3.
DOUBLE = [value << 1 ^ (0x11D if value & 0x80 else 0) for value in range(256)]
THIRD = [0] * 256
for _value in range(256):
    THIRD[_value ^ DOUBLE[_value]] = _value


def edc(data):
    """The checksum that tells whether a sector was read correctly."""
    value = 0
    for byte in data:
        value = value >> 8 ^ EDC[(value ^ byte) & 0xFF]
    return struct.pack("<I", value)


def parity(block, count, length, first_step, step):
    """Two correction bytes for each of `count` interleaved groups."""
    size = count * length
    low, high = bytearray(count), bytearray(count)
    for group in range(count):
        index = (group >> 1) * first_step + (group & 1)
        weighted = total = 0
        for _ in range(length):
            byte = block[index]
            index += step
            if index >= size:
                index -= size
            weighted = DOUBLE[weighted ^ byte]
            total ^= byte
        weighted = THIRD[DOUBLE[weighted] ^ total]
        low[group] = weighted
        high[group] = weighted ^ total
    return bytes(low + high)


def bcd(value):
    return value // 10 << 4 | value % 10


@functools.lru_cache(maxsize=16)
def protect(data, submode):
    """What follows the header: subheader, data, checksum and correction codes."""
    body = bytes((0, 0, submode, 0)) * 2 + data
    body += edc(body)
    # The header doesn't take part in the correction codes: it counts as 0.
    block = bytes(4) + body
    block += parity(block, 86, 24, 2, 86)
    block += parity(block, 52, 43, 86, 88)
    return block[4:]


def disc_sector(lba, data, submode):
    """One mode 2 form 1 sector: 2048 bytes in, 2352 out."""
    time = lba + PREGAP
    header = bytes((bcd(time // 75 // 60), bcd(time // 75 % 60), bcd(time % 75), 2))
    return SYNC + header + protect(data, submode)


# The file system of a disc


def both16(value):
    return struct.pack("<H", value) + struct.pack(">H", value)


def both32(value):
    return struct.pack("<I", value) + struct.pack(">I", value)


def record(name, lba, size, directory=False, extra=True):
    """One directory entry."""
    entry = both32(lba) + both32(size) + bytes(7)
    entry += bytes((2 if directory else 0, 0, 0)) + both16(1)
    entry += bytes((len(name),)) + name
    if len(name) % 2 == 0:
        entry += b"\0"
    if extra:
        entry += struct.pack(">HHH", 0, 0, 0x8D55 if directory else 0x0D55)
        entry += b"XA" + bytes(6)
    return bytes((len(entry) + 2, 0)) + entry


def volume_descriptor(sectors, path_size, volume_id):
    volume = b"\x01CD001\x01\0" + b"PLAYSTATION".ljust(32) + volume_id.ljust(32) + bytes(8)
    volume += both32(sectors) + bytes(32) + both16(1) + both16(1)
    volume += both16(DATA) + both32(path_size)
    volume += struct.pack("<II", PATHS, PATHS + 1)
    volume += struct.pack(">II", PATHS + 2, PATHS + 3)
    volume += record(b"\0", ROOT, DATA, directory=True, extra=False)
    volume += b" " * 128 * 3 + b"PLAYSTATION".ljust(128) + b" " * 37 * 3
    volume += (b"0" * 16 + b"\0") * 4 + b"\x01"
    return volume.ljust(0x400, b"\0") + b"CD-XA001"


def make_disc(archive, exe, volume_id):
    # The archive has to come first, to be where the engine looks for it.
    files = [(b"ASSETS.DAT", archive), (b"SYSTEM.CNF", SYSTEM_CNF), (b"PSX.EXE", exe)]
    places = {}
    lba = ARCHIVE
    for name, data in files:
        places[name] = lba
        lba += sectors_for(len(data))

    directory = record(b"\0", ROOT, DATA, directory=True)
    directory += record(b"\x01", ROOT, DATA, directory=True)
    for name, data in sorted(files):
        directory += record(name + b";1", places[name], len(data))

    image = []

    def put(data, submode=DATA_SECTOR):
        image.append(disc_sector(len(image), data.ljust(DATA, b"\0"), submode))

    for _ in range(VOLUME):
        put(b"")
    little = struct.pack("<BBIH", 1, 0, ROOT, 1) + b"\0\0"
    big = struct.pack(">BBIH", 1, 0, ROOT, 1) + b"\0\0"
    put(volume_descriptor(lba + TAIL, len(little), volume_id), DATA_SECTOR | END_OF_RECORD)
    put(b"\xffCD001\x01", LAST)
    for table in (little, little, big, big):
        put(table, LAST)
    put(directory, LAST)
    for _, data in files:
        for start in range(0, len(data), DATA):
            put(data[start : start + DATA], LAST if start + DATA >= len(data) else DATA_SECTOR)
    for _ in range(TAIL):
        put(b"")
    return b"".join(image)


def make_host_image(archive):
    """Only what a PCDRV build reads: the sectors' data, with no checksums."""
    image = bytearray(ARCHIVE * RAW)
    for start in range(0, len(archive), DATA):
        image += bytes(HEADER) + archive[start : start + DATA] + bytes(RAW - HEADER - DATA)
    return image


def main():
    parser = argparse.ArgumentParser(
        description="Pack a directory of assets into the image the engine loads them from."
    )
    parser.add_argument("assets", help="the directory to pack")
    parser.add_argument("output", help="the .bin to write, or with --exe the .cue")
    parser.add_argument("--exe", help="make a bootable disc with this .ps-exe on it")
    args = parser.parse_args()

    base, extension = os.path.splitext(args.output)
    if extension != (".cue" if args.exe else ".bin"):
        parser.error("the output is a .bin, or with --exe a .cue")

    exe = b""
    if args.exe:
        with open(args.exe, "rb") as f:
            exe = f.read()
        if not exe.startswith(b"PS-X EXE"):
            sys.exit("%s is not a .ps-exe" % args.exe)

    archive = make_archive(args.assets, can_be_empty=bool(args.exe))
    os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
    if args.exe:
        name = os.path.basename(base)
        volume_id = "".join(c if c.isascii() and c.isalnum() else "_" for c in name.upper())
        image = make_disc(archive, exe, volume_id[:32].encode())
        with open(args.output, "w", encoding="utf-8") as f:
            f.write('FILE "%s.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n' % name)
    else:
        image = make_host_image(archive)
    with open(base + ".bin", "wb") as f:
        f.write(image)


if __name__ == "__main__":
    main()
