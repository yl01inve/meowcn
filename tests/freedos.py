#!/usr/bin/env python3
"""真正的 FreeDOS + QEMU 端對端測試 (HimemX + JEMM386: XMS 與 UMB)。

用法: python3 tests/freedos.py <FreeDOS 1.3 開機磁片.img> <含 HIMEMX.EXE、
       JEMM386.EXE、MEM.EXE 的目錄...>
按鍵經 QEMU 模擬鍵盤 -> SeaBIOS -> INT 9/16h，畫面以 screendump 擷取。
"""
import glob
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PART = 63 * 512
CHS = (64, 16, 63)                      # 32MB


def sh(*args, **kw):
    return subprocess.run(args, check=True, stdout=subprocess.PIPE, **kw).stdout


def find(dirs, name):
    for d in dirs:
        for p in glob.glob(os.path.join(d, "**", "*"), recursive=True):
            if os.path.basename(p).upper() == name:
                return p
    sys.exit("找不到 " + name)


def build_disks(work, boot_src, dirs):
    boot = os.path.join(work, "boot.img")
    shutil.copy(boot_src, boot)
    command = os.path.join(work, "COMMAND.COM")
    with open(command, "wb") as f:
        f.write(sh("mtype", "-i", boot, "::/freedos/bin/command.com"))
    sh("mdeltree", "-i", boot, "::/freedos")
    for n in ("HIMEMX.EXE", "JEMM386.EXE", "MEM.EXE"):
        sh("mcopy", "-o", "-i", boot, find(dirs, n), "::/" + n)
    sh("mcopy", "-o", "-i", boot, command, "::/COMMAND.COM")
    cfg = ("DEVICE=A:\\HIMEMX.EXE\r\nDEVICE=A:\\JEMM386.EXE NOEMS\r\n"
           "DOS=HIGH,UMB\r\nFILES=30\r\n"
           "SHELL=A:\\COMMAND.COM A:\\ /E:1024 /P=A:\\AUTO.BAT\r\n")
    for name, text in (("fdconfig.sys", cfg),
                       ("AUTO.BAT", "@echo off\r\nC:\r\nPROMPT $P$G\r\n")):
        p = os.path.join(work, name)
        open(p, "w", newline="").write(text)
        sh("mcopy", "-o", "-i", boot, p, "::/" + name)

    hd = os.path.join(work, "hd.img")
    sectors = CHS[0] * CHS[1] * CHS[2]
    mbr = bytearray(512)
    mbr[446:462] = struct.pack("<8B2I", 0x80, 1, 1, 0, 0x06, CHS[1] - 1,
                               CHS[2], CHS[0] - 1, 63, sectors - 63)
    mbr[510:] = b"\x55\xaa"
    with open(hd, "wb") as f:
        f.write(mbr)
        f.truncate(sectors * 512)
    drive = "%s@@%d" % (hd, PART)
    sh("mformat", "-i", drive, "-h", str(CHS[1]), "-s", str(CHS[2]),
       "-H", "63", "-T", str(sectors - 63), "::")
    big5 = os.path.join(work, "BIG5.TXT")
    open(big5, "wb").write("小貓中文系統 FreeDOS\r\n".encode("cp950")
                           + b"\xda\xc4\xc4\xc4\xc4\xbf\r\n\xb3\xa4\xa4\xa4\xe5\xb3\r\n"
                             b"\xc0\xc4\xc4\xc4\xc4\xd9\r\n")
    for p in (os.path.join(ROOT, "build", "MEOW.COM"),
              os.path.join(ROOT, "data", "MEOW.DAT"), big5):
        sh("mcopy", "-i", drive, p, "::/")
    return boot, hd, drive


