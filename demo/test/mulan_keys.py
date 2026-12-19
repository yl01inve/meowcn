#!/usr/bin/env python3
"""Generate the 大千注音 keystroke script for 木蘭詩 (full text, with punctuation).

For every CJK character of the Big5-normalized text compute its Bopomofo reading
(pypinyin), map the symbols to 大千 keys, then walk the ZHUYIN.TBL candidate
list for that exact (symbols, tone) and emit:
    <symbol keys><tone key or ' ' for 一聲> then '=' per candidate page
    and the final digit 1..9.

Full-width punctuation is emitted with the punctuation prefix key `` ` `` defined
in src/ime.c (`punct_lookup`): prefix then one of , . ; : ? ! / [ ] ( ) < > { } ^ _.
The PUNCT table below must stay byte-for-byte identical to `punct_lookup()`.

The resulting byte stream is fed by `MEOW.EXE /F` to the real ime_key().
"""
import argparse
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))

from gen_data import parse_bopomofo, dachen_map            # noqa: E402
from pypinyin import pinyin, Style                          # noqa: E402

IME_PAGE = 9
PUNCT_PREFIX = "`"

# Unicode full-width punctuation -> punctuation-layer key.
# MUST match punct_lookup() in src/ime.c.
PUNCT = {
    "，": ",", "。": ".", "；": ";", "：": ":", "？": "?", "！": "!",
    "、": "/", "「": "[", "」": "]", "（": "(", "）": ")",
    "《": "<", "》": ">", "〈": "{", "〉": "}", "…": "^", "—": "_",
}


def load_table(path):
    d = open(path, "rb").read()
    assert d[:4] == b"ZYTB", "bad ZHUYIN.TBL magic"
    n = struct.unpack("<I", d[4:8])[0]
    p, tbl = 8, {}
    for _ in range(n):
        ns = d[p]
        syms = tuple(d[p + 1:p + 1 + ns])
        tone = d[p + 4]
        nc = d[p + 5]
        p += 6
        cs = [struct.unpack("<H", d[p + 2 * k:p + 2 * k + 2])[0]
              for k in range(nc)]
        p += 2 * nc
        tbl[(syms, tone)] = cs
    return tbl


def reverse_dachen():
    rev = {}
    m = dachen_map()
    for key in range(128):
        if m[key]:
            rev.setdefault(m[key], chr(key))
    return rev


def keys_for_char(ch, tbl, rev):
    r = pinyin(ch, style=Style.BOPOMOFO, heteronym=False)
    pr = parse_bopomofo(r[0][0])
    if pr is None:
        raise SystemExit("no Bopomofo reading for %r" % ch)
    syms, tone = pr
    cs = tbl.get((tuple(syms), tone))
    if cs is None:
        raise SystemExit("no table entry for %r %s tone %d" % (ch, syms, tone))
    b = ch.encode("big5")
    code = (b[0] << 8) | b[1]
    if code not in cs:
        raise SystemExit("%r %04X not a candidate of %s tone %d"
                         % (ch, code, syms, tone))
    idx = cs.index(code)
    keys = "".join(rev[c] for c in syms)
    keys += " " if tone == 1 else rev[100 + tone]
    keys += "=" * (idx // IME_PAGE) + chr(ord("1") + idx % IME_PAGE)
    return keys, idx, len(cs), tone


def build(text, tbl, rev):
    out, stats, npunct = [], [], 0
    for ch in text:
        if ch in PUNCT:
            out.append(PUNCT_PREFIX + PUNCT[ch])
            stats.append((ch, -1, 0, 0))
            npunct += 1
        else:
            keys, idx, total, tone = keys_for_char(ch, tbl, rev)
            out.append(keys)
            stats.append((ch, idx, total, tone))
    return "".join(out), stats, npunct


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("text")
    ap.add_argument("-o", "--out", default="KEYS.BIN")
    args = ap.parse_args()
    text = open(args.text, encoding="utf-8").read().rstrip("\r\n")
    tbl = load_table(os.path.join(ROOT, "data", "ZHUYIN.TBL"))
    rev = reverse_dachen()
    keys, stats, npunct = build(text, tbl, rev)
    open(args.out, "wb").write(keys.encode("ascii"))
    maxidx = max(s[1] for s in stats)
    maxpage = max(s[1] // IME_PAGE for s in stats)
    print("chars=%d punct=%d cjk=%d keys=%d max_index=%d max_page=%d"
          % (len(stats), npunct, len(stats) - npunct, len(keys), maxidx, maxpage))
