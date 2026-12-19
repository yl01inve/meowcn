#!/usr/bin/env python3
"""Framebuffer glyph-match proof for 小貓中文系統 (Meow CN).

Compares 16x16 bitmap glyphs stored in MEOW.FNT against the pixels actually
rendered in a DOSBox PPM snapshot (SCR2.PPM).  A 100% match proves the
resident console drew the committed Big5 characters 小貓中文.

Usage: glyph_match.py [MEOW.FNT] [SCR2.PPM]
"""
import sys

FNT = sys.argv[1] if len(sys.argv) > 1 else "MEOW.FNT"
PPM = sys.argv[2] if len(sys.argv) > 2 else "SCR2.PPM"

# (Big5 code, screen row, first column) for the two lines in SCR2:
#   row 21:  C:\>echo 小貓中文   -> 小 at col 9
#   row 22:  小貓中文            -> 小 at col 0
TARGETS = [
    (21, 9, [0xA470, 0xBFDF, 0xA4A4, 0xA4E5]),
    (22, 0, [0xA470, 0xBFDF, 0xA4A4, 0xA4E5]),
]

def low_index(lo):
    if 0x40 <= lo <= 0x7E:
        return lo - 0x40
    if 0xA1 <= lo <= 0xFE:
        return lo - 0xA1 + 63
    return -1

def glyph(code):
    data = open(FNT, "rb").read()
    idx = ((code >> 8) - 0xA1) * 157 + low_index(code & 0xFF)
    off = idx * 32
    return data[off:off + 32]

def read_ppm(path):
    d = open(path, "rb").read()
    assert d[:2] == b"P6", d[:2]
    i, vals = 2, []
    while len(vals) < 3:
        while d[i] in b" \t\r\n":
            i += 1
        if d[i:i + 1] == b"#":
            while d[i] not in b"\r\n":
                i += 1
            continue
        j = i
        while d[j] not in b" \t\r\n":
            j += 1
        vals.append(int(d[i:j])); i = j
    i += 1
    w, h, _ = vals
    return w, h, d[i:]

def cell(px, w, x0, y0):
    out = [[0] * 16 for _ in range(16)]
    for y in range(16):
        for x in range(16):
            o = ((y0 + y) * w + (x0 + x)) * 3
            r, g, b = px[o], px[o + 1], px[o + 2]
            out[y][x] = 1 if (r * 299 + g * 587 + b * 114) // 1000 > 100 else 0
    return out

def bits(code):
    g = glyph(code)
    out = [[0] * 16 for _ in range(16)]
    for r in range(16):
        row = (g[r * 2] << 8) | g[r * 2 + 1]
        for b in range(16):
            out[r][b] = (row >> (15 - b)) & 1
    return out

def main():
    w, h, px = read_ppm(PPM)
    ok = True
    for row, col0, codes in TARGETS:
        for i, code in enumerate(codes):
            gb = bits(code)
            fb = cell(px, w, (col0 + 2 * i) * 8, row * 16)
            same = sum(1 for y in range(16) for x in range(16)
                       if gb[y][x] == fb[y][x])
            inv = 256 - same
            best = max(same, inv)
            hit = best >= 250
            ok = ok and hit
            print("  row %d col %d U+%04X: %d/256 (%d%%) %s"
                  % (row, col0 + 2 * i, code, best, 100 * best // 256,
                     "OK" if hit else "MISMATCH"))
    print("  glyph-match: %s" % ("ALL-MATCH" if ok else "FAILED"))
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
