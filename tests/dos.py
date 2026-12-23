"""測試共用: 在 headless DOSBox 執行批次指令、建立按鍵腳本、解讀畫面擷取。"""
import os
import shutil
import subprocess
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

CTRL, ALT, SHIFT = 4, 8, 2
PALETTE = [(0, 0, 0), (0, 0, 170), (0, 170, 0), (0, 170, 170), (170, 0, 0),
           (170, 0, 170), (170, 85, 0), (170, 170, 170), (85, 85, 85),
           (85, 85, 255), (85, 255, 85), (85, 255, 255), (255, 85, 85),
           (255, 85, 255), (255, 255, 85), (255, 255, 255)]
SCAN = dict(zip("1234567890-=", range(0x02, 0x0E)))
SCAN.update(zip("qwertyuiop[]", range(0x10, 0x1C)))
SCAN.update(zip("asdfghjkl;'`", range(0x1E, 0x2A)))
SCAN.update(zip("\\zxcvbnm,./", range(0x2B, 0x36)))
SCAN.update({" ": 0x39, "\r": 0x1C, "\b": 0x0E, "\x1b": 0x01})
SHIFTED = dict(zip('!@#$%^&*()_+{}:"~|<>?', "1234567890-=[];'`\\,./"))


def key(ch, flags=0, scan=None):
    if scan is None:
        base = SHIFTED.get(ch, ch.lower())
        scan = SCAN[base]
    return bytes((ord(ch), scan, flags, 0))


def keys(text):
    return b"".join(key(c, SHIFT if c in SHIFTED or c.isupper() else 0)
                    for c in text)


CTRL_SPACE = key(" ", CTRL)
SHIFT_SPACE = key(" ", SHIFT)
NEXT_METHOD = bytes((0x1C, 0x2B, CTRL, 0))


def ext(scan, ascii_=0):
    return bytes((ascii_, scan, 0, 0))


def alt_digit(n):
    return bytes((0, 0x77 + n, ALT, 0))


def snap(n):
    return bytes((n, 0xFF, 0, 0))


def build_tools(work):
    subprocess.run(["nasm", "-f", "bin", "-o", os.path.join(work, "KTEST.COM"),
                    os.path.join(ROOT, "tests", "ktest.asm")], check=True)
    shutil.copy(os.path.join(ROOT, "build", "MEOW.COM"), work)
    shutil.copy(os.path.join(ROOT, "data", "MEOW.DAT"), work)


def workdir():
    work = tempfile.mkdtemp(prefix="meow-")
    build_tools(work)
    return work


def dosbox(work, commands, dos_options="xms=true\numb=true", timeout=90,
           machine="svga_s3"):
    conf = os.path.join(work, "dosbox.conf")
    with open(conf, "w", newline="\r\n") as f:
        f.write("[dosbox]\nmachine=%s\nmemsize=16\n[cpu]\ncycles=max\n"
                % machine)
        f.write("[dos]\n%s\n[autoexec]\nmount c %s\nc:\n" % (dos_options, work))
        f.write("\n".join(commands) + "\nexit\n")
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    subprocess.run(["dosbox", "-conf", conf], env=env, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                   timeout=timeout)


def dosbox_screen(work, commands, seconds=12, path=None,
                  dos_options="xms=true\numb=true"):
    """在 Xvfb 上跑 DOSBox，過 seconds 秒擷取實際顯示的畫面 (PIL Image)。"""
    import struct
    import time
    from PIL import Image
    fbdir = os.path.join(work, "xvfb")
    os.makedirs(fbdir, exist_ok=True)
    conf = os.path.join(work, "dosbox.conf")
    with open(conf, "w", newline="\r\n") as f:
        f.write("[sdl]\noutput=surface\n[dosbox]\nmachine=svga_s3\n"
                "[cpu]\ncycles=max\n[dos]\n%s\n[autoexec]\n"
                "mount c %s\nc:\n" % (dos_options, work))
        f.write("\n".join(commands) + "\n")
    rfd, wfd = os.pipe()                        # 讓 Xvfb 自己挑空的 display
    x = subprocess.Popen(["Xvfb", "-displayfd", str(wfd), "-screen", "0",
                          "800x600x24", "-fbdir", fbdir],
                         pass_fds=(wfd,), stderr=subprocess.DEVNULL)
    os.close(wfd)
    d = None
    try:
        with os.fdopen(rfd) as f:
            disp = ":" + f.readline().strip()
        d = subprocess.Popen(["dosbox", "-conf", conf],
                             env=dict(os.environ, DISPLAY=disp,
                                      SDL_AUDIODRIVER="dummy"),
                             stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL)
        time.sleep(seconds)
        with open(os.path.join(fbdir, "Xvfb_screen0"), "rb") as f:
            raw = f.read()
    finally:
        if d:
            d.kill()
        x.kill()
        x.wait()
    hdr = struct.unpack(">25I", raw[:100])
    w, h, stride = hdr[4], hdr[5], hdr[12]
    off = hdr[0] + hdr[19] * 12
    img = Image.frombuffer("RGB", (w, h), raw[off:off + stride * h],
                           "raw", "BGRX", stride, 1)
    box = img.getbbox()
    img = img.crop(box) if box else img
    if path:
        img.save(path)
    return img


def read(work, name):
    path = os.path.join(work, name)
    if not os.path.exists(path):
        return None
    with open(path, "rb") as f:
        return f.read()


class Snapshot:
    def __init__(self, data):
        assert data and len(data) == 4000 + 4 * 38400, "bad snapshot"
        self.cells = data[:4000]
        self.planes = [data[4000 + p * 38400:4000 + (p + 1) * 38400]
                       for p in range(4)]

    def row(self, r):
        return self.cells[r * 160:r * 160 + 160:2].decode("cp950", "replace")

    def text(self):
        return "\n".join(self.row(r).rstrip() for r in range(25))

    def pixel(self, x, y):
        off, mask = y * 80 + x // 8, 0x80 >> (x & 7)
        return sum(1 << p for p in range(4) if self.planes[p][off] & mask)

    def png(self, path):
        from PIL import Image
        img = Image.new("RGB", (640, 480))
        img.putdata([PALETTE[self.pixel(x, y)]
                     for y in range(480) for x in range(640)])
        img.save(path)
