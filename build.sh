#!/usr/bin/env bash
# 小貓中文系統 (Meow CN) 建置。需要 nasm、python3；打包 demo 另需 zip。
#   ./build.sh          組譯 + 產生資料 + 打包 js-dos demo
#   python3 tests/run.py   回歸測試 (需要 dosbox、Xvfb、Pillow)
set -euo pipefail
cd "$(dirname "$0")"

python3 tools/mkmsg.py
python3 tools/mkdata.py
mkdir -p build
nasm -f bin -Isrc/ -o build/MEOW.COM src/meow.asm
ls -l build/MEOW.COM data/MEOW.DAT

stage=demo/bundle
rm -rf "$stage/mnt"
mkdir -p "$stage/mnt"
cp build/MEOW.COM data/MEOW.DAT "$stage/mnt/"
printf '\xA4\x70\xBF\xDF\xA4\xA4\xA4\xE5\xA8\x74\xB2\xCE\r\n' > "$stage/mnt/BIG5.TXT"
rm -f demo/meow.jsdos
( cd "$stage" && zip -q -r ../meow.jsdos mnt .jsdos )
ls -l demo/meow.jsdos
