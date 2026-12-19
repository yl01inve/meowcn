#!/usr/bin/env python3
"""Build demo/docs/screenshots/meow-demo.gif from the 7 verification-step
page screenshots (00..06).

Each frame is downscaled to GIF_WIDTH and gets a caption band naming the step.
Every frame is shown for exactly 3000 ms and the animation loops forever
(loop=0).

Usage:  python3 demo/test/make_demo_gif.py
"""
import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
SHOT_DIR = os.path.normpath(os.path.join(HERE, "..", "docs", "screenshots"))
OUT = os.path.join(SHOT_DIR, "meow-demo.gif")

GIF_WIDTH = 820
CAPTION_H = 52
DELAY_MS = 3000
BG = (17, 17, 17)
FG = (255, 214, 84)

FONT_PATH = "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc"

# (file stem, caption shown on the band)
STEPS = [
    ("00-boot", "00 開機：常駐安裝後回到真正的 C:\\> 提示字元"),
    ("01-type-echo", "01 輸入：echo 小貓中文 → 輸出 小貓中文"),
    ("02-type-big5", "02 type BIG5.TXT → 輸出 小貓中文系統"),
    ("03-luoshen", "03 洛神賦節錄 → 黃初三年余朝京師還濟洛川"),
    ("04-toggle-zh", "04 中/英切換：狀態列 英數 ↔ 中文"),
    ("05-full-half", "05 全/半形：狀態列 半形 ↔ 全形"),
    ("06-enter", "06 Enter：換行、游標下移"),
    ("07-backspace", "07 Backspace：刪除游標前字元"),
    ("08-esc", "08 Esc：清空輸入區（回到常駐常態）"),
]


def font(size):
    try:
        return ImageFont.truetype(FONT_PATH, size)
    except Exception:
        return ImageFont.load_default()


def main():
    f = font(28)
    frames = []
    for stem, caption in STEPS:
        src = os.path.join(SHOT_DIR, stem + ".page.png")
        im = Image.open(src).convert("RGB")
        # downscale preserving aspect ratio
        w, h = im.size
        nh = round(h * GIF_WIDTH / w)
        im = im.resize((GIF_WIDTH, nh), Image.LANCZOS)

        # compose on a slightly taller canvas with a caption band on top
        canvas = Image.new("RGB", (GIF_WIDTH, CAPTION_H + nh), BG)
        canvas.paste(im, (0, CAPTION_H))
        d = ImageDraw.Draw(canvas)
        d.rectangle([0, 0, GIF_WIDTH, CAPTION_H - 1], fill=BG)
        d.text((14, (CAPTION_H - 28) // 2), caption, font=f, fill=FG)

        frames.append(canvas.convert("P", palette=Image.ADAPTIVE, colors=256))

    frames[0].save(
        OUT,
        save_all=True,
        append_images=frames[1:],
        duration=DELAY_MS,
        loop=0,
        optimize=True,
        disposal=2,
    )
    print("wrote", OUT, os.path.getsize(OUT), "bytes", len(frames), "frames")


if __name__ == "__main__":
    main()
