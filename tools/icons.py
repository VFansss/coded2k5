#!/usr/bin/env python3
"""Generate Windows (.ico) and Android (VectorDrawable) icons from media/logo.svg.

Uses only the Python standard library so builds never need external graphics tools.
"""

from __future__ import annotations

import argparse
import math
import re
import struct
import xml.etree.ElementTree as ET
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MASTER_SVG = ROOT / "media" / "logo.svg"
WINDOWS_ICO = ROOT / "packaging" / "windows" / "coded2k5.ico"
ANDROID_RES = ROOT / "android" / "app" / "src" / "main" / "res"
ANDROID_DRAWABLE = ANDROID_RES / "drawable"
ANDROID_MIPMAPS = (
    ("mipmap-mdpi", 48),
    ("mipmap-hdpi", 72),
    ("mipmap-xhdpi", 96),
    ("mipmap-xxhdpi", 144),
    ("mipmap-xxxhdpi", 192),
)

ICO_SIZES = (16, 24, 32, 48, 64, 128, 256)
SVG_NS = "{http://www.w3.org/2000/svg}"

TOKEN_RE = re.compile(r"[MmLlHhVvCcQqZz]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")


def parse_color(text: str) -> tuple[int, int, int] | None:
    if not text or text == "none":
        return None
    text = text.strip().lstrip("#")
    if len(text) == 3:
        text = "".join(c * 2 for c in text)
    return int(text[0:2], 16), int(text[2:4], 16), int(text[4:6], 16)


def parse_path_subpaths(d: str) -> list[tuple[list[tuple[float, float]], bool]]:
    """Flatten an SVG path (M/L/H/V/C/Q/Z) into polyline subpaths for rasterization."""
    tokens = TOKEN_RE.findall(d)
    subpaths: list[tuple[list[tuple[float, float]], bool]] = []
    pts: list[tuple[float, float]] = []
    i = 0
    cmd = ""
    x = y = sx = sy = 0.0

    def num() -> float:
        nonlocal i
        v = float(tokens[i])
        i += 1
        return v

    while i < len(tokens):
        if tokens[i].isalpha():
            cmd = tokens[i]
            i += 1
        if cmd in ("M", "m"):
            if pts:
                subpaths.append((pts, False))
                pts = []
            nx, ny = num(), num()
            if cmd == "m":
                nx += x
                ny += y
            x = sx = nx
            y = sy = ny
            pts.append((x, y))
            cmd = "L" if cmd == "M" else "l"
        elif cmd in ("L", "l"):
            nx, ny = num(), num()
            if cmd == "l":
                nx += x
                ny += y
            x, y = nx, ny
            pts.append((x, y))
        elif cmd in ("H", "h"):
            nx = num()
            if cmd == "h":
                nx += x
            x = nx
            pts.append((x, y))
        elif cmd in ("V", "v"):
            ny = num()
            if cmd == "v":
                ny += y
            y = ny
            pts.append((x, y))
        elif cmd in ("Q", "q"):
            cx, cy, nx, ny = num(), num(), num(), num()
            if cmd == "q":
                cx += x
                cy += y
                nx += x
                ny += y
            for s in range(1, 13):
                t = s / 12.0
                mt = 1.0 - t
                px = mt * mt * x + 2 * mt * t * cx + t * t * nx
                py = mt * mt * y + 2 * mt * t * cy + t * t * ny
                pts.append((px, py))
            x, y = nx, ny
        elif cmd in ("C", "c"):
            c1x, c1y, c2x, c2y, nx, ny = num(), num(), num(), num(), num(), num()
            if cmd == "c":
                c1x += x
                c1y += y
                c2x += x
                c2y += y
                nx += x
                ny += y
            for s in range(1, 17):
                t = s / 16.0
                mt = 1.0 - t
                px = mt**3 * x + 3 * mt**2 * t * c1x + 3 * mt * t**2 * c2x + t**3 * nx
                py = mt**3 * y + 3 * mt**2 * t * c1y + 3 * mt * t**2 * c2y + t**3 * ny
                pts.append((px, py))
            x, y = nx, ny
        elif cmd in ("Z", "z"):
            if pts:
                subpaths.append((pts, True))
                pts = []
            x, y = sx, sy
        else:
            raise ValueError(f"unsupported SVG path command: {cmd!r}")
    if pts:
        subpaths.append((pts, False))
    return subpaths


