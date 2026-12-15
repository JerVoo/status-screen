#!/usr/bin/python3
"""Rasterises the Bliep face SVGs (design/faces) and accessories (design/accessories) into white A8 images for LVGL.

Only the SVG subset the faces use is supported: rect, circle, ellipse and path with M/L/Q/Z,
fill and/or round stroke, and opacity. The board recolours the A8 images with the mood colour.
The blue sweat drop is split off into its own layer so it keeps its own colour.
A soft glow per face goes in a small image (GLOW_SHRINK times smaller) that the board stretches behind the face.
Faces, accessories and the drop are cropped to their lit pixels, with their place in the full square (face_image_t):
most of a face is empty.
Cyberpunk style: shapes are drawn angular (square eyes, pupils and cheeks, curves become straight kinks, square
line ends) and then snapped to a coarse pixel grid with hard edges, so Bliep is blocky.
"""

from __future__ import annotations

import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
FACES = ROOT / "design" / "faces"
ACCESSORIES = ROOT / "design" / "accessories"
OUT = ROOT / "firmware" / "main" / "assets"
SIZES = [270, 150, 116, 104, 60]
SUPER = 4
GRID = 36  # pixel-art cells across the face (fewer on smaller images)
THRESHOLD = 110  # a cell lights up from this much coverage (0..255)
LINE_THRESHOLD = 40  # lower for strokes, so thin lines stay unbroken
GLOW_SHRINK = 4  # the glow is stored at a quarter of the face size: it is blurry anyway
GLOW_STRENGTH = 1.6
CROP_MARGIN = 2  # transparent pixels kept around a cropped image
VIEWBOX = 200
SEPARATE_COLOUR = "#7CC4FF"
CUTOUT_COLOUR = "#000000"
ORDER = ["idle", "working", "waiting", "happy", "party", "worried", "failed", "sleep",
         "look_left", "look_right", "blink", "yawn", "whistle", "sweat", "angry", "wink", "smirk"]
# Worn over the face in their own colour: unlocked by Bliep's level (bridge/bliep/level.py), or worn on one screen
ACCESSORY_ORDER = ["cap", "shades", "headphones", "antenna", "scarf", "crown", "sombrero", "moustache", "webcam", "magnifier"]
NS = "{http://www.w3.org/2000/svg}"


def quad(p0, p1, p2):
    """Angular stand-in for a quadratic curve: a straight kink at the curve's midpoint."""
    mid = (0.25 * p0[0] + 0.5 * p1[0] + 0.25 * p2[0], 0.25 * p0[1] + 0.5 * p1[1] + 0.25 * p2[1])
    return [mid, p2]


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
    half = width / 2
    for a, b in zip(pts, pts[1:]):
        draw.line([a, b], fill=255, width=max(int(round(width)), 1))
    for x, y in pts:  # square joints and ends
        draw.rectangle([x - half, y - half, x + half, y + half], fill=255)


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
        draw.rectangle([x, y, x + w, y + h], fill=255)
    if tag in {"circle", "ellipse"}:
        cx, cy = num("cx"), num("cy")
        rx = num("r") if tag == "circle" else num("rx")
        ry = num("r") if tag == "circle" else num("ry")
        box = [cx - rx - width / 2, cy - ry - width / 2, cx + rx + width / 2, cy + ry + width / 2]
        if fill:
            draw.rectangle([cx - rx, cy - ry, cx + rx, cy + ry], fill=255)
        if stroke:
            draw.rectangle(box, outline=255, width=max(int(round(width)), 1))
    if tag == "path":
        for pts, closed in parse_path(el.get("d", "")):
            pts = [(x * scale, y * scale) for x, y in pts]
            if fill and closed:
                draw.polygon(pts, fill=255)
            if stroke:
                stroke_polyline(draw, pts, width, closed)
    return layer


def pixelate(layer: Image.Image, grid: int, opacity: float, line: bool) -> Image.Image:
    """Coverage per grid cell, then hard edges: a cell is on or off, at the element's opacity."""
    cells = layer.resize((grid, grid), Image.Resampling.BOX)
    level = int(255 * opacity)
    threshold = LINE_THRESHOLD if line else THRESHOLD
    return cells.point(lambda v: level if v >= threshold else 0)


def render(svg: Path, size: int) -> tuple[Image.Image, Image.Image | None]:
    big = size * SUPER
    scale = big / VIEWBOX
    grid = min(GRID, size)
    main = Image.new("L", (grid, grid), 0)
    extra = None
    for el in ET.parse(svg).getroot():
        line = el.get("stroke") is not None and el.get("fill", "none") == "none"
        layer = pixelate(render_element(el, scale, big), grid, float(el.get("opacity", 1)), line)
        if el.get("fill", "").upper() == SEPARATE_COLOUR:
            extra = layer if extra is None else ImageChops.lighter(extra, layer)
            continue
        if el.get("fill", "").upper() == CUTOUT_COLOUR:
            main = ImageChops.subtract(main, layer)  # background shows through (eye glints, tongue)
            continue
        main = ImageChops.lighter(main, layer)
    shrink = lambda img: img.resize((size, size), Image.Resampling.NEAREST)  # noqa: E731
    return shrink(main), (shrink(extra) if extra else None)


