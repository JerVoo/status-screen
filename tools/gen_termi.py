#!/usr/bin/python3
"""Renders Termi (design/termi) into LVGL images: per size the body as one ARGB8888 image (sticker edge and shadow
included) and per mood the face on his screen as an A8 mask that the board recolours lime, plus the blue sweat drop
as its own A8 mask. Everything is cropped to its pixels, with its place in the size x size square (termi_image_t).

The face is drawn on top of the body's screen, so the board can blink and look around without redrawing the body.
Renders with librsvg (the SVGs use filters for the sticker edge); needs python3-gi with Rsvg and python3-cairo.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

import cairo
import gi

gi.require_version("Rsvg", "2.0")
from gi.repository import Rsvg  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
TERMI = ROOT / "design" / "termi"
OUT = ROOT / "firmware" / "main" / "assets"
SIZES = [270, 212, 150, 145, 116, 103, 67]  # as in the screen designs (design/screens)
# design/termi/termi_<file>.svg -> mood name on the board (snake_case, as the bridge sends it)
MOODS = [("idle", "idle"), ("working", "working"), ("waiting", "waiting"), ("happy", "happy"), ("party", "party"),
         ("worried", "worried"), ("failed", "failed"), ("sleep", "sleep"), ("lookLeft", "look_left"),
         ("lookRight", "look_right"), ("blink", "blink"), ("yawn", "yawn"), ("whistle", "whistle"), ("sweat", "sweat")]
VIEWBOX = 400
MARGIN = 0.12  # the sticker edge and shadow reach outside the 400 x 400 viewBox (the filter region grows the bbox)
CROP_MARGIN = 2  # transparent pixels kept around a crop: LVGL's transformed area ends at the last pixel
FACE_GROUP = re.compile(r'<g transform="translate\(125 119\) scale\(0\.75\)">(.*?)</g>', re.S)
FACE_ELEMENT = re.compile(r"<(?:rect|circle|ellipse|path)\b[^>]*>(?:</\w+>)?")
ROOT_VIEWBOX = 'viewBox="0 0 400 400"'
COLOURS = re.compile(r'(?:fill|stroke)="(#[0-9A-Fa-f]{6})"')
SCREEN = (0x21, 0x1A, 0x45)  # the screen behind the face
LIME = (0xC6, 0xF4, 0x32)
DROP = "#7CC4FF"
FACE_COLOURS = {"#C6F432", "#211A45", DROP}  # coverage() only tells lime from the screen; the drop has its own mask


def render(svg: str, size: int) -> tuple[bytes, int]:
    """Premultiplied BGRA pixels (cairo ARGB32, little endian) of a canvas size * (1 + 2 * MARGIN) wide. The viewBox
    grows by the margin too: librsvg clips to it, and the sticker edge reaches past it on the left."""
    pad = round(size * MARGIN)
    side = size + 2 * pad
    grow = pad * VIEWBOX / size
    assert svg.count(ROOT_VIEWBOX) == 1, "the SVG root must have a 400 x 400 viewBox"
    svg = svg.replace(ROOT_VIEWBOX, f'viewBox="{-grow} {-grow} {VIEWBOX + 2 * grow} {VIEWBOX + 2 * grow}"')
    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, side, side)
    handle = Rsvg.Handle.new_from_data(svg.encode())
    viewport = Rsvg.Rectangle()
    viewport.x, viewport.y, viewport.width, viewport.height = 0, 0, side, side
    handle.render_document(cairo.Context(surface), viewport)
    surface.flush()
    stride = surface.get_stride()
    data = bytes(surface.get_data())
    return b"".join(data[y * stride:y * stride + side * 4] for y in range(side)), pad


def straight(bgra: bytes) -> bytearray:
    """Cairo's premultiplied BGRA to the straight-alpha BGRA of LVGL's ARGB8888."""
    out = bytearray(bgra)
    for i in range(0, len(out), 4):
        a = out[i + 3]
        if 0 < a < 255:
            for c in range(3):
                out[i + c] = min(255, (out[i + c] * 255 + a // 2) // a)
    return out


def coverage(bgra: bytes, colour: tuple[int, int, int]) -> bytearray:
    """A8 mask of how much of colour lies over the screen colour, from the face drawn alone on transparent."""
    mask = bytearray(len(bgra) // 4)
    channel = max(range(3), key=lambda c: abs(colour[c] - SCREEN[c]))  # the channel that tells them apart best
    for i in range(len(mask)):
        b, g, r, a = bgra[i * 4:i * 4 + 4]
        value = (b, g, r)[2 - channel] + (255 - a) * SCREEN[channel] // 255  # composited over the screen
        mask[i] = max(0, min(255, round((value - SCREEN[channel]) * 255 / (colour[channel] - SCREEN[channel]))))
    return mask


def crop(pixels: bytearray, side: int, bpp: int) -> tuple[bytes, int, int, int, int] | None:
    """(data, x, y, w, h) of the box around the visible pixels plus CROP_MARGIN; None when nothing shows."""
    alpha = [pixels[i * bpp + bpp - 1] for i in range(side * side)]
    rows = [y for y in range(side) if any(alpha[y * side:(y + 1) * side])]
    if not rows:
        return None
    cols = [x for x in range(side) if any(alpha[y * side + x] for y in rows)]
    x0, y0 = max(cols[0] - CROP_MARGIN, 0), max(rows[0] - CROP_MARGIN, 0)
    x1, y1 = min(cols[-1] + 1 + CROP_MARGIN, side), min(rows[-1] + 1 + CROP_MARGIN, side)
    data = b"".join(pixels[(y * side + x0) * bpp:(y * side + x1) * bpp] for y in range(y0, y1))
    return data, x0, y0, x1 - x0, y1 - y0


def c_image(name: str, cropped: tuple[bytes, int, int, int, int], pad: int, bpp: int) -> str:
    """A termi_image_t: ARGB8888 (bpp 4) or A8 (bpp 1), x/y relative to the size x size square."""
    data, x, y, w, h = cropped
    rows = [", ".join(f"0x{b:02x}" for b in data[i:i + 24]) for i in range(0, len(data), 24)]
    body = ",\n    ".join(rows)
    cf = "LV_COLOR_FORMAT_ARGB8888" if bpp == 4 else "LV_COLOR_FORMAT_A8"
    return (f"static const uint8_t {name}_map[] __attribute__((aligned(4))) = {{\n    {body}\n}};\n\n"
            f"const termi_image_t {name} = {{\n"
            f"    .dsc = {{\n        .header = {{.magic = LV_IMAGE_HEADER_MAGIC, .cf = {cf}, .w = {w}, .h = {h}, "
            f".stride = {w * bpp}}},\n"
            f"        .data_size = sizeof({name}_map),\n        .data = {name}_map,\n    }},\n"
            f"    .x = {x - pad},\n    .y = {y - pad},\n}};\n\n")


def face_svg(mood_svg: str, keep_drop: bool) -> str:
    """Only the face group of a complete Termi; with keep_drop only the sweat drop, else everything but the drop."""
    match = FACE_GROUP.search(mood_svg)
    inner = match.group(1) if match else ""
    tags = inner.count("<") - inner.count("</")
    if match is None or "<g" in inner or len(FACE_ELEMENT.findall(inner)) != tags:
        raise SystemExit("face group not as expected: one <g> of rect/circle/ellipse/path elements only")
    unknown = {c.upper() for c in COLOURS.findall(inner)} - FACE_COLOURS
    if unknown:
        raise SystemExit(f"face colours {unknown} cannot be told from lime on the screen")
    elements = [e for e in FACE_ELEMENT.findall(inner) if (DROP.lower() in e.lower()) == keep_drop]
    head = match.group(0)[:match.group(0).index(">") + 1]
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{VIEWBOX}" height="{VIEWBOX}" '
            f'viewBox="0 0 {VIEWBOX} {VIEWBOX}">{head}{"".join(elements)}</g></svg>')


def main() -> None:
    body_svg = (TERMI / "termi_body.svg").read_text()
    moods = {name: (TERMI / f"termi_{file}.svg").read_text() for file, name in MOODS}
    header = ["#pragma once", "/* Generated by tools/gen_termi.py from design/termi. Do not edit. */", "",
              '#include "lvgl.h"', "", "typedef enum {"]
    header += [f"    TERMI_{name.upper()}," for _, name in MOODS] + ["    TERMI_COUNT,", "} termi_mood_t;", ""]
    header += ["/* An image cropped to its pixels; x/y: its top-left corner relative to the size x size square (the",
               " * sticker edge and shadow reach outside it, so they can be negative). */",
               "typedef struct {", "    lv_image_dsc_t dsc;", "    int16_t x;", "    int16_t y;", "} termi_image_t;", ""]
    for size in SIZES:
        source = ["/* Generated by tools/gen_termi.py from design/termi. Do not edit. */", '#include "termi_images.h"', ""]
        pixels, pad = render(body_svg, size)
        side = size + 2 * pad
        source.append(c_image(f"termi_body_{size}", crop(straight(pixels), side, 4), pad, 4))
        faces = []
        drop = None
        for _, name in MOODS:
            face, _ = render(face_svg(moods[name], keep_drop=False), size)
            source.append(c_image(f"termi_face_{name}_{size}", crop(coverage(face, LIME), side, 1), pad, 1))
            faces.append(f"&termi_face_{name}_{size}")
            if DROP.lower() in moods[name].lower() and drop is None:
                drop_pixels, _ = render(face_svg(moods[name], keep_drop=True), size)
                drop = crop(bytearray(drop_pixels[3::4]), side, 1)
        if drop is None:
            raise SystemExit("no mood has the sweat drop")
        source.append(c_image(f"termi_drop_{size}", drop, pad, 1))
        source.append(f"const termi_image_t *const termi_faces_{size}[TERMI_COUNT] = {{\n    "
                      + ",\n    ".join(faces) + "\n};\n")
        (OUT / f"termi_{size}.c").write_text("\n".join(source))
        header += [f"extern const termi_image_t termi_body_{size};",
                   f"extern const termi_image_t *const termi_faces_{size}[TERMI_COUNT];",
                   f"extern const termi_image_t termi_drop_{size};"]
    header.append("\n#define TERMI_MOOD_NAMES {" + ", ".join(f'"{name}"' for _, name in MOODS) + "}")
    (OUT / "termi_images.h").write_text("\n".join(header) + "\n")
    print(f"Termi in {len(SIZES)} maten met {len(MOODS)} stemmingen naar {OUT}", file=sys.stderr)


if __name__ == "__main__":
    main()