def extract_shapes(svg_path: Path) -> tuple[float, list[dict]]:
    root = ET.parse(svg_path).getroot()
    vb = [float(v) for v in root.attrib["viewBox"].split()]
    size = vb[2]
    shapes: list[dict] = []

    def walk(elem: ET.Element, inherited: dict[str, str]) -> None:
        attrs = dict(inherited)
        for key in ("fill", "stroke", "stroke-width", "stroke-linecap", "stroke-linejoin", "opacity"):
            if key in elem.attrib:
                attrs[key] = elem.attrib[key]
        tag = elem.tag.replace(SVG_NS, "")
        if tag in ("svg", "g"):
            for child in elem:
                walk(child, attrs)
        elif tag == "circle":
            shapes.append({
                "kind": "circle",
                "cx": float(elem.attrib["cx"]),
                "cy": float(elem.attrib["cy"]),
                "r": float(elem.attrib["r"]),
                "fill": attrs.get("fill", "none"),
                "stroke": attrs.get("stroke", "none"),
                "stroke_width": float(attrs.get("stroke-width", "1")),
                "opacity": float(attrs.get("opacity", "1")),
            })
        elif tag == "rect":
            shapes.append({
                "kind": "rect",
                "x": float(elem.attrib.get("x", "0")),
                "y": float(elem.attrib.get("y", "0")),
                "w": float(elem.attrib["width"]),
                "h": float(elem.attrib["height"]),
                "rx": float(elem.attrib.get("rx", "0")),
                "fill": attrs.get("fill", "none"),
                "stroke": attrs.get("stroke", "none"),
                "stroke_width": float(attrs.get("stroke-width", "1")),
                "opacity": float(attrs.get("opacity", "1")),
            })
        elif tag == "path":
            shapes.append({
                "kind": "path",
                "d": elem.attrib["d"],
                "subpaths": parse_path_subpaths(elem.attrib["d"]),
                "fill": attrs.get("fill", "none"),
                "stroke": attrs.get("stroke", "none"),
                "stroke_width": float(attrs.get("stroke-width", "1")),
                "linecap": attrs.get("stroke-linecap", "butt"),
                "linejoin": attrs.get("stroke-linejoin", "miter"),
                "opacity": float(attrs.get("opacity", "1")),
            })

    walk(root, {})
    return size, shapes


def seg_dist(px: float, py: float, x1: float, y1: float, x2: float, y2: float) -> float:
    dx, dy = x2 - x1, y2 - y1
    l2 = dx * dx + dy * dy
    if l2 <= 1e-12:
        return math.hypot(px - x1, py - y1)
    t = max(0.0, min(1.0, ((px - x1) * dx + (py - y1) * dy) / l2))
    return math.hypot(px - (x1 + t * dx), py - (y1 + t * dy))


def point_in_poly(px: float, py: float, poly: list[tuple[float, float]]) -> bool:
    inside = False
    n = len(poly)
    for i in range(n):
        x1, y1 = poly[i]
        x2, y2 = poly[(i + 1) % n]
        if (y1 > py) != (y2 > py) and px < (x2 - x1) * (py - y1) / (y2 - y1 + 1e-18) + x1:
            inside = not inside
    return inside


def rect_sdf(shape: dict, px: float, py: float) -> float:
    rx = shape["rx"]
    mx = shape["x"] + shape["w"] * 0.5
    my = shape["y"] + shape["h"] * 0.5
    hx = shape["w"] * 0.5 - rx
    hy = shape["h"] * 0.5 - rx
    qx = abs(px - mx) - hx
    qy = abs(py - my) - hy
    return math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - rx


def polyline_dist(subpaths: list[tuple[list[tuple[float, float]], bool]], px: float, py: float) -> float:
    best = 1e9
    for pts, closed in subpaths:
        n = len(pts)
        limit = n if closed else n - 1
        for i in range(limit):
            x1, y1 = pts[i]
            x2, y2 = pts[(i + 1) % n]
            d = seg_dist(px, py, x1, y1, x2, y2)
            if d < best:
                best = d
    return best


def blend(r: float, g: float, b: float, a: float, sr: int, sg: int, sb: int, cov: float) -> tuple[float, float, float, float]:
    if cov <= 0.0:
        return r, g, b, a
    cov = min(1.0, cov)
    out_a = cov + a * (1.0 - cov)
    if out_a <= 0.0:
        return r, g, b, a
    return (
        (sr * cov + r * a * (1.0 - cov)) / out_a,
        (sg * cov + g * a * (1.0 - cov)) / out_a,
        (sb * cov + b * a * (1.0 - cov)) / out_a,
        out_a,
    )