def glow(face: Image.Image) -> Image.Image:
    """Blurred, slightly spread copy of the face at 1/GLOW_SHRINK of its size."""
    size = face.size[0]
    spread = face.filter(ImageFilter.MaxFilter(3 if size < 60 else 5))
    blurred = spread.filter(ImageFilter.GaussianBlur(radius=max(size / 22, 1.5)))
    small = blurred.resize((max(size // GLOW_SHRINK, 8),) * 2, Image.Resampling.BOX)
    return small.point(lambda v: min(255, int(v * GLOW_STRENGTH)))


def c_array(name: str, img: Image.Image) -> str:
    data = img.tobytes()
    rows = [", ".join(f"0x{b:02x}" for b in data[i:i + 24]) for i in range(0, len(data), 24)]
    body = ",\n    ".join(rows)
    return f"static const uint8_t {name}_map[] = {{\n    {body}\n}};\n\n"


def c_dsc(name: str, img: Image.Image) -> str:
    w, h = img.size
    return (f"{{\n    .header = {{.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8, .w = {w}, .h = {h}, .stride = {w}}},\n"
            f"    .data_size = sizeof({name}_map),\n    .data = {name}_map,\n}}")


def c_image(name: str, img: Image.Image) -> str:
    return c_array(name, img) + f"const lv_image_dsc_t {name} = {c_dsc(name, img)};\n\n"


def c_cropped(name: str, img: Image.Image) -> str:
    """Only the box around the lit pixels plus CROP_MARGIN, with its top-left corner in the full image. The margin
    keeps the outer pixels whole when LVGL rotates or scales the image (its drawn area ends at the last pixel)."""
    x, y, right, bottom = img.getbbox() or (0, 0, 1, 1)
    x, y = max(x - CROP_MARGIN, 0), max(y - CROP_MARGIN, 0)
    right, bottom = min(right + CROP_MARGIN, img.width), min(bottom + CROP_MARGIN, img.height)
    part = img.crop((x, y, right, bottom))
    dsc = c_dsc(name, part).replace("\n", "\n    ")
    return c_array(name, part) + f"const face_image_t {name} = {{\n    .dsc = {dsc},\n    .x = {x},\n    .y = {y},\n}};\n\n"


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    header = ["#pragma once", "/* Generated by tools/gen_faces.py. Do not edit. */", "", '#include "lvgl.h"', "",
              "typedef enum {"]
    header += [f"    FACE_{name.upper()}," for name in ORDER] + ["    FACE_COUNT,", "} face_id_t;", ""]
    header += ["typedef enum {"] + [f"    ACC_{name.upper()}," for name in ACCESSORY_ORDER]
    header += ["    ACC_COUNT,", "    ACC_NONE = ACC_COUNT,", "} acc_id_t;", ""]
    header += ["/* An image cropped to its lit pixels; x/y: its top-left corner in the full size x size square. */",
               "typedef struct {", "    lv_image_dsc_t dsc;", "    int16_t x;", "    int16_t y;", "} face_image_t;", ""]
    for size in SIZES:
        source = ["/* Generated by tools/gen_faces.py from design/faces and design/accessories. Do not edit. */",
                  '#include "faces.h"', ""]
        table = []
        glows = []
        drop_name = None
        for name in ORDER:
            img, extra = render(FACES / f"{name}.svg", size)
            source.append(c_cropped(f"face_{name}_{size}", img))
            source.append(c_image(f"glow_{name}_{size}", glow(img)))
            table.append(f"&face_{name}_{size}")
            glows.append(f"&glow_{name}_{size}")
            if extra is not None:
                drop_name = f"face_drop_{size}"
                source.append(c_cropped(drop_name, extra))
        accessories = []
        acc_glows = []
        for name in ACCESSORY_ORDER:
            img, _ = render(ACCESSORIES / f"{name}.svg", size)
            source.append(c_cropped(f"acc_{name}_{size}", img))
            source.append(c_image(f"acc_glow_{name}_{size}", glow(img)))
            accessories.append(f"&acc_{name}_{size}")
            acc_glows.append(f"&acc_glow_{name}_{size}")
        source.append(f"const face_image_t *const face_images_{size}[FACE_COUNT] = {{\n    " + ",\n    ".join(table) + "\n};\n")
        source.append(f"const face_image_t *const acc_images_{size}[ACC_COUNT] = {{\n    "
                      + ",\n    ".join(accessories) + "\n};\n")
        source.append(f"const lv_image_dsc_t *const acc_glows_{size}[ACC_COUNT] = {{\n    "
                      + ",\n    ".join(acc_glows) + "\n};\n")
        source.append(f"const lv_image_dsc_t *const face_glows_{size}[FACE_COUNT] = {{\n    " + ",\n    ".join(glows) + "\n};\n")
        (OUT / f"faces_{size}.c").write_text("\n".join(source))
        header.append(f"extern const face_image_t *const face_images_{size}[FACE_COUNT];")
        header.append(f"extern const lv_image_dsc_t *const face_glows_{size}[FACE_COUNT];")
        header.append(f"extern const face_image_t *const acc_images_{size}[ACC_COUNT];")
        header.append(f"extern const lv_image_dsc_t *const acc_glows_{size}[ACC_COUNT];")
        header.append(f"extern const face_image_t {drop_name};")
    header.append(f"\n#define FACE_NAMES {{" + ", ".join(f'"{n}"' for n in ORDER) + "}")
    header.append(f"#define ACC_NAMES {{" + ", ".join(f'"{n}"' for n in ACCESSORY_ORDER) + "}")
    (OUT / "faces.h").write_text("\n".join(header) + "\n")
    print(f"{len(ORDER)} gezichten en {len(ACCESSORY_ORDER)} accessoires in {len(SIZES)} maten naar {OUT}",
          file=sys.stderr)


if __name__ == "__main__":
    main()
