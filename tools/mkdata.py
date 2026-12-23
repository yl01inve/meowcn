#!/usr/bin/env python3
"""產生 data/MEOW.DAT: 常駐程式要放進 XMS 的全部資料 (字型 + 輸入法碼表)。

只用 Python 標準函式庫。來源:
  tools/unifont.hex               GNU Unifont
  tools/tables/cangjie3.txt.gz    倉頡三代 (ibus-table-chinese, freely redistributable)
  tools/tables/word.csv.gz        注音讀音 (libchewing-data, LGPL-2.1-or-later)
  tools/tables/tsi.csv.gz         詞頻與聯想詞 (libchewing-data, LGPL-2.1-or-later)

檔案格式見下方 HEADER；src/meow.asm 的 H_* 常數必須與其一致。
"""
import collections
import csv
import gzip
import io
import os
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TABLES = os.path.join(ROOT, "tools", "tables")

LOWS = list(range(0x40, 0x7F)) + list(range(0xA1, 0xFF))
FONT_SLOTS = (0xF9 - 0xA1 + 1) * len(LOWS)

BOPOMOFO = ([chr(c) for c in range(0x3105, 0x311A)]            # 1..21  ㄅ..ㄙ
            + ["ㄧ", "ㄨ", "ㄩ"]                                  # 22..24
            + [chr(c) for c in range(0x311A, 0x3127)])          # 25..37 ㄚ..ㄦ
SYMBOL = {c: i + 1 for i, c in enumerate(BOPOMOFO)}
TONES = {"ˊ": 2, "ˇ": 3, "ˋ": 4, "˙": 5}                        # 一聲 = 1

# 大千: 依 BOPOMOFO 順序的 37 鍵, 再接聲調 1..5 的鍵 (一聲用空白鍵)
KBD_STD = "1qaz2wsxedcrfv5tgbyhnujm8ik,9ol.0p;/-" + " 6347"
# 倚天 41 鍵 (與 libchewing KB_ET 相同)
KBD_ET = "bpmfdtnlvkhg7c,./j;'sexuaorwiqzy890-=" + " 2341"

LABELS = ["注音", "倉頡", "簡易", "內碼", "符號", "英數",
          "半形", "全形", "聯想", "小貓中文", "倚天", "原碼"]

PUNCT = {",": "，", ".": "。", ";": "；", ":": "：", "?": "？", "!": "！",
         "/": "、", "[": "「", "]": "」", "(": "（", ")": "）", "<": "《",
         ">": "》", "{": "『", "}": "』", "^": "…", "_": "—", "\\": "＼",
         "'": "、", '"': "；", "~": "～", "@": "＠", "#": "＃", "$": "＄",
         "%": "％", "&": "＆", "*": "＊", "+": "＋", "=": "＝", "|": "｜",
         "-": "－"}


def big5(ch):
    """回傳 Big5 碼 (int)；非雙位元組 Big5 回傳 None。"""
    try:
        b = ch.encode("cp950")
    except UnicodeEncodeError:
        return None
    if len(b) != 2 or not 0xA1 <= b[0] <= 0xF9:
        return None
    return b[0] << 8 | b[1]


def rows(name):
    with gzip.open(os.path.join(TABLES, name), "rt", encoding="utf-8") as f:
        for r in csv.reader(f):
            if r and not r[0].startswith("#"):
                yield r


def parse_syllable(s):
    """'ㄒㄧㄠˇ' -> (initial, medial, final, tone)"""
    ini = med = fin = 0
    tone = 1
    for ch in s:
        if ch in TONES:
            tone = TONES[ch]
        elif ch in SYMBOL:
            n = SYMBOL[ch]
            if n <= 21:
                ini = n
            elif n <= 24:
                med = n - 21
            else:
                fin = n - 24
        else:
            return None
    return (ini, med, fin, tone) if ini or med or fin else None


def zy_key(ini, med, fin, tone):
    return ini | med << 5 | fin << 7 | tone << 11


def letters_key(code):
    key = 0
    for i in range(5):
        key = key << 5 | (ord(code[i]) - 96 if i < len(code) else 0)
    return key


def load_phrases():
    char_freq = collections.Counter()
    reading_freq = collections.Counter()
    follow = collections.defaultdict(collections.Counter)
    for r in rows("tsi.csv.gz"):
        word, freq, syls = r[0], int(r[1]), r[2].split()
        for i, ch in enumerate(word):
            char_freq[ch] += freq
            if len(syls) == len(word):
                reading_freq[ch, syls[i]] += freq
        for a, b in zip(word, word[1:]):
            follow[a][b] += freq + 1
    return char_freq, reading_freq, follow


def load_zhuyin(reading_freq):
    table = collections.defaultdict(dict)
    for r in rows("word.csv.gz"):
        ch, syl = r[0], r[2].strip()
        code, parsed = big5(ch), parse_syllable(syl)
        if code is None or parsed is None:
            continue
        freq = reading_freq[ch, syl]
        ini, med, fin, tone = parsed
        for t in (tone, 0):                      # 0 = 未標聲調的預覽
            table[zy_key(ini, med, fin, t)][code] = max(
                freq, table[zy_key(ini, med, fin, t)].get(code, 0))
    return {k: sorted(v, key=lambda c: (-v[c], c)) for k, v in table.items()}