def render_rgba(view_size: float, shapes: list[dict], size: int) -> bytearray:
    buf = bytearray(size * size * 4)
    scale = view_size / size
    inv_scale = size / view_size
    parsed = [(s, parse_color(s["fill"]), parse_color(s["stroke"])) for s in shapes]
    for py_i in range(size):
        py = (py_i + 0.5) * scale
        row_off = py_i * size * 4
        for px_i in range(size):
            px = (px_i + 0.5) * scale
            r = g = b = a = 0.0
            for s, fill_c, stroke_c in parsed:
                op = s["opacity"]
                kind = s["kind"]
                if kind == "circle":
                    d = math.hypot(px - s["cx"], py - s["cy"]) - s["r"]
                    if fill_c:
                        r, g, b, a = blend(r, g, b, a, *fill_c, (0.5 - d * inv_scale) * op)
                    if stroke_c:
                        sd = abs(d) - s["stroke_width"] * 0.5
                        r, g, b, a = blend(r, g, b, a, *stroke_c, (0.5 - sd * inv_scale) * op)
                elif kind == "rect":
                    d = rect_sdf(s, px, py)
                    if fill_c:
                        r, g, b, a = blend(r, g, b, a, *fill_c, (0.5 - d * inv_scale) * op)
                    if stroke_c:
                        sd = abs(d) - s["stroke_width"] * 0.5
                        r, g, b, a = blend(r, g, b, a, *stroke_c, (0.5 - sd * inv_scale) * op)
                else:
                    edge_d = polyline_dist(s["subpaths"], px, py)
                    if fill_c:
                        inside = any(point_in_poly(px, py, pts) for pts, closed in s["subpaths"] if closed)
                        fd = -edge_d if inside else edge_d
                        r, g, b, a = blend(r, g, b, a, *fill_c, (0.5 - fd * inv_scale) * op)
                    if stroke_c:
                        sd = edge_d - s["stroke_width"] * 0.5
                        r, g, b, a = blend(r, g, b, a, *stroke_c, (0.5 - sd * inv_scale) * op)
            off = row_off + px_i * 4
            buf[off] = min(255, int(round(r)))
            buf[off + 1] = min(255, int(round(g)))
            buf[off + 2] = min(255, int(round(b)))
            buf[off + 3] = min(255, int(round(a * 255.0)))
    return buf


