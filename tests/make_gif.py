#!/usr/bin/env python3
"""由 demo_test.js 的截圖產生 README 用的動畫 GIF (每格 3 秒)。"""
import json
import os

from PIL import Image, ImageDraw, ImageFont

DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                   "demo", "docs", "screenshots")
FONT = os.environ.get("CJK_FONT",
                      "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc")

font = ImageFont.truetype(FONT, 20, index=3)        # 3 = 繁體中文
with open(os.path.join(DIR, "results.json"), encoding="utf-8") as f:
    steps = json.load(f)["results"]
frames = []
for i, step in enumerate(steps):
    shot = Image.open(os.path.join(DIR, step["name"] + ".raw.png")).convert("RGB")
    frame = Image.new("RGB", (shot.width, shot.height + 36), (27, 36, 48))
    frame.paste(shot, (0, 36))
    ImageDraw.Draw(frame).text((10, 4), "%d/%d  %s" % (i + 1, len(steps),
                               step["caption"]), font=font, fill=(255, 212, 121))
    frames.append(frame)
frames[0].save(os.path.join(DIR, "meow-demo.gif"), save_all=True,
               append_images=frames[1:], duration=3000, loop=0, optimize=True)
print("meow-demo.gif: %d frames" % len(frames))
