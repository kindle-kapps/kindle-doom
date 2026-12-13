#!/usr/bin/env python3
"""Build a static Kindle executable with Zig 0.15.2 on Windows or Linux."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess


ROOT = Path(__file__).resolve().parent
SOURCE = ROOT / "doomgeneric"
TARGETS = {"armel": "arm-linux-musleabi", "armhf": "arm-linux-musleabihf"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zig", default="zig", help="path to Zig 0.15.2")
    parser.add_argument("abi", choices=(*TARGETS, "all"))
    args = parser.parse_args()
    zig = str(Path(args.zig).resolve()) if Path(args.zig).is_file() else args.zig
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)

    # Keep the engine source list shared with the upstream Makefile.
    makefile = (SOURCE / "Makefile").read_text(encoding="utf-8")
    objects = re.search(r"^SRC_DOOM\s*=\s*(.+)$", makefile, re.M).group(1).split()
    sources = [obj.removesuffix(".o") + ".c" for obj in objects
               if obj not in {"gmplay.o", "doomgeneric_xlib.o"}]
    sources += ["kindle_fb.c", "kindle_touch.c", "doomgeneric_kindle.c"]
    env = os.environ.copy()
    env["ZIG_GLOBAL_CACHE_DIR"] = str(dist / ".zig-cache")
    flags = [
        "-static", "-s", "-O2", "-g0", "-Wl,--gc-sections", "-std=gnu11",
        "-DNORMALUNIX", "-DLINUX", "-D_DEFAULT_SOURCE", "-DKINDLE_APPS",
        "-DDOOMGENERIC_RESX=320", "-DDOOMGENERIC_RESY=200",
        "-ffunction-sections", "-fdata-sections", "-fwrapv", "-fno-strict-aliasing",
    ]
    abis = TARGETS if args.abi == "all" else [args.abi]
    for abi in abis:
        output = dist / f"kindle-doom-{abi}"
        subprocess.run(
            [zig, "cc", "-target", TARGETS[abi], "-mcpu=cortex_a9",
             *flags, *sources, "-lm", "-o", str(output)],
            cwd=SOURCE, env=env, check=True,
        )
        digest = hashlib.sha256(output.read_bytes()).hexdigest()
        output.with_suffix(".sha256").write_text(
            f"{digest}  {output.name}\n", encoding="ascii", newline="\n",
        )
        print(f"{output.name}: {output.stat().st_size} bytes, SHA-256 {digest}")


if __name__ == "__main__":
    main()