class VM:
    KEYS = {" ": "spc", "\n": "ret", "\b": "backspace", ".": "dot",
            ",": "comma", "/": "slash", "-": "minus", "=": "equal",
            ";": "semicolon", ">": "shift-dot", "\\": "backslash",
            "`": "grave_accent", ":": "shift-semicolon"}

    def __init__(self, work, boot, hd):
        self.work = work
        sock = os.path.join(work, "mon.sock")
        self.p = subprocess.Popen(
            ["qemu-system-i386", "-m", "32", "-display", "none", "-vga", "std",
             "-drive", "file=%s,format=raw,if=floppy" % boot,
             "-drive", "file=%s,format=raw,if=ide,cache=writethrough" % hd,
             "-boot", "a", "-monitor", "unix:%s,server,nowait" % sock])
        for _ in range(100):
            try:
                self.s = socket.socket(socket.AF_UNIX)
                self.s.connect(sock)
                break
            except OSError:
                time.sleep(0.1)
        self.s.settimeout(10)
        self._prompt()

    def _prompt(self):
        buf = b""
        while b"(qemu)" not in buf:
            buf += self.s.recv(4096)

    def cmd(self, line):
        self.s.sendall((line + "\n").encode())
        self._prompt()

    def key(self, name):
        self.cmd("sendkey %s 30" % name)
        time.sleep(0.12)

    def type(self, text, wait=0.0):
        for c in text:
            if c.isupper():
                self.key("shift-" + c.lower())
            else:
                self.key(self.KEYS.get(c, c))
        time.sleep(wait)

    def screen(self, name):
        ppm = os.path.join(self.work, name + ".ppm")
        self.cmd("screendump " + ppm)
        time.sleep(0.5)
        img = Image.open(ppm).convert("RGB")
        img.save(os.path.join(self.work, name + ".png"))
        return img

    def quit(self):
        try:
            self.s.sendall(b"quit\n")
            self.p.wait(10)
        except Exception:
            self.p.kill()


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    work = tempfile.mkdtemp(prefix="meow-fd-")
    boot, hd, drive = build_disks(work, sys.argv[1], sys.argv[2:])
    vm = VM(work, boot, hd)
    results = []

    def fetch(name):
        try:
            return sh("mtype", "-i", drive, "::/" + name,
                      stderr=subprocess.DEVNULL)
        except subprocess.CalledProcessError:
            return None

    def check(label, ok, extra=""):
        results.append(ok)
        print("PASS" if ok else "FAIL", label, "" if ok else extra)

    try:
        time.sleep(22)
        vm.screen("00-boot")
        vm.type("A:\\mem > m0.txt\n", 4)
        vm.type("MEOW\n", 12)
        vm.screen("01-installed")
        vm.type("A:\\mem > m1.txt\n", 4)
        vm.type("cls\n", 2)
        vm.type("type big5.txt\n", 3)
        vm.screen("02-type")

        vm.type("echo ")
        vm.key("ctrl-spc")                       # 中文 (注音)
        vm.type("vu84")
        vm.screen("03-zhuyin")
        vm.type("1")
        vm.key("ctrl-alt-2")                     # 倉頡
        time.sleep(0.5)
        vm.type("l ab ")
        vm.key("ctrl-spc")
        vm.type(" > a.txt\n", 4)
        vm.screen("04-cangjie")

        vm.type("echo ")
        vm.key("ctrl-spc")
        vm.type("l ab ")
        vm.key("backspace")                      # 整字倒退
        vm.key("ctrl-spc")
        vm.type(" > b.txt\n", 4)

        vm.type("MEOW /U\n", 5)
        vm.screen("05-unloaded")
        vm.type("A:\\mem > m2.txt\n", 4)
    finally:
        vm.quit()

    def conv(name):
        """MEM 輸出的 Conventional 列: Total Used Free。回傳 Free。"""
        for line in (fetch(name) or b"").decode("cp437").splitlines():
            if line.startswith("Conventional"):
                return line.split()[-1]

    check("XMS+UMB 常駐後傳統記憶體不變", conv("m0.txt") is not None
          and conv("m0.txt") == conv("m1.txt"), (conv("m0.txt"), conv("m1.txt")))
    check("解除常駐後記憶體復原",
          conv("m0.txt") is not None and conv("m2.txt") == conv("m0.txt"),
          (conv("m0.txt"), conv("m2.txt")))
    a = (fetch("a.txt") or b"").strip().decode("cp950", "replace")
    check("Ctrl+Space 注音 + Ctrl+Alt+2 倉頡 (真實鍵盤)",
          len(a) == 3 and a.endswith("中明"), repr(a))
    b = (fetch("b.txt") or b"").strip().decode("cp950", "replace")
    check("整字倒退", b == "中", repr(b))
    print("畫面與磁碟:", work)
    sys.exit(0 if all(results) else 1)


if __name__ == "__main__":
    main()
