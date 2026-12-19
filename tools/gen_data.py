#!/usr/bin/env python3
# 小貓中文系統 (Meow CN) - 資料產生器
# 產生 DOS 端所需的字型檔與注音輸入法對照表。
#
#   data/MEOW.FNT   Big5 中文字型 (索引: (lead-0xA1)*157 + lowidx, 每字 32 bytes)
#   data/ASCII.FNT  ASCII 半形字型 (256 字, 每字 16 bytes = 16 列 * 8 dots)
#   data/SYM.FNT    注音符號(37) + 聲調(5) 字型, 每字 32 bytes = 16 列 * 16 dots
#   data/ZHUYIN.TBL 注音注音對照表
#   src/meowdata.h  產生的常數
#   src/dachen.h    大千(標準)注音鍵盤對應表
#
# 依賴: python3, pypinyin
import os, sys, struct, hashlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DATA = os.path.join(ROOT, "data")
SRC  = os.path.join(ROOT, "src")
UNIFONT = os.environ.get("UNIFONT_HEX", os.path.join(HERE, "unifont.hex"))

# 注音符號 -> 本系統編號 (1..37)。
# 注意: Unicode 區塊順序是 聲母, 韻母(ㄚ..ㄦ), 介音(ㄧㄨㄩ)，
# 本系統改用標準「聲母, 介音, 韻母」順序，與大千鍵盤一致。
#   1..21  ㄅ..ㄙ    (U+3105..U+3119)
#   22..24 ㄧㄨㄩ    (U+3127..U+3129)
#   25..37 ㄚ..ㄦ    (U+311A..U+3126)
SYM_ORDER = (list(range(0x3105, 0x311A))
             + [0x3127, 0x3128, 0x3129]
             + list(range(0x311A, 0x3127)))
SYM_CODE = {cp: i + 1 for i, cp in enumerate(SYM_ORDER)}
BOPOMOFO = SYM_ORDER
TONE_CP = {1: 0x02C9, 2: 0x02CA, 3: 0x02C7, 4: 0x02CB, 5: 0x02D9}
TONE_CHAR = {0x02C9: 1, 0x02CA: 2, 0x02C7: 3, 0x02CB: 4, 0x02D9: 5}
SYM_TONE_BASE = 100          # code 101..105 = 聲調 1..5

BIG5_LEADS = range(0xA1, 0xFA)
BIG5_LOWS = list(range(0x40, 0x7F)) + list(range(0xA1, 0xFF))
LOW_N = 157


def log(*a):
    print("[gen_data]", *a)


def load_unifont():
    g = {}
    with open(UNIFONT, encoding="utf-8", errors="replace") as f:
        for line in f:
            if ":" not in line:
                continue
            cp, _, hx = line.strip().partition(":")
            try:
                cp = int(cp, 16)
                b = bytes.fromhex(hx)
            except ValueError:
                continue
            g[cp] = b
    return g


def glyph16(glyphs, cp):
    """Return 32-byte 16x16 bitmap (row-major, 2 bytes/row, MSB=left)."""
    b = glyphs.get(cp)
    if not b or len(b) % 16:
        return None
    perrow = len(b) // 16
    out = bytearray(32)
    for r in range(16):
        row = b[r * perrow:(r + 1) * perrow]
        row = row + b"\x00\x00"
        out[r * 2] = row[0]
        out[r * 2 + 1] = row[1]
    return bytes(out)


def glyph8(glyphs, cp):
    """Return 16-byte 8x16 bitmap (row-major, 1 byte/row, MSB=left)."""
    b = glyphs.get(cp)
    if not b or len(b) % 16:
        return b"\x00" * 16
    perrow = len(b) // 16
    out = bytearray(16)
    for r in range(16):
        out[r] = b[r * perrow] if perrow else 0
    return bytes(out)


def parse_bopomofo(s):
    """'ㄒㄧㄠˇ' -> ([14,22,31], 3).  Neutral tone '˙ㄉㄜ' handled."""
    syms, tone = [], 1
    for ch in s:
        cp = ord(ch)
        if cp in TONE_CHAR:
            tone = TONE_CHAR[cp]
        elif cp in SYM_CODE:
            syms.append(SYM_CODE[cp])
        else:
            return None
    if not syms:
        return None
    return syms[:3], tone