def load_cangjie(char_freq):
    codes = []
    inside = False
    with gzip.open(os.path.join(TABLES, "cangjie3.txt.gz"), "rt",
                   encoding="utf-8") as f:
        for line in f:
            if line.startswith("BEGIN_TABLE"):
                inside = True
            elif line.startswith("END_TABLE"):
                break
            elif inside:
                p = line.rstrip("\n").split("\t")
                if len(p) < 3 or len(p[1]) != 1:
                    continue
                code, ch, rank = p[0], p[1], int(p[2])
                b = big5(ch)
                if b and 1 <= len(code) <= 5 and all("a" <= c <= "z" for c in code):
                    codes.append((code, ch, b, rank))
    cj = collections.defaultdict(dict)
    quick = collections.defaultdict(dict)
    for code, ch, b, rank in codes:
        score = (char_freq[ch], rank, -b)
        cj[letters_key(code)][b] = score
        short = code if len(code) == 1 else code[0] + code[-1]
        k = (ord(short[0]) - 96) << 5 | (ord(short[1]) - 96 if len(short) > 1 else 0)
        quick[k][b] = score

    def ordered(t):
        return {k: sorted(v, key=v.get, reverse=True) for k, v in t.items()}
    return ordered(cj), ordered(quick)


def load_assoc(follow):
    out = {}
    for ch, nxt in follow.items():
        head = big5(ch)
        if head is None:
            continue
        cands = [big5(c) for c, _ in sorted(nxt.items(), key=lambda x: (-x[1], x[0]))]
        cands = [c for c in cands if c][:27]
        if cands:
            out[head] = cands
    return out


def build_font():
    glyphs = {}
    with open(os.path.join(ROOT, "tools", "unifont.hex"), encoding="ascii") as f:
        for line in f:
            cp, _, hx = line.strip().partition(":")
            glyphs[int(cp, 16)] = bytes.fromhex(hx)
    font = bytearray(32 * FONT_SLOTS)
    for hi in range(0xA1, 0xFA):
        for li, lo in enumerate(LOWS):
            try:
                ch = bytes((hi, lo)).decode("cp950")
            except UnicodeDecodeError:
                continue
            g = glyphs.get(ord(ch)) if len(ch) == 1 else None
            if not g:
                continue
            if len(g) == 16:                     # 半形字形放在全形格中央
                g = b"".join(struct.pack(">H", x << 4) for x in g)
            off = ((hi - 0xA1) * len(LOWS) + li) * 32
            font[off:off + 32] = g
    return bytes(font)


def words(values):
    return struct.pack("<%dH" % len(values), *values)


def main():
    char_freq, reading_freq, follow = load_phrases()
    zy = load_zhuyin(reading_freq)
    cj, quick = load_cangjie(char_freq)
    assoc = load_assoc(follow)

    header_size = 84
    body = io.BytesIO()

    def add(blob):
        off = header_size + body.tell()
        body.write(blob)
        if len(blob) & 1:                        # XMS 搬移長度/位移維持偶數
            body.write(b"\0")
        return off

    font_off = add(build_font())

    def add_index(table):
        records = []
        for key in sorted(table):
            off = add(words(table[key]))
            records.append(struct.pack("<IIH", key, off, len(table[key])))
        return add(b"".join(records)), len(records)

    indexes = [add_index(t) for t in (zy, cj, quick, assoc)]

    symbols = [hi << 8 | lo for hi in (0xA1, 0xA2, 0xA3) for lo in LOWS
               if not (hi == 0xA3 and lo > 0xBF) and _decodes(hi, lo)]
    sym_off = add(words(symbols))

    full = []
    for a in range(0x20, 0x80):
        ch = "\u3000" if a == 0x20 else chr(a + 0xFEE0)
        full.append(big5(ch) or big5(PUNCT.get(chr(a), "")or "\u3000") or 0)
    full_off = add(words(full))
    punct_off = add(words([big5(PUNCT[chr(a)]) if chr(a) in PUNCT else 0
                           for a in range(0x20, 0x80)]))

    def keymap(keys):
        assert len(keys) == 42 and len(set(keys)) == 42, keys
        m = bytearray(128)
        for code, k in enumerate(keys, 1):
            if k != " ":
                m[ord(k)] = code
        return bytes(m)
    kbd_std_off = add(keymap(KBD_STD))
    kbd_et_off = add(keymap(KBD_ET))

    tone_glyphs = [big5(c) or 0 for c in "ˉˊˇˋ˙"]
    bpmf = [0] + [big5(c) for c in BOPOMOFO] + tone_glyphs
    bpmf_off = add(words(bpmf))
    roots_off = add(words([0] + [big5(c) for c in
                                 "日月金木水火土竹戈十大中一弓人心手口尸廿山女田難卜重"]))
    labels = b"".join(s.encode("cp950").ljust(8, b" ") for s in LABELS)
    label_off = add(labels)

    total = header_size + body.tell()
    header = struct.pack("<8sI8I2I5I I", b"MEOWDAT2", font_off,
                         *[x for pair in indexes for x in pair],
                         sym_off, len(symbols),
                         full_off, punct_off, kbd_std_off, kbd_et_off, bpmf_off,
                         roots_off)
    header += struct.pack("<II", label_off, total)
    header_fixed = header
    assert len(header_fixed) == header_size, len(header_fixed)

    os.makedirs(os.path.join(ROOT, "data"), exist_ok=True)
    with open(os.path.join(ROOT, "data", "MEOW.DAT"), "wb") as f:
        f.write(header_fixed + body.getvalue())
    print("MEOW.DAT %d bytes: zhuyin %d keys, cangjie %d, quick %d, assoc %d, symbols %d"
          % (total, len(zy), len(cj), len(quick), len(assoc), len(symbols)))


def _decodes(hi, lo):
    try:
        return len(bytes((hi, lo)).decode("cp950")) == 1
    except UnicodeDecodeError:
        return False


if __name__ == "__main__":
    main()
