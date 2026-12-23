#!/usr/bin/env python3
"""自動回歸測試 (headless DOSBox)。用法: python3 tests/run.py [名稱片段...]

按鍵由 KTEST.COM 放進 BIOS 鍵盤緩衝區，經常駐的 INT 16h -> 輸入法，
與真實鍵盤走同一條路。注音讀音與倉頡碼取自原始碼表，候選位置取自 MEOW.DAT。
"""
import gzip
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__))), "tools"))
from dos import *  # noqa: E402,F403
import mkdata  # noqa: E402

DAT = open(os.path.join(ROOT, "data", "MEOW.DAT"), "rb").read()


def index(header_off):
    off, n = struct.unpack_from("<II", DAT, header_off)
    out = {}
    for i in range(n):
        key, o, c = struct.unpack_from("<IIH", DAT, off + i * 10)
        out[key] = list(struct.unpack_from("<%dH" % c, DAT, o))
    return out


ZY, CJ, SX, ASSOC = index(12), index(20), index(28), index(36)
PUNCT_KEY = {}
for k, v in mkdata.PUNCT.items():
    PUNCT_KEY.setdefault(mkdata.big5(v), k)


def pick(pos):
    """在候選清單中翻頁並選取第 pos 個。"""
    return keys("=" * (pos // 9) + str(pos % 9 + 1))


def readings():
    out = {}
    for r in mkdata.rows("word.csv.gz"):
        out.setdefault(r[0], []).append(r[2].strip())
    return out


def cj_codes():
    out = {}
    with gzip.open(os.path.join(mkdata.TABLES, "cangjie3.txt.gz"), "rt",
                   encoding="utf-8") as f:
        for line in f:
            p = line.rstrip("\n").split("\t")
            if len(p) == 3 and p[0].isalpha():
                out.setdefault(p[1], []).append(p[0])
    return out


READINGS, CODES = readings(), cj_codes()


def punct(code):
    return keys("`") + keys(PUNCT_KEY[code])


def type_zhuyin(text, layout=mkdata.KBD_STD):
    out = []
    for ch in text:
        code = mkdata.big5(ch)
        if code in PUNCT_KEY:
            out.append(punct(code))
            continue
        best = None
        for syl in READINGS[ch]:
            ini, med, fin, tone = mkdata.parse_syllable(syl)
            cands = ZY[mkdata.zy_key(ini, med, fin, tone)]
            if code in cands and (best is None or cands.index(code) < best[0]):
                best = (cands.index(code), ini, med, fin, tone)
        pos, ini, med, fin, tone = best
        seq = "".join(layout[i - 1] for i in
                      (ini, med and med + 21, fin and fin + 24) if i)
        seq += " " if tone == 1 else layout[36 + tone]
        out.append(keys(seq) + pick(pos))
    return b"".join(out)


def type_cangjie(text):
    out = []
    for ch in text:
        code = mkdata.big5(ch)
        if code in PUNCT_KEY:
            out.append(punct(code))
            continue
        c = min(CODES[ch], key=len)
        cands = CJ[mkdata.letters_key(c)]
        out.append(keys(c + " ") + (pick(cands.index(code))
                                    if len(cands) > 1 else b""))
    return b"".join(out)


def type_keys(script, args="", files=(), pre=(), post=()):
    """安裝後執行按鍵腳本，回傳 (應用程式收到的位元組, 工作目錄)。"""
    w = workdir()
    with open(os.path.join(w, "KEYS.BIN"), "wb") as f:
        f.write(script)
    for name, data in files:
        with open(os.path.join(w, name), "wb") as f:
            f.write(data)
    dosbox(w, list(pre) + ["MEOW %s > M.LOG" % args, "KTEST"] + list(post),
           timeout=180)
    raw = read(w, "OUT.BIN")
    assert raw is not None, "KTEST 沒有輸出 (當掉?)"
    return raw[0::2], w


def expect(script, want, args=""):
    got, _ = type_keys(script, args)
    want = want.encode("cp950") if isinstance(want, str) else want
    assert got == want, "got %r\nwant %r\n(共同前綴 %d bytes)" % (
        got[:80], want[:80],
        next((i for i, (a, b) in enumerate(zip(got, want)) if a != b),
             min(len(got), len(want))))


def article(name):
    with open(os.path.join(ROOT, "tests", "texts", name), encoding="utf-8") as f:
        return "".join(f.read().split())


def chunks(text, n=300):
    return [text[i:i + n] for i in range(0, len(text), n)]


# ---- 測試 -------------------------------------------------------------------
def test_memory_umb():
    """UMB: 傳統記憶體佔用 0"""
    w = workdir()
    dosbox(w, ["mem > M0.TXT", "MEOW > M.LOG", "mem > M1.TXT"])
    a, b = (read(w, n).decode("cp950").split("Kb free conventional")[0].split()[-1]
            for n in ("M0.TXT", "M1.TXT"))
    assert a == b, (a, b)
    assert "UMB" in read(w, "M.LOG").decode("cp950")


def test_memory_low():
    """/L (無 UMB): 傳統記憶體佔用約 6.6KB"""
    w = workdir()
    dosbox(w, ["mem > M0.TXT", "MEOW /L > M.LOG", "mem > M1.TXT"])
    a, b = (int(read(w, n).decode("cp950").split("Kb free conventional")[0].split()[-1])
            for n in ("M0.TXT", "M1.TXT"))
    assert 0 < a - b <= 7, (a, b)


def test_zhuyin_luoshen():
    """注音打完《洛神賦》"""
    for part in chunks(article("luoshenfu.txt")):
        expect(CTRL_SPACE + type_zhuyin(part), part)


def test_zhuyin_mulan_eten_keyboard():
    """倚天鍵盤打完《木蘭詩》"""
    for part in chunks(article("mulan.txt")):
        expect(type_zhuyin(part, mkdata.KBD_ET), part, args="/E /C")


def test_cangjie_luoshen():
    """倉頡打完《洛神賦》"""
    for part in chunks(article("luoshenfu.txt")):
        expect(CTRL_SPACE + NEXT_METHOD + type_cangjie(part), part)


def test_cangjie_all_big5_sample():
    """倉頡: 一二級漢字抽樣 (含罕用字)"""
    chars = [bytes((h, l)).decode("cp950")
             for h in range(0xA4, 0xFA) for l in mkdata.LOWS
             if mkdata._decodes(h, l) and not 0xC6 <= h <= 0xC8]
    sample = "".join(chars[::29])
    for part in chunks(sample, 250):
        expect(CTRL_SPACE + NEXT_METHOD + type_cangjie(part), part)


def test_simplex():
    """簡易: 首尾碼 + 空白換頁"""
    cands = SX[(ord("a") - 96) << 5 | (ord("b") - 96)]      # ab
    target = 0xA9FA if 0xA9FA in cands else cands[11]
    pos = cands.index(target)
    script = (CTRL_SPACE + NEXT_METHOD * 2 + keys("ab")
              + keys(" " * (pos // 9)) + keys(str(pos % 9 + 1)))
    expect(script, struct.pack(">H", target))


def test_hex_and_symbols():
    """內碼與符號表"""
    script = (CTRL_SPACE + NEXT_METHOD * 3 + keys("a4a4") + keys("A4E5")
              + NEXT_METHOD + keys("2") + keys("=") + keys("1")
              + keys("\x1b") + keys("a440"))
    sym = [struct.unpack_from("<H", DAT, struct.unpack_from("<I", DAT, 44)[0]
                              + 2 * i)[0] for i in (1, 9)]
    expect(script, "中文".encode("cp950") + struct.pack(">2H", *sym)
           + b"\xa4\x40")


def test_fullwidth_punct_english():
    """英數 / 全形 / 標點前導鍵"""
    script = (keys("Ab1 ") + SHIFT_SPACE + keys("Ab1") + SHIFT_SPACE
              + CTRL_SPACE + punct(0xA141) + punct(0xA143) + keys("`")
              + keys("?") + CTRL_SPACE + keys("z"))
    expect(script, b"Ab1 " + "Ａｂ１，。？".encode("cp950") + b"z")


def test_editing_keys():
    """組字中 Backspace/Esc；非組字鍵放行"""
    script = (CTRL_SPACE + keys("5j/") + keys("\b") * 3 + keys("su3")
              + keys("3") + keys("\b") + ext(0x01, 27) + ext(0x48) + ext(0x3B)
              + keys("\r"))
    got, _ = type_keys(script)
    first = struct.pack(">H", ZY[mkdata.zy_key(
        *mkdata.parse_syllable("ㄋㄧˇ"))][2])
    assert got == first + b"\b\x1b\x00\x00\r", got


def test_zhuyin_typeahead():
    """注音選字中直接打下一字，自動送出第一候選"""
    k1 = ZY[mkdata.zy_key(*mkdata.parse_syllable("ㄋㄧˇ"))][0]
    k2 = ZY[mkdata.zy_key(*mkdata.parse_syllable("ㄏㄠˇ"))][0]
    expect(CTRL_SPACE + keys("su3cl3") + keys(" "), struct.pack(">2H", k1, k2))


def test_association():
    """聯想詞: Alt+數字"""
    zhong = 0xA4A4
    nxt = ASSOC[zhong]
    nxt2 = ASSOC[nxt[0]]
    script = (CTRL_SPACE + type_zhuyin("中") + alt_digit(1) + alt_digit(2))
    expect(script, struct.pack(">3H", zhong, nxt[0], nxt2[1]))


def test_association_off():
    """/P 關閉聯想時 Alt+數字放行"""
    expect(type_zhuyin("中") + alt_digit(1), b"\xa4\xa4\x00", args="/C /P")


def test_screen_and_status():
    """畫面: Big5/表格線渲染、輸入列、游標"""
    box = (b"\xda\xc4\xc4\xc4\xc4\xbf\r\n\xb3\xa4\xa4\xa4\xe5\xb3\r\n"
           b"\xc0\xc4\xc4\xc4\xc4\xd9\r\n")
    script = CTRL_SPACE + keys("vul") + snap(1)
    _, w = type_keys(script, files=[("BOX.TXT", box)],
                     pre=[], post=[])
    w2 = workdir()
    open(os.path.join(w2, "BOX.TXT"), "wb").write(box)
    open(os.path.join(w2, "KEYS.BIN"), "wb").write(script)
    dosbox(w2, ["MEOW > M.LOG", "cls", "type BOX.TXT", "KTEST"])
    s = Snapshot(read(w2, "SNAP1.BIN"))
    rows = [s.cells[r * 160:r * 160 + 12:2] for r in range(5)]
    at = next(i for i, r in enumerate(rows) if r.startswith(b"\xda\xc4"))

    def ink(col, row, width=8):
        return [[s.pixel(col * 8 + x, row * 18 + y) != 0
                 for x in range(width)] for y in range(18)]
    # 直線: 上下貫通整列高度，且寬度只有一格
    side = ink(0, at + 1)
    full = [x for x in range(8) if all(side[y][x] for y in range(18))]
    assert full, "左邊框沒有貫通"
    assert ink(5, at + 1) == side, "右邊框與左邊框不一致"
    # 中文字 = 字型檔點陣
    font = struct.unpack_from("<I", DAT, 8)[0]
    glyph = DAT[font + ((0xA4 - 0xA1) * 157 + 0xA4 - 0xA1 + 63) * 32:][:32]
    want = [[bool(glyph[y * 2 + x // 8] & 0x80 >> x % 8) for x in range(16)]
            for y in range(16)]
    assert ink(1, at + 1, 16)[1:17] == want, "「中」的點陣不符"
    # 輸入列有反白的輸入法名稱
    assert s.pixel(1, 457) == 1 and s.pixel(300, 453) == 7
    s.png(os.path.join(w2, "screen.png"))


def test_redirect_untouched():
    """輸出重導向到檔案不受常駐程式影響"""
    w = workdir()
    dosbox(w, ["echo abc > A.TXT", "MEOW > M.LOG", "echo abc > B.TXT"])
    assert read(w, "A.TXT") == read(w, "B.TXT") != None


def test_graphics_mode_and_back():
    """切到圖形模式讓出畫面，切回文字模式恢復中文"""
    w = workdir()
    src = os.path.join(w, "g.asm")
    open(src, "w").write(
        "org 0x100\n mov ax,0x13\n int 0x10\n mov ah,0xF\n int 0x10\n"
        " mov [m],al\n mov ah,0x11\n int 0x16\n mov ax,3\n int 0x10\n"
        " mov ah,0x3C\n xor cx,cx\n mov dx,f\n int 0x21\n mov bx,ax\n"
        " mov ah,0x40\n mov cx,1\n mov dx,m\n int 0x21\n mov ax,0x4C00\n"
        " int 0x21\nf db 'MODE.BIN',0\nm db 0\n")
    subprocess.run(["nasm", "-f", "bin", "-o", os.path.join(w, "G.COM"), src],
                   check=True)
    open(os.path.join(w, "Z.TXT"), "wb").write("中文\r\n".encode("cp950"))
    dosbox(w, ["MEOW > M.LOG", "G", "type Z.TXT", "KTEST"])
    assert read(w, "MODE.BIN") == b"\x13"
    s = Snapshot(read(w, "SNAP0.BIN"))
    assert "中文" in s.text()
    assert s.pixel(1, 457) == 7, "狀態列沒有恢復"


def test_unload():
    """/U 解除常駐: 記憶體與中斷向量復原"""
    w = workdir()
    src = os.path.join(w, "v.asm")
    open(src, "w").write(
        "org 0x100\n xor ax,ax\n mov es,ax\n mov si,list\n mov di,buf\n"
        " mov cx,5\nl: lodsb\n movzx bx,al\n shl bx,2\n mov eax,[es:bx]\n"
        " mov [di],eax\n add di,4\n loop l\n mov ah,0x3C\n xor cx,cx\n"
        " mov dx,f\n int 0x21\n mov bx,ax\n mov ah,0x40\n mov cx,20\n"
        " mov dx,buf\n int 0x21\n mov ax,0x4C00\n int 0x21\n"
        "list db 8,9,0x10,0x16,0x2F\nf db 'V.BIN',0\nbuf times 20 db 0\n")
    subprocess.run(["nasm", "-f", "bin", "-o", os.path.join(w, "V.COM"), src],
                   check=True)
    cmds = ["mem > M0.TXT", "V", "copy V.BIN V0.BIN > NUL"]
    for low in ("", "/L"):
        cmds += ["MEOW %s > M.LOG" % low, "MEOW /U > U.LOG"]
    cmds += ["mem > M1.TXT", "V"]
    dosbox(w, cmds)
    assert b"unloaded" in read(w, "U.LOG")
    assert read(w, "V0.BIN") == read(w, "V.BIN"), "中斷向量未復原"
    assert read(w, "M0.TXT") == read(w, "M1.TXT"), "記憶體未歸還"


def test_already_resident_and_errors():
    """重複安裝、缺少 XMS 時給訊息而非當機"""
    w = workdir()
    dosbox(w, ["MEOW > M.LOG", "MEOW > M2.LOG"])
    assert "已常駐" in read(w, "M2.LOG").decode("cp950")
    w = workdir()
    dosbox(w, ["MEOW > M.LOG", "echo ok > OK.TXT"], dos_options="xms=false")
    assert b"XMS" in read(w, "M.LOG") and read(w, "OK.TXT")


def test_run_from_path():
    """從別的目錄經 PATH 啟動，仍找得到 MEOW.DAT"""
    w = workdir()
    os.mkdir(os.path.join(w, "SUB"))
    dosbox(w, ["set PATH=C:\\", "cd SUB", "MEOW > M.LOG", "mem > C:\\M.TXT"])
    assert "安裝完成" in read(w, "SUB/M.LOG").decode("cp950")


def test_other_vga_chipsets():
    """vgaonly / ET4000 / ET3000: 寫屏與畫面起點偵測"""
    for machine in ("vgaonly", "svga_et4000", "svga_et3000", "svga_paradise"):
        w = workdir()
        open(os.path.join(w, "Z.TXT"), "wb").write("中文\r\n".encode("cp950"))
        dosbox(w, ["MEOW > M.LOG", "cls", "type Z.TXT", "KTEST"],
               machine=machine)
        s = Snapshot(read(w, "SNAP0.BIN"))
        assert "中文" in s.text(), (machine, s.text()[:200])
        assert s.pixel(1, 457) == 7, (machine, "狀態列")


def main():
    tests = [(n, f) for n, f in globals().items() if n.startswith("test_")
             and (len(sys.argv) == 1 or any(a in n for a in sys.argv[1:]))]
    failed = 0
    for name, fn in tests:
        try:
            fn()
            print("PASS", name, "-", fn.__doc__, flush=True)
        except Exception as e:  # noqa: BLE001
            failed += 1
            print("FAIL", name, "-", fn.__doc__, "\n    ", repr(e)[:600], flush=True)
    print("%d/%d passed" % (len(tests) - failed, len(tests)))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
