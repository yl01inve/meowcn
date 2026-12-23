#!/usr/bin/env python3
"""真實鍵盤端對端測試: 在 Xvfb 的 DOSBox 視窗用 XTEST 打字。

涵蓋 INT 9 熱鍵、DOSBox shell 行編輯、整字倒退。需要 Xvfb 與 libXtst。
"""
import ctypes
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dos import *  # noqa: E402,F403

X = ctypes.CDLL("libX11.so.6")
T = ctypes.CDLL("libXtst.so.6")
X.XOpenDisplay.restype = ctypes.c_void_p
for fn in (X.XFlush, X.XCloseDisplay):
    fn.argtypes = [ctypes.c_void_p]
X.XStringToKeysym.restype = ctypes.c_ulong
X.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
T.XTestFakeKeyEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int,
                                ctypes.c_ulong]
T.XTestFakeMotionEvent.argtypes = [ctypes.c_void_p, ctypes.c_int,
                                   ctypes.c_int, ctypes.c_int, ctypes.c_ulong]
SYMS = {" ": "space", "\n": "Return", "\b": "BackSpace", "/": "slash",
        ".": "period", ",": "comma", "-": "minus", "=": "equal",
        ";": "semicolon", "`": "grave", "\\": "backslash"}


class Keyboard:
    def __init__(self, display):
        self.d = X.XOpenDisplay(display.encode())
        T.XTestFakeMotionEvent(self.d, 0, 200, 200, 0)
        X.XFlush(self.d)

    def event(self, name, down):
        sym = X.XStringToKeysym(name.encode())
        T.XTestFakeKeyEvent(self.d, X.XKeysymToKeycode(self.d, sym), down, 0)
        X.XFlush(self.d)
        time.sleep(0.04)

    def press(self, name, *mods):
        for m in mods:
            self.event(m, 1)
        self.event(name, 1)
        self.event(name, 0)
        for m in reversed(mods):
            self.event(m, 0)
        time.sleep(0.12)

    def type(self, text):
        for c in text:
            if c == ">":
                self.press("period", "Shift_L")
            else:
                self.press(SYMS.get(c, c))


def main():
    w = workdir()
    conf = os.path.join(w, "dosbox.conf")
    with open(conf, "w") as f:
        f.write("[sdl]\noutput=surface\nusescancodes=false\n[cpu]\ncycles=max\n"
                "[dos]\nxms=true\numb=true\n[autoexec]\nmount c %s\nc:\n"
                "MEOW > M.LOG\ncls\n" % w)
    fbdir = os.path.join(w, "xvfb")
    os.makedirs(fbdir)
    rfd, wfd = os.pipe()
    x = subprocess.Popen(["Xvfb", "-displayfd", str(wfd), "-screen", "0",
                          "800x600x24", "-fbdir", fbdir],
                         pass_fds=(wfd,), stderr=subprocess.DEVNULL)
    os.close(wfd)
    with os.fdopen(rfd) as f:
        disp = ":" + f.readline().strip()
    box = subprocess.Popen(["dosbox", "-conf", conf],
                           env=dict(os.environ, DISPLAY=disp,
                                    SDL_AUDIODRIVER="dummy"),
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    results = []

    def check(name, got, want):
        ok = got == want
        results.append(ok)
        print("PASS" if ok else "FAIL", name,
              "" if ok else "got %r want %r" % (got, want))

    try:
        time.sleep(6)
        k = Keyboard(disp)

        k.type("echo ")
        k.press("space", "Control_L")           # 中文 (注音)
        k.type("vu84")                           # ㄒㄧㄚˋ
        k.type("1")
        k.press("space", "Control_L")
        k.type(" > a.txt\n")
        time.sleep(1)
        got = read(w, "A.TXT")
        check("Ctrl+Space + 注音", got and len(got.strip()), 2)

        k.press("2", "Control_L", "Alt_L")       # 倉頡
        k.type("echo ")                          # 仍在中文模式: 字母=字根
        k.press("space", "Control_L")            # 英數
        k.type("echo ")
        k.press("space", "Control_L")
        k.type("l ab ")                          # 中 明
        k.press("space", "Control_L")
        k.type(" > b.txt\n")
        time.sleep(1)
        got = (read(w, "B.TXT") or b"").decode("cp950", "replace").strip()
        check("Ctrl+Alt+2 倉頡", got.endswith("中明"), True)
        k.press("Escape")

        k.type("echo ")
        k.press("space", "Control_L")
        k.type("l ab ")
        k.press("BackSpace")                     # 一次刪掉整個「明」
        k.press("space", "Control_L")
        k.type(" > c.txt\n")
        time.sleep(1)
        got = (read(w, "C.TXT") or b"").decode("cp950", "replace").strip()
        check("整字倒退", got, "中")

        k.press("1", "Control_L", "Alt_L")       # 注音
        time.sleep(1)
        with open(os.path.join(fbdir, "Xvfb_screen0"), "rb") as f:
            raw = f.read()
        import struct
        from PIL import Image
        h = struct.unpack(">25I", raw[:100])
        img = Image.frombuffer("RGB", (h[4], h[5]),
                               raw[h[0] + h[19] * 12:], "raw", "BGRX", h[12], 1)
        img.crop(img.getbbox()).save(os.path.join(w, "screen.png"))
    finally:
        box.kill()
        x.kill()
        x.wait()
    print("workdir", w)
    sys.exit(0 if all(results) else 1)


if __name__ == "__main__":
    main()