def build_fonts(glyphs):
    os.makedirs(DATA, exist_ok=True)
    # ASCII.FNT
    ascii_blob = bytearray()
    for cp in range(256):
        ascii_blob += glyph8(glyphs, cp)
    open(os.path.join(DATA, "ASCII.FNT"), "wb").write(ascii_blob)

    # MEOW.FNT (Big5)
    cjk = bytearray(b"\x00" * 32 * (len(list(BIG5_LEADS)) * LOW_N))
    count = 0
    for hi in BIG5_LEADS:
        for li, lo in enumerate(BIG5_LOWS):
            try:
                ch = bytes((hi, lo)).decode("big5")
            except UnicodeDecodeError:
                continue
            if len(ch) != 1:
                continue
            g = glyph16(glyphs, ord(ch))
            if g is None:
                continue
            idx = (hi - 0xA1) * LOW_N + li
            cjk[idx * 32:idx * 32 + 32] = g
            count += 1
    open(os.path.join(DATA, "MEOW.FNT"), "wb").write(cjk)

    # SYM.FNT
    sym = bytearray()
    for cp in BOPOMOFO:
        sym += glyph16(glyphs, cp) or b"\x00" * 32
    for t in range(1, 6):
        sym += glyph16(glyphs, TONE_CP[t]) or b"\x00" * 32
    open(os.path.join(DATA, "SYM.FNT"), "wb").write(sym)
    return count


def build_zhuyin(glyphs):
    from pypinyin import pinyin, Style
    groups = {}
    for hi in BIG5_LEADS:
        for lo in BIG5_LOWS:
            try:
                ch = bytes((hi, lo)).decode("big5")
            except UnicodeDecodeError:
                continue
            if len(ch) != 1:
                continue
            r = pinyin(ch, style=Style.BOPOMOFO, heteronym=False)
            if not r or not r[0] or not r[0][0]:
                continue
            p = parse_bopomofo(r[0][0])
            if p is None:
                continue
            syms, tone = p
            key = (tuple(syms), tone)
            groups.setdefault(key, []).append((hi << 8) | lo)

    entries = []
    for (syms, tone), cands in groups.items():
        # 保留每個讀音「全部」候選字；Big5 碼遞增 == 常用度近似排序。
        # 不再截斷為 9 個，故所有有讀音的 Big5 字都可選。
        cands = sorted(set(cands))
        entries.append((syms, tone, cands))
    entries.sort(key=lambda e: (e[0], e[1]))

    out = bytearray(b"ZYTB")
    out += struct.pack("<I", len(entries))
    for syms, tone, cands in entries:
        s = list(syms) + [0] * (3 - len(syms))
        out += bytes((len(syms), s[0], s[1], s[2], tone, len(cands)))
        for c in cands:
            out += struct.pack("<H", c)
    open(os.path.join(DATA, "ZHUYIN.TBL"), "wb").write(out)
    selectable = set()
    for _syms, _tone, cands in entries:
        selectable.update(cands)
    return len(entries), groups, selectable


def dachen_map():
    m = [0] * 128
    def put(key, code):
        m[ord(key)] = code
    # rows per 大千 layout
    rows = [
        ("1", 1), ("2", 5), ("3", SYM_TONE_BASE + 3), ("4", SYM_TONE_BASE + 4),
        ("5", 15), ("6", SYM_TONE_BASE + 2), ("7", SYM_TONE_BASE + 5),
        ("8", 25), ("9", 29), ("0", 33), ("-", 37),
        ("q", 2), ("w", 6), ("e", 9), ("r", 12), ("t", 16), ("y", 19),
        ("u", 22), ("i", 26), ("o", 30), ("p", 34),
        ("a", 3), ("s", 7), ("d", 10), ("f", 13), ("g", 17), ("h", 20),
        ("j", 23), ("k", 27), ("l", 31), (";", 35),
        ("z", 4), ("x", 8), ("c", 11), ("v", 14), ("b", 18), ("n", 21),
        ("m", 24), (",", 28), (".", 32), ("/", 36),
    ]
    for k, v in rows:
        put(k, v)
        if k.isalpha():
            put(k.upper(), v)
    return m