def encode_png(size: int, rgba: bytes | bytearray) -> bytes:
    stride = size * 4
    raw = bytearray()
    for y in range(size):
        raw.append(0)
        raw.extend(rgba[y * stride:(y + 1) * stride])

    def chunk(kind: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(kind + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")


def encode_ico(images: list[tuple[int, bytes]]) -> bytes:
    header = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries = bytearray()
    body = bytearray()
    for size, png in images:
        dim = 0 if size >= 256 else size
        entries.extend(struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(png), offset))
        body.extend(png)
        offset += len(png)
    return header + bytes(entries) + bytes(body)


def fmt(v: float) -> str:
    return f"{v:g}"


def circle_to_path(cx: float, cy: float, r: float) -> str:
    return f"M{fmt(cx - r)},{fmt(cy)}a{fmt(r)},{fmt(r)} 0,1 1,{fmt(2 * r)} 0a{fmt(r)},{fmt(r)} 0,1 1,{fmt(-2 * r)} 0z"


def rect_to_path(x: float, y: float, w: float, h: float, rx: float) -> str:
    if rx <= 0:
        return f"M{fmt(x)},{fmt(y)}h{fmt(w)}v{fmt(h)}h{fmt(-w)}z"
    return (
        f"M{fmt(x + rx)},{fmt(y)}"
        f"h{fmt(w - 2 * rx)}a{fmt(rx)},{fmt(rx)} 0,0 1,{fmt(rx)} {fmt(rx)}"
        f"v{fmt(h - 2 * rx)}a{fmt(rx)},{fmt(rx)} 0,0 1,{fmt(-rx)} {fmt(rx)}"
        f"h{fmt(-(w - 2 * rx))}a{fmt(rx)},{fmt(rx)} 0,0 1,{fmt(-rx)} {fmt(-rx)}"
        f"v{fmt(-(h - 2 * rx))}a{fmt(rx)},{fmt(rx)} 0,0 1,{fmt(rx)} {fmt(-rx)}z"
    )


def vector_paths(shapes: list[dict], indent: str, monochrome: bool = False) -> list[str]:
    lines: list[str] = []
    for s in shapes:
        if s["kind"] == "circle":
            d = circle_to_path(s["cx"], s["cy"], s["r"])
        elif s["kind"] == "rect":
            if monochrome and s["w"] >= 250:
                continue
            d = rect_to_path(s["x"], s["y"], s["w"], s["h"], s["rx"])
        else:
            d = s["d"]
        attrs: list[str] = []
        if s["fill"] != "none":
            attrs.append(f'android:fillColor="{"#FFFFFF" if monochrome else s["fill"].upper()}"')
        if s["stroke"] != "none":
            attrs.append(f'android:strokeColor="{"#FFFFFF" if monochrome else s["stroke"].upper()}"')
            attrs.append(f'android:strokeWidth="{fmt(s["stroke_width"])}"')
            if s.get("linecap", "butt") != "butt":
                attrs.append(f'android:strokeLineCap="{s["linecap"]}"')
            if s.get("linejoin", "miter") != "miter":
                attrs.append(f'android:strokeLineJoin="{s["linejoin"]}"')
        attrs.append(f'android:pathData="{d}"')
        lines.append(f'{indent}<path {" ".join(attrs)} />')
    return lines


def write_android_drawables(shapes: list[dict]) -> None:
    ANDROID_DRAWABLE.mkdir(parents=True, exist_ok=True)
    logo_xml = "\n".join([
        '<?xml version="1.0" encoding="utf-8"?>',
        "<!-- Generated from media/logo.svg by tools/icons.py. -->",
        '<vector xmlns:android="http://schemas.android.com/apk/res/android"',
        '    android:width="64dp" android:height="64dp" android:viewportWidth="256" android:viewportHeight="256">',
        *vector_paths(shapes, "    "),
        "</vector>",
        "",
    ])
    (ANDROID_DRAWABLE / "logo.xml").write_text(logo_xml, encoding="utf-8", newline="\n")

    fg_xml = "\n".join([
        '<?xml version="1.0" encoding="utf-8"?>',
        "<!-- Generated from media/logo.svg by tools/icons.py, inside the adaptive icon safe zone. -->",
        '<vector xmlns:android="http://schemas.android.com/apk/res/android"',
        '    android:width="108dp" android:height="108dp" android:viewportWidth="108" android:viewportHeight="108">',
        '    <group android:translateX="18" android:translateY="18" android:scaleX="0.28125" android:scaleY="0.28125">',
        *vector_paths(shapes, "        "),
        "    </group>",
        "</vector>",
        "",
    ])
    (ANDROID_DRAWABLE / "ic_skull.xml").write_text(fg_xml, encoding="utf-8", newline="\n")

    mono_xml = "\n".join([
        '<?xml version="1.0" encoding="utf-8"?>',
        "<!-- Generated from media/logo.svg by tools/icons.py, monochrome for themed icons. -->",
        '<vector xmlns:android="http://schemas.android.com/apk/res/android"',
        '    android:width="108dp" android:height="108dp" android:viewportWidth="108" android:viewportHeight="108">',
        '    <group android:translateX="18" android:translateY="18" android:scaleX="0.28125" android:scaleY="0.28125">',
        *vector_paths(shapes, "        ", monochrome=True),
        "    </group>",
        "</vector>",
        "",
    ])
    (ANDROID_DRAWABLE / "ic_skull_plain.xml").write_text(mono_xml, encoding="utf-8", newline="\n")


def write_android_mipmaps(view_size: float, shapes: list[dict]) -> None:
    for folder, size in ANDROID_MIPMAPS:
        out_dir = ANDROID_RES / folder
        out_dir.mkdir(parents=True, exist_ok=True)
        (out_dir / "ic_launcher.png").write_bytes(encode_png(size, render_rgba(view_size, shapes, size)))


def generate(svg_path: Path = MASTER_SVG, preview: Path | None = None) -> None:
    view_size, shapes = extract_shapes(svg_path)
    images = [(size, encode_png(size, render_rgba(view_size, shapes, size))) for size in ICO_SIZES]
    WINDOWS_ICO.parent.mkdir(parents=True, exist_ok=True)
    WINDOWS_ICO.write_bytes(encode_ico(images))
    write_android_drawables(shapes)
    write_android_mipmaps(view_size, shapes)
    if preview is not None:
        preview.parent.mkdir(parents=True, exist_ok=True)
        preview.write_bytes(images[-1][1])


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate Windows and Android icons from media/logo.svg")
    parser.add_argument("--preview", type=Path, help="also write a 256x256 PNG preview here")
    args = parser.parse_args(argv)
    generate(MASTER_SVG, args.preview)
    print(f"[icons] Wrote {WINDOWS_ICO.relative_to(ROOT)} and Android drawables from {MASTER_SVG.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
