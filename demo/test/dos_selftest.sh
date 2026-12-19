#!/usr/bin/env bash
# Deterministic DOS self-test proof for 小貓中文系統 (Meow CN).
#
# Runs `MEOW.EXE -t` under headless DOSBox (xvfb), captures DEMO.TXT /
# MEOWLOG.TXT / dosbox.log into demo/docs/evidence/, and asserts that the
# Big5 bytes for 小貓中文 (A470 BFDF A4A4 A4E5) and ASCII "Meow"/"OK" appear.
set -e

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="${MEOW_PROOF_DIR:-/tmp/opencode/meowproof}"
EVID="$ROOT/demo/docs/evidence"
EXE="$ROOT/build/meow.exe"

[ -x "$EXE" ] || { echo "build/meow.exe not found - run ./build.sh first" >&2; exit 1; }

# Persist the full self-test transcript as evidence (README cites assert.txt).
mkdir -p "$EVID"
exec > >(tee "$EVID/assert.txt") 2>&1

rm -rf "$WORK"
mkdir -p "$WORK" "$EVID"
cp "$EXE" "$ROOT/data/MEOW.FNT" "$ROOT/data/ASCII.FNT" "$ROOT/data/SYM.FNT" "$ROOT/data/ZHUYIN.TBL" "$WORK/"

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
MEOW.EXE -t
exit
EOF

echo "[dosproof] running headless DOSBox ..."
if command -v xvfb-run >/dev/null; then
    xvfb-run -a -s "-screen 0 1024x768x24" dosbox -conf "$WORK/dosbox.conf" -exit \
        > "$WORK/dosbox.log" 2>&1
else
    dosbox -conf "$WORK/dosbox.conf" -exit > "$WORK/dosbox.log" 2>&1
fi

cp "$WORK/DEMO.TXT" "$WORK/MEOWLOG.TXT" "$WORK/dosbox.log" "$EVID/"

echo "[dosproof] asserting Big5 + ASCII bytes in DEMO.TXT ..."
python3 - "$WORK/DEMO.TXT" <<'PY'
import sys
data = open(sys.argv[1], "rb").read()
expect = {
    "小": b"\xa4\x70", "貓": b"\xbf\xdf",
    "中": b"\xa4\xa4", "文": b"\xa4\xe5",
}
ok = True
for name, b in expect.items():
    hit = data.find(b) >= 0
    ok = ok and hit
    print("  Big5 %s (%s): %s" % (name, b.hex(), "OK" if hit else "MISSING"))
for token in (b"Meow", b" OK"):
    hit = token in data
    ok = ok and hit
    print("  ASCII %-6s: %s" % (token.decode(), "OK" if hit else "MISSING"))
# candidate paging indicator [2/15] for the 132-homophone reading ㄧˋ
rows = data.split(b"\r\n")
cand = next((r for r in rows if b"[2/" in r), b"")
paging = b"[2/" in data
ok = ok and paging
print("  paging indicator [2/..]: %s" % ("OK" if paging else "MISSING"))
if cand:
    print("  candidate row 25:", cand.decode("big5", "replace").rstrip())
line = data.split(b"\r\n")[1]
print("  screen row 1:", line.decode("big5", "replace").rstrip())
sys.exit(0 if ok else 1)
PY

echo "[dosproof] evidence written to $EVID"
ls -l "$EVID"