LABELS = {
    "TITLE":   "小貓中文系統",
    "MEOW":    "小貓中文",
    "SYSTEM":  "系統",
    "ZH":      "中文",
    "EN":      "英數",
    "HALF":    "半形",
    "FULL":    "全形",
    "ZHUYIN":  "注音",
    "SELWORD": "選字:",
    "TOGGLE":  "Ctrl+Space=中英",
    "QUIT":    "Alt+X=離開",
    "RESIDENT": "已常駐",
    "INSTALLED": "常駐成功",
    "CNVMEM":  "傳統記憶體",
    "FREE":    "剩餘",
    "RESVSIZE": "常駐大小",
    "KB":      "KB",
    "BANNER":  "小貓中文系統 v1.0 - ET3 相容中文環境 (GPL3)",
    "PROMPT":  "小貓> ",
    "SELHINT": "選字(數字鍵選擇, 空白選第一個):",
    "ENTRY":   "鍵入注音或英數, 按 Ctrl+Space 切換, Alt+X 離開",
    "PRESS":   "按任意鍵進入圖形中文畫面...",
    "BYE":     "小貓中文系統已常駐, 回到 DOS。",
    "TESTMODE": "自動測試模式",
}


def write_labels():
    lines = ["/* 自動產生，請勿手改 (tools/gen_data.py) */",
             "#ifndef LABELS_H", "#define LABELS_H"]
    for name, s in LABELS.items():
        b = s.encode("big5")
        lit = "".join("\\x%02X" % c for c in b)
        lines.append('#define LBL_%s "%s"' % (name, lit))
    lines.append("#endif")
    open(os.path.join(SRC, "labels.h"), "w").write("\n".join(lines) + "\n")


def write_headers(ncjk):
    os.makedirs(SRC, exist_ok=True)
    write_labels()
    h = []
    h.append("/* 自動產生，請勿手改 (tools/gen_data.py) */")
    h.append("#ifndef MEOWDATA_H")
    h.append("#define MEOWDATA_H")
    h.append("")
    h.append("#define ASCII_GLYPH_BYTES 16")
    h.append("#define CJK_GLYPH_BYTES   32")
    h.append("#define SYM_GLYPH_BYTES   32")
    h.append("#define ASCII_GLYPH_COUNT 256")
    h.append("#define SYM_BOPOMOFO_COUNT 37")
    h.append("#define SYM_TONE_COUNT     5")
    h.append("#define SYM_GLYPH_COUNT    (SYM_BOPOMOFO_COUNT+SYM_TONE_COUNT)")
    h.append("#define BIG5_LEAD_MIN 0xA1")
    h.append("#define BIG5_LEAD_MAX 0xF9")
    h.append("#define BIG5_LOW_COUNT 157")
    h.append("#define BIG5_GLYPH_COUNT %d" % (89 * LOW_N))
    h.append("")
    h.append("#define SYM_TONE_BASE 100")
    h.append("")
    h.append("#endif")
    open(os.path.join(SRC, "meowdata.h"), "w").write("\n".join(h) + "\n")

    m = dachen_map()
    d = ["/* 自動產生，請勿手改 (tools/gen_data.py) */",
         "#ifndef DACHEN_H", "#define DACHEN_H",
         "/* ascii key -> 0=無, 1..37=注音符號, 101..105=聲調 */",
         "static const unsigned char dachen_map[128] = {"]
    for i in range(0, 128, 16):
        d.append("    " + ", ".join("%3d" % x for x in m[i:i + 16]) + ",")
    d.append("};")
    d.append("#endif")
    open(os.path.join(SRC, "dachen.h"), "w").write("\n".join(d) + "\n")


def main():
    if not os.path.exists(UNIFONT):
        log("ERROR: unifont hex not found at", UNIFONT)
        sys.exit(1)
    log("loading", UNIFONT)
    glyphs = load_unifont()
    log("glyphs:", len(glyphs))
    ncjk = build_fonts(glyphs)
    log("MEOW.FNT CJK glyphs:", ncjk)
    nsyl, groups, selectable = build_zhuyin(glyphs)
    maxcand = max(len(v) for v in groups.values()) if groups else 0
    log("ZHUYIN.TBL syllables:", nsyl,
        "distinct selectable chars:", len(selectable),
        "total candidates:", sum(len(v) for v in groups.values()),
        "max candidates/reading:", maxcand)
    write_headers(ncjk)
    # manifest
    man = []
    for fn in ("MEOW.FNT", "ASCII.FNT", "SYM.FNT", "ZHUYIN.TBL"):
        p = os.path.join(DATA, fn)
        b = open(p, "rb").read()
        man.append("%-12s %8d bytes  sha1=%s" % (fn, len(b), hashlib.sha1(b).hexdigest()))
    open(os.path.join(DATA, "MANIFEST.txt"), "w").write("\n".join(man) + "\n")
    log("done\n" + "\n".join(man))


if __name__ == "__main__":
    main()
