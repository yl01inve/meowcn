#!/usr/bin/env bash
# Deterministic full-text 木蘭詩 typing test for 小貓中文系統 (Meow CN).
#
# Types the ENTIRE poem INCLUDING Big5 full-width punctuation through the real
# IME path and asserts the committed byte stream is exact:
#   * `mulan_keys.py` emits 大千注音 keys for every CJK char (with `=` paging)
#     and the punctuation prefix `` ` `` + punctuation-layer key for ，。、；：？！…
#   * `MEOW.EXE /F KEYS.BIN OUT.BIN` feeds those bytes to the real ime_key().
#   * `OUT.BIN` must equal the Big5 encoding of mulan_big5.txt (punctuation incl.).
#
# It also re-runs the historical punctuation-stripped 330-CJK-char path and
# asserts that still round-trips, so the old behaviour is preserved.
set -e

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="${MEOW_MULAN_DIR:-/tmp/meow-mulan}"
EVID="$ROOT/demo/docs/evidence/mulan"
EXE="$ROOT/build/meow.exe"
TEXT="$ROOT/demo/test/texts/mulan_big5.txt"

[ -x "$EXE" ] || { echo "build/meow.exe not found - run ./build.sh first" >&2; exit 1; }
[ -f "$ROOT/data/ZHUYIN.TBL" ] || { echo "data/ZHUYIN.TBL missing" >&2; exit 1; }

rm -rf "$WORK"
mkdir -p "$WORK" "$EVID"
cp "$EXE" "$ROOT/data/ZHUYIN.TBL" "$WORK/"

echo "[mulan] generating 大千 keystroke script (full text + punctuation)..."
python3 "$ROOT/demo/test/mulan_keys.py" "$TEXT" -o "$WORK/KEYS.BIN"

# Punctuation-stripped 330-CJK-char path (regression: the old IMAGE).
python3 - "$TEXT" "$WORK" <<'PY'
import sys
punct = set("，。、；：？！「」（）《》〈〉…—")
text = open(sys.argv[1], encoding="utf-8").read().rstrip("\r\n")
open(sys.argv[2] + "/MULAN330.TXT", "w", encoding="utf-8").write(
    "".join(c for c in text if c not in punct))
print("[mulan] stripped text: %d chars" % sum(1 for c in text if c not in punct))
PY
MEOW_ROOT="$ROOT" python3 - "$ROOT/demo/test/mulan_keys.py" "$WORK" <<'PY'
import subprocess, sys
subprocess.check_call([sys.executable, sys.argv[1], sys.argv[2] + "/MULAN330.TXT",
                       "-o", sys.argv[2] + "/KEYS330.BIN"])
PY

# Expected Big5 byte streams.
python3 - "$TEXT" "$WORK" <<'PY'
import sys
def enc(src, dst):
    t = open(src, encoding="utf-8").read().rstrip("\r\n")
    open(dst, "wb").write(t.encode("big5"))
    return len(t), len(t.encode("big5"))
c, b = enc(sys.argv[1], sys.argv[2] + "/EXPECT.BIN")
c2, b2 = enc(sys.argv[2] + "/MULAN330.TXT", sys.argv[2] + "/EXPECT330.BIN")
print("[mulan] expected full=%d chars/%d bytes  stripped=%d chars/%d bytes"
      % (c, b, c2, b2))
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
MEOW.EXE /F KEYS.BIN OUT.BIN > FSTATS.TXT
MEOW.EXE /F KEYS330.BIN OUT330.BIN > F330.TXT
exit
EOF

echo "[mulan] typing through the IME under headless DOSBox ..."
if command -v xvfb-run >/dev/null; then
    xvfb-run -a -s "-screen 0 1024x768x24" dosbox -conf "$WORK/dosbox.conf" -exit \
        > "$WORK/dosbox.log" 2>&1
else
    dosbox -conf "$WORK/dosbox.conf" -exit > "$WORK/dosbox.log" 2>&1
fi

echo "[mulan] verifying committed byte stream ..."
python3 - "$WORK" "$TEXT" <<'PY'
import os, sys
work, textp = sys.argv[1], sys.argv[2]
text = open(textp, encoding="utf-8").read().rstrip("\r\n")
punct = set("，。、；：？！「」（）《》〈〉…—")
cjk = "".join(c for c in text if c not in punct)

def load(name):
    p = os.path.join(work, name)
    return open(p, "rb").read() if os.path.exists(p) else b""

exp, got = load("EXPECT.BIN"), load("OUT.BIN")
exp3, got3 = load("EXPECT330.BIN"), load("OUT330.BIN")
print("  IME full :", load("FSTATS.TXT").decode("latin-1").strip().replace("\n", " | "))
print("  IME 330  :", load("F330.TXT").decode("latin-1").strip().replace("\n", " | "))
print("  full     : expected %d chars / %d bytes" % (len(text), len(exp)))
print("  produced : %d chars / %d bytes" % (len(got) // 2, len(got)))
print("  stripped : expected %d chars / %d bytes, produced %d chars / %d bytes"
      % (len(cjk), len(exp3), len(got3) // 2, len(got3)))

def firstdiff(a, b, label):
    if a == b:
        return
    n = min(len(a), len(b))
    for i in range(0, n, 2):
        if a[i:i+2] != b[i:i+2]:
            print("  %s first mismatch at char %d: expected %s, got %s"
                  % (label, i // 2, a[i:i+2].hex(), b[i:i+2].hex()))
            return
    print("  %s length mismatch: expected %d bytes, got %d bytes"
          % (label, len(a), len(b)))

firstdiff(got, exp, "full")
firstdiff(got3, exp3, "stripped")
ok = (got == exp) and (got3 == exp3) and len(exp) == len(text) * 2
print("  MULAN: %s (full %d/%d chars exact incl. punctuation; CJK-only %d/%d)"
      % ("PASS" if ok else "FAIL",
         len(text) if got == exp else len(got) // 2, len(text),
         len(cjk) if got3 == exp3 else len(got3) // 2, len(cjk)))
sys.exit(0 if ok else 1)
PY

cp "$WORK/OUT.BIN" "$WORK/EXPECT.BIN" "$WORK/OUT330.BIN" "$WORK/EXPECT330.BIN" \
   "$WORK/FSTATS.TXT" "$WORK/F330.TXT" "$WORK/KEYS.BIN" "$WORK/dosbox.log" \
   "$EVID/" 2>/dev/null || true
echo "[mulan] evidence written to $EVID"
