#!/usr/bin/env python3
"""
make_blender_addon.py

Packs the Blender scripts and the converters they need into one add-on, the Madnight tab.

Usage:
    python3 make_blender_addon.py [madnight_blender.zip]

Install the .zip in Blender with Edit > Preferences > Add-ons > Install from Disk.
"""

import sys
import zipfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
FILES = ("blender_animbin.py", "blender_colbin.py", "blender_obj_skeleton_exporter.py", "blender_split_mesh.py",
         "levelbin_converter.py", "obj-to-meshbin.py", "scenebin_converter.py")


def main():
    if len(sys.argv) > 2 or "-h" in sys.argv or "--help" in sys.argv:
        sys.exit(__doc__.strip())
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "madnight_blender.zip")
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as f:
        f.write(TOOLS / "blender_addon" / "__init__.py", "madnight/__init__.py")
        for name in FILES:
            f.write(TOOLS / name, "madnight/" + name)
    print(f"Wrote {out}")


if __name__ == "__main__":
    main()
