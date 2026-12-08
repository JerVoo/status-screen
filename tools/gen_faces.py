#!/usr/bin/python3
"""Rasterises the Bliep face SVGs (design/faces) into white A8 images for LVGL.

Only the SVG subset the faces use is supported: rect, circle, ellipse and path with M/L/Q/Z,
fill and/or round stroke, and opacity. The board recolours the A8 images with the mood colour.
The blue sweat drop is split off into its own layer so it keeps its own colour.
"""

from __future__ import annotations

import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
FACES = ROOT / "design" / "faces"
OUT = ROOT / "firmware" / "main" / "assets"
SIZES = [270, 150, 116, 104, 60, 30]
SUPER = 4
VIEWBOX = 200
SEPARATE_COLOUR = "#7CC4FF"
CUTOUT_COLOUR = "#000000"
ORDER = ["idle", "working", "waiting", "happy", "party", "worried", "failed", "sleep",
         "look_left", "look_right", "blink", "yawn", "whistle", "sweat", "angry"]
NS = "{http://www.w3.org/2000/svg}"


def quad(p0, p1, p2, steps=24):
    return [((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0],
             (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1])
            for t in (i / steps for i in range(1, steps + 1))]


def parse_path(d: str) -> list[tuple[list, bool]]:
    tokens = re.findall(r"[MLQZ]|-?\d+(?:\.\d+)?", d)
    paths, points, closed, i = [], [], False, 0
    while i < len(tokens):
        cmd = tokens[i]
        i += 1
        if cmd == "M":
            if points:
                paths.append((points, closed))
            points, closed = [(float(tokens[i]), float(tokens[i + 1]))], False
            i += 2
        if cmd == "L":
            points.append((float(tokens[i]), float(tokens[i + 1])))
            i += 2
        if cmd == "Q":
            ctrl = (float(tokens[i]), float(tokens[i + 1]))
            end = (float(tokens[i + 2]), float(tokens[i + 3]))
            points += quad(points[-1], ctrl, end)
            i += 4
        if cmd == "Z":
            closed = True
    if points:
        paths.append((points, closed))
    return paths


def stroke_polyline(draw: ImageDraw.ImageDraw, pts: list, width: float, closed: bool) -> None:
    if closed:
        pts = pts + [pts[0]]
    radius = width / 2
    for a, b in zip(pts, pts[1:]):
        draw.line([a, b], fill=255, width=max(int(round(width)), 1))
    for x, y in pts:
        draw.ellipse([x - radius, y - radius, x + radius, y + radius], fill=255)


def render_element(el: ET.Element, scale: float, size: int) -> Image.Image:
    layer = Image.new("L", (size, size), 0)
    draw = ImageDraw.Draw(layer)
    tag = el.tag.replace(NS, "")
    fill = el.get("fill", "none") != "none"
    stroke = el.get("stroke") is not None
    width = float(el.get("stroke-width", 0)) * scale
    num = lambda name: float(el.get(name, 0)) * scale  # noqa: E731
    if tag == "rect":
        x, y, w, h, rx = num("x"), num("y"), num("width"), num("height"), num("rx")
        draw.rounded_rectangle([x, y, x + w, y + h], radius=rx, fill=255)
    if tag in {"circle", "ellipse"}:
        cx, cy = num("cx"), num("cy")
        rx = num("r") if tag == "circle" else num("rx")
        ry = num("r") if tag == "circle" else num("ry")
        box = [cx - rx - width / 2, cy - ry - width / 2, cx + rx + width / 2, cy + ry + width / 2]
        if fill:
            draw.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=255)
        if stroke:
            draw.ellipse(box, outline=255, width=max(int(round(width)), 1))
    if tag == "path":
        for pts, closed in parse_path(el.get("d", "")):
            pts = [(x * scale, y * scale) for x, y in pts]
            if fill and closed:
                draw.polygon(pts, fill=255)
            if stroke:
                stroke_polyline(draw, pts, width, closed)
    opacity = float(el.get("opacity", 1))
    if opacity < 1:
        layer = layer.point(lambda v: int(v * opacity))
    return layer


def render(svg: Path, size: int) -> tuple[Image.Image, Image.Image | None]:
    big = size * SUPER
    scale = big / VIEWBOX
    main = Image.new("L", (big, big), 0)
    extra = None
    for el in ET.parse(svg).getroot():
        layer = render_element(el, scale, big)
        if el.get("fill", "").upper() == SEPARATE_COLOUR:
            extra = layer if extra is None else ImageChops.lighter(extra, layer)
            continue
        if el.get("fill", "").upper() == CUTOUT_COLOUR:
            main = ImageChops.subtract(main, layer)  # background shows through (eye glints, tongue)
            continue
        main = ImageChops.lighter(main, layer)
    shrink = lambda img: img.resize((size, size), Image.Resampling.BOX)  # noqa: E731
    return shrink(main), (shrink(extra) if extra else None)


def c_array(name: str, img: Image.Image) -> str:
    data = img.tobytes()
    rows = [", ".join(f"0x{b:02x}" for b in data[i:i + 24]) for i in range(0, len(data), 24)]
    w, h = img.size
    body = ",\n    ".join(rows)
    return (f"static const uint8_t {name}_map[] = {{\n    {body}\n}};\n\n"
            f"const lv_image_dsc_t {name} = {{\n"
            f"    .header = {{.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8, .w = {w}, .h = {h}, .stride = {w}}},\n"
            f"    .data_size = sizeof({name}_map),\n    .data = {name}_map,\n}};\n\n")


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    header = ["#pragma once", "/* Generated by tools/gen_faces.py. Do not edit. */", "", '#include "lvgl.h"', "",
              "typedef enum {"]
    header += [f"    FACE_{name.upper()}," for name in ORDER] + ["    FACE_COUNT,", "} face_id_t;", ""]
    for size in SIZES:
        source = ["/* Generated by tools/gen_faces.py from design/faces. Do not edit. */", '#include "faces.h"', ""]
        table = []
        drop_name = None
        for name in ORDER:
            img, extra = render(FACES / f"{name}.svg", size)
            source.append(c_array(f"face_{name}_{size}", img))
            table.append(f"&face_{name}_{size}")
            if extra is not None:
                drop_name = f"face_drop_{size}"
                source.append(c_array(drop_name, extra))
        source.append(f"const lv_image_dsc_t *const face_images_{size}[FACE_COUNT] = {{\n    " + ",\n    ".join(table) + "\n};\n")
        (OUT / f"faces_{size}.c").write_text("\n".join(source))
        header.append(f"extern const lv_image_dsc_t *const face_images_{size}[FACE_COUNT];")
        header.append(f"extern const lv_image_dsc_t {drop_name};")
    header.append(f"\n#define FACE_NAMES {{" + ", ".join(f'"{n}"' for n in ORDER) + "}")
    (OUT / "faces.h").write_text("\n".join(header) + "\n")
    print(f"{len(ORDER)} gezichten in {len(SIZES)} maten naar {OUT}", file=sys.stderr)


if __name__ == "__main__":
    main()
