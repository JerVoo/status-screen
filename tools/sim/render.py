#!/usr/bin/python3
"""Renders every demo screen of the bridge (bridge/bliep/demo.py) with the host simulator into docs/screens/*.png.

    make -C tools/sim          # once, after a firmware build (needs firmware/managed_components)
    /usr/bin/python3 tools/sim/render.py
"""

from __future__ import annotations

import json
import struct
import subprocess
import sys
import tempfile
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SIM = ROOT / "tools" / "sim" / "build" / "sim"
OUT = ROOT / "docs" / "screens"
WARM_UP_MS = 5000  # the board shows "connected" first; the screen under test comes after it
SHOW_MS = 1500

sys.path.insert(0, str(ROOT / "bridge"))
from bliep import demo  # noqa: E402
from bliep.config import DEFAULTS  # noqa: E402

# Board-only states: link mode and the inputs with their wait times (after the warm-up when connected)
SPECIAL = {
    "connect": ("n", [("connect", 300)]),
    "connect_lost": ("l", [("connect_lost", 300)]),
    "connected": ("c", [("connected", 600)]),
    "update_running": ("c", [("update:0:42", 1200)]),
    "update_done": ("c", [("update:0:96", 300), ("update:1:100", 1200)]),
    "update_failed": ("c", [("update:0:58", 300), ("update:2:58", 1200)]),
    "snake": ("c", [("overview", 600), ("taps:100:120:5", 1500)]),  # five taps on the clock: the hidden game
}


def write_png(ppm: Path, png: Path) -> None:
    _, _, rest = ppm.read_bytes().partition(b"\n")
    size, _, rest = rest.partition(b"\n")
    _, _, pixels = rest.partition(b"\n")
    width, height = map(int, size.split())
    rows = b"".join(b"\0" + pixels[y * width * 3:(y + 1) * width * 3] for y in range(height))

    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    png.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                    + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def render(name: str, mode: str, inputs: list[tuple[str, int]], work: Path) -> None:
    args = [str(SIM), mode]
    for index, (source, wait) in enumerate(inputs):
        args += [source, str(work / f"{name}-{index}.ppm"), str(wait)]
    subprocess.run(args, check=True)
    write_png(work / f"{name}-{len(inputs) - 1}.ppm", OUT / f"{name}.png")


def main() -> None:
    if not SIM.exists():
        sys.exit(f"{SIM} ontbreekt: draai eerst make -C tools/sim")
    OUT.mkdir(parents=True, exist_ok=True)
    now = time.time()
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        frames = {}
        for name in demo.SCREENS:
            frames[name] = work / f"{name}.json"
            frames[name].write_text(json.dumps(demo.frame_for(name, DEFAULTS, now), ensure_ascii=False))
        warm_up = (str(frames["sessions"]), WARM_UP_MS)
        for name, (mode, steps) in SPECIAL.items():
            inputs = [(str(frames[source]) if source in frames else source, wait) for source, wait in steps]
            render(name, mode, [warm_up, *inputs] if mode == "c" else inputs, work)
        for name in demo.SCREENS:
            if name not in SPECIAL:
                render(name, "c", [warm_up, (str(frames[name]), SHOW_MS)], work)
    print(f"{len(list(OUT.glob('*.png')))} schermen in {OUT}")


if __name__ == "__main__":
    main()
