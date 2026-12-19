#!/usr/bin/env bash
# ============================================================================
#  小貓中文系統 (Meow CN) - 單一 shell 安裝 + 編譯
#  GPL-3.0-or-later
#
#  用法:  ./build.sh
#  會在 Linux (x86_64) 上:
#    1. 下載並安裝 OpenWatcom v2 (16-bit DOS 交叉編譯器) 到 tools/watcom
#    2. 產生字型與注音對照表 (需要 pypinyin; 若無則使用已附的 data/)
#    3. 編譯出 build/meow.exe (16-bit DOS 執行檔)
#    4. 打包 demo/meow.jsdos (可在瀏覽器用 js-dos 執行的 bundle)
# ============================================================================
set -e

ROOT="$(cd "$(dirname "$0")" && pwd)"
cd "$ROOT"

OW_VER="2026-12-05-Build"
OW_TGZ="ow-snapshot.tar.xz"
OW_URL="https://github.com/open-watcom/open-watcom-v2/releases/download/${OW_VER}/${OW_TGZ}"
WATCOM="$ROOT/tools/watcom"
DATA="$ROOT/data"
SRC="$ROOT/src"
BUILD="$ROOT/build"

say() { printf '\033[1;36m[meow]\033[0m %s\n' "$*"; }

# ---- 1. OpenWatcom ---------------------------------------------------------
if [ ! -x "$WATCOM/binl64/wcc" ]; then
    say "安裝 OpenWatcom v2 ($OW_VER) ..."
    mkdir -p "$ROOT/tools"
    if [ ! -s "$ROOT/tools/$OW_TGZ" ]; then
        if command -v curl >/dev/null; then
            curl -L -o "$ROOT/tools/$OW_TGZ" "$OW_URL"
        elif command -v wget >/dev/null; then
            wget -O "$ROOT/tools/$OW_TGZ" "$OW_URL"
        else
            echo "need curl or wget" >&2; exit 1
        fi
    fi
    say "解壓 OpenWatcom ..."
    mkdir -p "$WATCOM"
    tar -xJf "$ROOT/tools/$OW_TGZ" -C "$WATCOM"
    say "OpenWatcom 就緒: $WATCOM"
else
    say "OpenWatcom 已安裝"
fi
export WATCOM
export PATH="$WATCOM/binl64:$PATH"
export INCLUDE="$WATCOM/h"

# ---- 2. 資料 (字型 + 注音對照表) ------------------------------------------
if [ -f "$DATA/MEOW.FNT" ] && [ -f "$DATA/ZHUYIN.TBL" ]; then
    say "使用既有 data/ (如需重新產生: rm data/*.FNT data/*.TBL && ./build.sh)"
fi
if python3 -c "import pypinyin" 2>/dev/null; then
    say "重新產生字型與注音對照表 (pypinyin 可用) ..."
    python3 tools/gen_data.py
else
    say "略過資料產生 (未安裝 pypinyin)；使用已附的 data/"
fi
for f in MEOW.FNT ASCII.FNT SYM.FNT ZHUYIN.TBL COMMAND.COM; do
    [ -s "$DATA/$f" ] || { echo "缺少 data/$f" >&2; exit 1; }
done

# ---- 3. 編譯 (16-bit DOS) --------------------------------------------------
say "編譯 16-bit DOS 執行檔 ..."
mkdir -p "$BUILD"
for f in video font screen ime tsr meow; do
    wcc -ml -os -zq -zu -fo="$BUILD/$f.obj" "$SRC/$f.c"
done
wlink system dos name "$BUILD/meow.exe" file \
    "$BUILD/video.obj,$BUILD/font.obj,$BUILD/screen.obj,$BUILD/ime.obj,$BUILD/tsr.obj,$BUILD/meow.obj"
ls -l "$BUILD/meow.exe"

# ---- 4. js-dos bundle ------------------------------------------------------
say "打包 js-dos bundle demo/meow.jsdos ..."
STAGE="$ROOT/demo/bundle"
mkdir -p "$STAGE/.jsdos" "$STAGE/mnt"
cp "$BUILD/meow.exe" "$STAGE/mnt/MEOW.EXE"
cp "$DATA/MEOW.FNT" "$DATA/ASCII.FNT" "$DATA/SYM.FNT" "$DATA/ZHUYIN.TBL" "$STAGE/mnt/"
cp "$DATA/COMMAND.COM" "$STAGE/mnt/COMMAND.COM"
# Big5 file so the demo's 「type BIG5.TXT」 button shows 小貓中文系統
printf '\xA4\x70\xBF\xDF\xA4\xA4\xA4\xE5\xA8\x74\xB2\xCE\r\n' > "$STAGE/mnt/BIG5.TXT"
rm -f "$ROOT/demo/meow.jsdos"
( cd "$STAGE" && zip -q -r "$ROOT/demo/meow.jsdos" . -x '.*' && zip -q -r "$ROOT/demo/meow.jsdos" .jsdos )
ls -l "$ROOT/demo/meow.jsdos"

say "完成。"
say "  DOS 執行檔 : build/meow.exe"
say "  js-dos demo: demo/index.html (搭配 demo/meow.jsdos)"
say "  本機測試    : cd demo && python3 -m http.server 8000  -> http://localhost:8000"
