#!/usr/bin/env bash
# Deterministic full-text 洛神賦 typing test for 小貓中文系統 (Meow CN).
#
# Generates the 大千注音 keystroke script for the ENTIRE 902-char Big5 text
# (including candidate paging), runs `MEOW.EXE /F KEYS.BIN OUT.BIN` under
# headless DOSBox through the real ime_key(), and asserts the committed Big5
# byte stream equals the expected text exactly.
#
# It also types one character that lives on page 2 of a reading with >9
# homophones, proving the `=` paging key + number keys.
set -e

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="${MEOW_LUOSHEN_DIR:-/tmp/meow-luoshen}"
EVID="$ROOT/demo/docs/evidence"
EXE="$ROOT/build/meow.exe"
TEXT="$ROOT/demo/test/texts/luoshenfu_big5.txt"

[ -x "$EXE" ] || { echo "build/meow.exe not found - run ./build.sh first" >&2; exit 1; }
[ -f "$ROOT/data/ZHUYIN.TBL" ] || { echo "data/ZHUYIN.TBL missing" >&2; exit 1; }

rm -rf "$WORK"
mkdir -p "$WORK" "$EVID"
cp "$EXE" "$ROOT/data/ZHUYIN.TBL" "$WORK/"

echo "[luoshen] generating 大千 keystroke script..."
python3 "$ROOT/demo/test/luoshenfu_keys.py" "$TEXT" -o "$WORK/KEYS.BIN"

# One extra key script: a character sitting on candidate page 2 of the reading
# with the most homophones.  Proves '=' paging + digit selection.
MEOW_ROOT="$ROOT" python3 - "$ROOT/data/ZHUYIN.TBL" "$WORK" <<'PY'
import struct, sys, os
sys.path.insert(0, os.path.join(os.environ["MEOW_ROOT"], "tools"))
from gen_data import dachen_map
tbl_path, work = sys.argv[1], sys.argv[2]
d = open(tbl_path, "rb").read()
n = struct.unpack("<I", d[4:8])[0]
p, best = 8, None
for _ in range(n):
    ns = d[p]; syms = tuple(d[p+1:p+1+ns]); tone = d[p+4]; nc = d[p+5]; p += 6
    cs = [struct.unpack("<H", d[p+2*k:p+2*k+2])[0] for k in range(nc)]; p += 2*nc
    if best is None or nc > best[3]:
        best = (syms, tone, cs, nc)
syms, tone, cs, nc = best
rev = {}
m = dachen_map()
for key in range(128):
    if m[key]:
        rev.setdefault(m[key], chr(key))
target = 10                       # page 2, position 2 (0-based index 10)
code = cs[target]
ch = bytes((code >> 8, code & 0xFF)).decode("big5")
keys = "".join(rev[c] for c in syms) + (" " if tone == 1 else rev[100+tone])
keys += "=" * (target // 9) + chr(ord("1") + target % 9)
open(work + "/PAGEKEY.BIN", "wb").write(keys.encode("ascii"))
open(work + "/PAGEEXP.BIN", "wb").write(bytes((code >> 8, code & 0xFF)))
print("[luoshen] paging demo: reading %s tone %d has %d homophones; "
      "target %s (#%d) keys=%r" % (syms, tone, nc, ch, target, keys))
PY

# Expected: the Big5-normalized text encoded as Big5 bytes (902 chars = 1804 B).
python3 - "$TEXT" "$WORK/EXPECT.BIN" <<'PY'
import sys
text = open(sys.argv[1], encoding="utf-8").read().rstrip("\r\n")
open(sys.argv[2], "wb").write(text.encode("big5"))
print("[luoshen] expected chars=%d bytes=%d" % (len(text), len(text.encode("big5"))))
PY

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
MEOW.EXE /F PAGEKEY.BIN PAGEOUT.BIN > PFSTATS.TXT
MEOW.EXE /F KEYS.BIN OUT.BIN > FSTATS.TXT
exit
EOF

echo "[luoshen] typing through the IME under headless DOSBox ..."
if command -v xvfb-run >/dev/null; then
    xvfb-run -a -s "-screen 0 1024x768x24" dosbox -conf "$WORK/dosbox.conf" -exit \
        > "$WORK/dosbox.log" 2>&1
else
    dosbox -conf "$WORK/dosbox.conf" -exit > "$WORK/dosbox.log" 2>&1
fi

echo "[luoshen] verifying committed byte stream ..."
MEOW_ROOT="$ROOT" python3 - "$WORK" "$TEXT" <<'PY'
import os, sys
work, textp = sys.argv[1], sys.argv[2]
text = open(textp, encoding="utf-8").read().rstrip("\r\n")
exp = open(os.path.join(work, "EXPECT.BIN"), "rb").read()
got = open(os.path.join(work, "OUT.BIN"), "rb").read() if \
    os.path.exists(os.path.join(work, "OUT.BIN")) else b""
fstats = open(os.path.join(work, "FSTATS.TXT"), "rb").read().decode("latin-1", "replace")
print("  IME line :", fstats.strip().replace("\n", " | "))
print("  expected : %d chars / %d bytes" % (len(text), len(exp)))
print("  produced : %d chars / %d bytes" % (len(got) // 2, len(got)))
# paging demo
pexp = open(os.path.join(work, "PAGEEXP.BIN"), "rb").read()
pgot = open(os.path.join(work, "PAGEOUT.BIN"), "rb").read() if \
    os.path.exists(os.path.join(work, "PAGEOUT.BIN")) else b""
pinfo = open(os.path.join(work, "PFSTATS.TXT"), "rb").read().decode("latin-1", "replace")
print("  paging   : expected %s got %s -> %s"
      % (pexp.hex(), pgot.hex(),
         "OK" if pgot == pexp else "FAIL"))
ok = (got == exp) and (pgot == pexp)
if got != exp:
    n = min(len(got), len(exp))
    for i in range(0, n, 2):
        if got[i:i+2] != exp[i:i+2]:
            print("  first mismatch at char %d: expected %s, got %s"
                  % (i // 2, exp[i:i+2].hex(), got[i:i+2].hex()))
            break
    else:
        print("  length mismatch: expected %d bytes, got %d bytes"
              % (len(exp), len(got)))
print("  LUOSHENFU: %s (%d/%d chars exact)"
      % ("PASS" if ok else "FAIL", len(text) if got == exp else len(got) // 2, len(text)))
sys.exit(0 if ok else 1)
PY

cp "$WORK/OUT.BIN" "$WORK/EXPECT.BIN" "$WORK/FSTATS.TXT" "$WORK/PAGEOUT.BIN" \
   "$WORK/PAGEKEY.BIN" "$WORK/dosbox.log" "$EVID/" 2>/dev/null || true
echo "[luoshen] evidence written to $EVID"
