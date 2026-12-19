#!/usr/bin/env bash
# mem_test.sh -- resident memory footprint: Big5 font in XMS vs CONV fallback.
#
# Runs the ET3-style TSR under headless DOSBox twice and inspects the
# resident-written MEMLOG.TXT:
#   * xms=true  : resident install, no demo -> font_mode=XMS,
#                 conv_font_paras=0, conventional free RAM barely changes
#                 (the 186 KB font lives in an XMS EMB).
#   * xms=false : auto-demo -> font_mode=CONV, conv_font_paras=11932, and a
#                 framebuffer glyph-match on SCR2.PPM proves Chinese still
#                 renders from conventional memory.
# Evidence is written to demo/docs/evidence/mem/.
set -e

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="${MEOW_MEM_DIR:-/tmp/meow-mem}"
EVID="$ROOT/demo/docs/evidence/mem"
EXE="$ROOT/build/meow.exe"

[ -x "$EXE" ] || { echo "build/meow.exe not found - run ./build.sh first" >&2; exit 1; }
[ -f "$ROOT/data/ZHUYIN.TBL" ] || { echo "data/ZHUYIN.TBL missing" >&2; exit 1; }

rm -rf "$WORK"
mkdir -p "$WORK" "$EVID"

common_files() {
    cp "$EXE" "$ROOT/data/MEOW.FNT" "$ROOT/data/ASCII.FNT" \
       "$ROOT/data/SYM.FNT" "$ROOT/data/ZHUYIN.TBL" "$ROOT/data/COMMAND.COM" "$1/"
}

# write_conf <dir> <xms true|false> <autoexec body>
write_conf() {
    local dir="$1" xmsval="$2" body="$3"
    cat > "$dir/dosbox.conf" <<EOF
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
xms=$xmsval
ems=true

[autoexec]
mount c $dir
c:
set COMSPEC=C:\COMMAND.COM
$body
exit
EOF
}

run_dos() {
    local dir="$1"
    if command -v xvfb-run >/dev/null; then
        xvfb-run -a -s "-screen 0 1024x768x24" dosbox -conf "$dir/dosbox.conf" -exit \
            > "$dir/dosbox.log" 2>&1
    else
        dosbox -conf "$dir/dosbox.conf" -exit > "$dir/dosbox.log" 2>&1
    fi
}

# ---- case 1: XMS on (resident install, no auto demo) --------------------
on="$WORK/xms-on"; mkdir -p "$on"; common_files "$on"
write_conf "$on" "true" "MEOW.EXE
MEOW.EXE /D"
echo "[mem] xms=true: install resident + dump ..."
run_dos "$on"
cp "$on/MEMLOG.TXT" "$EVID/MEMLOG.xms-on.TXT"
[ -f "$on/SCR1.TXT" ] && cp "$on/SCR1.TXT" "$EVID/SCR1.xms-on.TXT"

# ---- case 2: XMS off (CONV fallback + auto demo for render proof) -------
off="$WORK/xms-off"; mkdir -p "$off"; common_files "$off"
printf '\xA4\x70\xBF\xDF\xA4\xA4\xA4\xE5\xA8\x74\xB2\xCE' > "$off/BIG5.TXT"
write_conf "$off" "false" "MEOW.EXE /A
COMMAND.COM"
echo "[mem] xms=false: resident + auto demo ..."
run_dos "$off"
cp "$off/MEMLOG.TXT" "$EVID/MEMLOG.xms-off.TXT"
cp "$off"/SCR*.TXT "$off"/SCR*.PPM "$EVID/" 2>/dev/null || true
cp "$off/dosbox.log" "$EVID/dosbox.mem-off.log"

echo "[mem] xms=true MEMLOG:";  sed 's/^/    /' "$on/MEMLOG.TXT"
echo "[mem] xms=false MEMLOG:"; sed 's/^/    /' "$off/MEMLOG.TXT"

python3 - "$on/MEMLOG.TXT" "$off/MEMLOG.TXT" <<'PY'
import sys

def parse(path):
    d = {}
    for line in open(path):
        for tok in line.split():
            if "=" in tok:
                k, v = tok.split("=", 1)
                d[k] = v
    return d

eon, eoff = parse(sys.argv[1]), parse(sys.argv[2])
ok = True

def check(label, cond, extra=""):
    global ok
    ok = ok and cond
    print("  %-46s %s %s" % (label, "OK" if cond else "FAIL", extra))

check("XMS font_mode=XMS", eon.get("font_mode") == "XMS", eon.get("font_mode", "?"))
check("XMS xms_present=1", eon.get("xms_present") == "1")
check("XMS conv_font_paras=0", eon.get("conv_font_paras") == "0")
b1 = int(eon["freeCnvKB_before"]); a1 = int(eon["freeCnvKB_after_font"])
check("XMS font did not eat conventional RAM", 0 <= b1 - a1 <= 4,
      "before=%d after_font=%d" % (b1, a1))

check("CONV font_mode=CONV", eoff.get("font_mode") == "CONV", eoff.get("font_mode", "?"))
check("CONV conv_font_paras=11932", eoff.get("conv_font_paras") == "11932")
b2 = int(eoff["freeCnvKB_before"]); a2 = int(eoff["freeCnvKB_after_font"])
check("CONV font ate ~187 KB", 150 <= b2 - a2 <= 220,
      "before=%d after_font=%d" % (b2, a2))
print("  MEM TEST (MEMLOG): %s" % ("PASS" if ok else "FAIL"))
sys.exit(0 if ok else 1)
PY

echo "[mem] framebuffer glyph-match (CONV fallback) ..."
( cd "$off" && cp "$ROOT/data/MEOW.FNT" . && \
  python3 "$ROOT/demo/test/glyph_match.py" MEOW.FNT SCR2.PPM )

echo "[mem] evidence written to $EVID"
echo "MEM TEST: PASS"
