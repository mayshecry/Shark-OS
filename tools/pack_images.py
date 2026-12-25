#!/usr/bin/env python3
"""Embed images declared with include_image("path") in plugin C sources.

Usage: python3 tools/pack_images.py OUT.c [SOURCE.c ...] [IMAGE ...]
Generated C data is ARGB32 in framebuffer byte order.
"""

import re
import struct
import sys
import zlib
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    Image = None


def decode_png(path):
    raw = path.read_bytes()
    if raw[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    pos = 8
    idat = bytearray()
    plte = None
    trns = None
    width = height = depth = color = interlace = 0
    while pos + 8 <= len(raw):
        length = struct.unpack_from(">I", raw, pos)[0]
        kind = raw[pos + 4:pos + 8]
        data = raw[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            width, height, depth, color, _, _, interlace = struct.unpack(">IIBBBBB", data)
        elif kind == b"PLTE":
            plte = data
        elif kind == b"tRNS":
            trns = data
        elif kind == b"IDAT":
            idat.extend(data)
        elif kind == b"IEND":
            break
    if depth != 8 or interlace != 0 or color not in (0, 2, 3, 4, 6):
        raise ValueError("unsupported PNG format")
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color]
    stride = width * channels
    decomp = zlib.decompress(bytes(idat))
    rows = []
    prev = bytearray(stride)
    off = 0
    for _ in range(height):
        filt = decomp[off]
        line = bytearray(decomp[off + 1:off + 1 + stride])
        off += 1 + stride
        for i in range(stride):
            a = line[i - channels] if i >= channels else 0
            b = prev[i]
            c = prev[i - channels] if i >= channels else 0
            if filt == 1:
                line[i] = (line[i] + a) & 255
            elif filt == 2:
                line[i] = (line[i] + b) & 255
            elif filt == 3:
                line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif filt == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[i] = (line[i] + pred) & 255
            elif filt != 0:
                raise ValueError("bad PNG filter")
        rows.append(line)
        prev = line
    pixels = []
    for line in rows:
        for x in range(width):
            base = x * channels
            if color == 6:
                pixels.append((line[base], line[base + 1], line[base + 2], line[base + 3]))
            elif color == 2:
                pixels.append((line[base], line[base + 1], line[base + 2], 255))
            elif color == 4:
                v = line[base]
                pixels.append((v, v, v, line[base + 1]))
            elif color == 0:
                v = line[base]
                pixels.append((v, v, v, 255))
            else:
                idx = line[base]
                r, g, b = plte[idx * 3:idx * 3 + 3]
                a = trns[idx] if trns and idx < len(trns) else 255
                pixels.append((r, g, b, a))
    return width, height, pixels

ROOT = Path(__file__).resolve().parent.parent
CALL = re.compile(r'\b(?:include_image|INCLUDE_IMAGE)\s*\(\s*"([^"]+)"\s*\)')
IMAGE_EXT = {".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".ppm", ".tga"}
MAX_PIXELS = 1024 * 1024


def resolve_path(spec, source):
    candidates = []
    p = Path(spec)
    if p.is_absolute():
        candidates.append(p)
    else:
        candidates.append(ROOT / p)
        if source is not None:
            candidates.append(source.parent / p)
    for c in candidates:
        if c.is_file():
            return c.resolve()
    raise SystemExit(f"include_image: file not found: {spec}")


def collect(args):
    found = []
    seen = set()
    for arg in args:
        path = Path(arg)
        if not path.is_absolute():
            path = ROOT / path
        if path.suffix.lower() in IMAGE_EXT:
            found.append((arg, path.resolve()))
            continue
        if path.suffix.lower() != ".c":
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for spec in CALL.findall(text):
            resolved = resolve_path(spec, path)
            key = (spec, resolved)
            if key not in seen:
                seen.add(key)
                found.append((spec, resolved))
    return found


def main(argv):
    if len(argv) < 3:
        sys.exit("usage: pack_images.py OUT.c [SOURCE.c ...] [IMAGE ...]")
    out = Path(argv[1])
    entries = collect(argv[2:])
    tmp = out.with_suffix(out.suffix + ".tmp")
    tmp.parent.mkdir(parents=True, exist_ok=True)
    sizes = []
    with tmp.open("w", encoding="ascii") as f:
        f.write('#include "sharkapi.h"\n')
        for i, (name, path) in enumerate(entries):
            if Image is not None:
                with Image.open(path) as img:
                    rgba = img.convert("RGBA")
                    w, h = rgba.size
                    pixels = list(struct.iter_unpack("<BBBB", rgba.tobytes()))
            else:
                try:
                    w, h, pixels = decode_png(path)
                except Exception as exc:
                    sys.exit(f"include_image: {path} needs Pillow ({exc})")
            if w <= 0 or h <= 0 or w * h > MAX_PIXELS:
                sys.exit(f"include_image: {path} too large ({w}x{h}, max {MAX_PIXELS} pixels)")
            sizes.append((w, h))
            data = bytearray()
            for r, g, b, a in pixels:
                data.extend((b, g, r, a))
            f.write(f"static const unsigned char shark_img_{i}_data[] __attribute__((aligned(4))) =\n")
            for pos in range(0, len(data), 48):
                chunk = data[pos:pos + 48]
                f.write('"' + "".join("\\x%02x" % b for b in chunk) + '"\n')
            f.write(";\n")
        f.write("const sharkapi_embedded_image_t shark_embedded_images[] = {\n")
        for i, (name, _) in enumerate(entries):
            escaped = name.replace("\\", "\\\\").replace('"', '\\"')
            w, h = sizes[i]
            f.write(f'    {{"{escaped}", {w}, {h}, (const uint32_t*)shark_img_{i}_data}},\n')
        if not entries:
            f.write('    {0, 0, 0, 0},\n')
        f.write("};\n")
        f.write(f"const int shark_embedded_image_count = {len(entries)};\n")
    text = tmp.read_text(encoding="ascii")
    if not out.exists() or out.read_text(encoding="ascii") != text:
        tmp.replace(out)
    else:
        tmp.unlink()
    print(f"Embedded {len(entries)} image(s) in {out}")


if __name__ == "__main__":
    main(sys.argv)
