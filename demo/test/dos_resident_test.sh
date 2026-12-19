#!/usr/bin/env bash
# Resident (ET3-style TSR) verification for 小貓中文系統 (Meow CN).
#
# Boots a real FreeCOM (COMMAND.COM) under headless DOSBox after installing
# the resident Chinese console, then drives a scripted demo that proves:
#   A  the real COMMAND.COM  C:\>  prompt renders on the emulated console
#   B  ECHO / DIR  output renders on the emulated console
#   C  TYPE of a Big5 file displays as Chinese
#   D  Chinese input via 大千注音 commits real Big5 bytes at the prompt
#      (proved by resident-written MEOWLOG.TXT *and* framebuffer glyph-match)
#   E  Ctrl+Space (中/英) and Shift+Space (全/半形) toggle at the real prompt
#
# Evidence is written to demo/docs/evidence/.
set -e

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="${MEOW_TSR_DIR:-/tmp/meow-tsr-test}"
EVID="$ROOT/demo/docs/evidence"
EXE="$ROOT/build/meow.exe"

[ -x "$EXE" ] || { echo "build/meow.exe not found - run ./build.sh first" >&2; exit 1; }
[ -f "$ROOT/data/COMMAND.COM" ] || { echo "data/COMMAND.COM missing" >&2; exit 1; }

rm -rf "$WORK"
mkdir -p "$WORK" "$EVID"
cp "$EXE" "$ROOT/data/MEOW.FNT" "$ROOT/data/ASCII.FNT" "$ROOT/data/SYM.FNT" \
   "$ROOT/data/ZHUYIN.TBL" "$ROOT/data/COMMAND.COM" "$WORK/"
# Big5 file: 小貓中文系統
printf '\xA4\x70\xBF\xDF\xA4\xA4\xA4\xE5\xA8\x74\xB2\xCE' > "$WORK/BIG5.TXT"

cat > "$WORK/dosbox.conf" <<EOF
[sdl]
autolock=false
fullscreen=false
output=surface
usescancodes=true

[dosbox]
machine=svga_s3
memsize=16

[cpu]
core=dynamic
cputype=auto
cycles=max

[mixer]
nosound=true

[render]
frameskip=0
aspect=false
scaler=none

[dos]
xms=true
ems=true

[autoexec]
mount c $WORK
c:
set COMSPEC=C:\COMMAND.COM
MEOW.EXE /A
COMMAND.COM
exit
EOF

echo "[tsr] installing resident console + driving scripted demo ..."
if command -v xvfb-run >/dev/null; then
    xvfb-run -a -s "-screen 0 1024x768x24" dosbox -conf "$WORK/dosbox.conf" -exit \
        > "$WORK/dosbox.log" 2>&1
else
    dosbox -conf "$WORK/dosbox.conf" -exit > "$WORK/dosbox.log" 2>&1
fi

cp "$WORK"/SCR*.TXT "$WORK"/SCR*.PPM "$EVID/" 2>/dev/null || true
# Keep the resident log distinct: MEOWLOG.TXT / dosbox.log belong to the
# non-resident `-t` self-test (dos_selftest.sh).
cp "$WORK/MEOWLOG.TXT" "$EVID/MEOWLOG.TSR.TXT"
cp "$WORK/dosbox.log" "$EVID/dosbox.tsr.log"

echo "[tsr] asserting A-E from screen dumps + resident log ..."
python3 - "$WORK" <<'PY'
import sys
work = sys.argv[1]

def rows(path):
    d = open(path, "rb").read()
    return [d[i:i+80] for i in range(0, len(d), 82)]

def text(path):
    return b"\n".join(rows(path)).decode("big5", "replace")

s1, s2, s3 = (text("%s/SCR%d.TXT" % (work, n)) for n in (1, 2, 3))
log = open("%s/MEOWLOG.TXT" % work, "rb").read()
ok = True

def check(label, cond, extra=""):
    global ok
    ok = ok and cond
    print("  %-42s %s %s" % (label, "OK" if cond else "FAIL", extra))

# A: real prompt
check("A  real C:\\> prompt", "C:\\>" in s1)
# B: DOS command output
check("B  ECHO output", "HELLO" in s1)
check("B  DIR output", "Directory of C:\\" in s1 and "file(s)" in s1)
# C: Big5 file display
check("C  TYPE Big5 file", "小貓中文系統" in s1)
# D: committed Big5 bytes + rendered glyphs
check("D  MEOWLOG Big5 bytes", b"\xa4\x70\xbf\xdf\xa4\xa4\xa4\xe5" in log)
check("D  prompt shows 小貓中文", "echo 小貓中文" in s2)
check("D  echo output 小貓中文", "小貓中文" in s2.split("echo 小貓中文")[-1])
# E: status toggles
def status(s):
    for ln in s.splitlines():
        if "半形" in ln or "全形" in ln:
            return ln
    return ""
st1, st2, st3 = status(s1), status(s2), status(s3)
check("E  initial 英數 半形", "英數" in st1 and "半形" in st1, st1.strip())
check("E  Ctrl+Space -> 中文", "中文" in st2, st2.strip())
check("E  Shift+Space -> 全形", "全形" in st3, st3.strip())
print("  RESIDENT A-E: %s" % ("PASS" if ok else "FAIL"))
sys.exit(0 if ok else 1)
PY

echo "[tsr] framebuffer glyph-match ..."
( cd "$WORK" && cp "$ROOT/data/MEOW.FNT" . && \
  python3 "$ROOT/demo/test/glyph_match.py" MEOW.FNT SCR2.PPM )

echo "[tsr] evidence written to $EVID"
ls -l "$EVID"/SCR*.TXT "$EVID"/MEOWLOG.TSR.TXT "$EVID"/dosbox.tsr.log
