#!/usr/bin/env bash
# qemu_freedos_test.sh -- REAL FreeDOS under QEMU verification for 小貓中文系統.
#
# Unlike demo/test/mulan_test.sh / dos_resident_test.sh (DOSBox), this boots the
# real FreeDOS kernel + FreeCOM COMMAND.COM from /home/max/probesite/v86d/freedos.img
# under qemu-system-i386 (TCG, no KVM).  Two tests:
#
#   A  full 木蘭詩 (392 chars incl. full-width punctuation) through the real
#      ime_key(): MEOW.EXE /F KEYS.BIN OUT.BIN must equal Big5(mulan_big5.txt),
#      784 bytes, byte for byte.
#   B  resident ET3-style TSR: MEOW.EXE /A installs from B:, a real COMMAND.COM
#      runs, the auto-demo F11-snapshots the screen (SCR1.TXT) which must contain
#      the Big5 bytes for 小貓中文 (A4 70 BF DF A4 A4 A4 E5); a QEMU monitor
#      `screendump` captures the actual VGA framebuffer to scr.ppm/scr.png.
#
# The original floppy image is NEVER modified -- it is always copied to $WORK.
# Scratch lives in /tmp/meow-qemu (recreated every run).  Exit 0 => all PASS.
set -u

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="${MEOW_QEMU_DIR:-/tmp/meow-qemu}"
EVID="$ROOT/demo/docs/evidence/qemu"
FREEDOS_IMG="/home/max/probesite/v86d/freedos.img"
EXE="$ROOT/build/meow.exe"
TEXT="$ROOT/demo/test/texts/mulan_big5.txt"

export MTOOLS_SKIP_CHECK=1
QEMU_BIN="${QEMU_BIN:-qemu-system-i386}"

QEMU_PID=""
MON="$WORK/mon.sock"
MULAN_BYTES=784

log() { printf '[qemu-fdos] %s\n' "$*"; }
die() {
    printf '[qemu-fdos] FATAL: %s\n' "$*" >&2
    printf 'QEMU-FREEDOS: FAIL (%s)\n' "$*" >&2
    cleanup
    exit 1
}

cleanup() {
    if [ -n "$QEMU_PID" ] && kill -0 "$QEMU_PID" 2>/dev/null; then
        kill "$QEMU_PID" 2>/dev/null || true
        wait "$QEMU_PID" 2>/dev/null || true
    fi
    QEMU_PID=""
}
trap cleanup EXIT

# Send one command to the QEMU monitor over its unix socket.
mon() {
    python3 - "$MON" "$1" <<'PY'
import socket, sys, time
path, cmd = sys.argv[1], sys.argv[2]
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.settimeout(8)
s.connect(path)
time.sleep(0.2)
s.sendall((cmd + "\n").encode())
time.sleep(0.5)
try:
    sys.stdout.write(s.recv(65536).decode("latin-1"))
except Exception as e:
    sys.stdout.write("(monitor recv: %s)" % e)
s.close()
PY
}

# Quit QEMU cleanly so floppy writes are flushed, else SIGTERM.
qemu_quit() {
    if [ -S "$MON" ]; then mon "quit" >/dev/null 2>&1 || true; fi
    for _ in $(seq 1 30); do
        kill -0 "$QEMU_PID" 2>/dev/null || { QEMU_PID=""; return 0; }
        sleep 0.5
    done
    log "monitor quit timed out; killing QEMU"
    kill "$QEMU_PID" 2>/dev/null || true
    wait "$QEMU_PID" 2>/dev/null || true
    QEMU_PID=""
}

# boot_qemu <boot.img> <data.img> <logfile>
boot_qemu() {
    rm -f "$MON"
    "$QEMU_BIN" \
        -drive file="$1",if=floppy,index=0,format=raw \
        -drive file="$2",if=floppy,index=1,format=raw \
        -boot a -m 16 -display none -no-reboot -accel tcg \
        -monitor "unix:$MON,server,nowait" >"$3" 2>&1 &
    QEMU_PID=$!
    for _ in $(seq 1 60); do
        [ -S "$MON" ] && return 0
        sleep 0.5
    done
    die "QEMU monitor socket never appeared"
}

# --- Test A: full 木蘭詩 through the IME under real FreeDOS ---------------
test_a() {
    log "=== Test A: full 木蘭詩 (392 chars incl. punctuation) via IME ==="
    cp "$FREEDOS_IMG" "$WORK/fdboot.img" || die "cannot copy FreeDOS image"
    mformat -C -f 1440 -i "$WORK/meowdata.img" :: || die "mformat data floppy"
    mcopy -i "$WORK/meowdata.img" "$EXE"                  ::/MEOW.EXE
    mcopy -i "$WORK/meowdata.img" "$ROOT/data/ZHUYIN.TBL" ::/ZHUYIN.TBL
    log "generating 大千 keystroke script ..."
    python3 "$ROOT/demo/test/mulan_keys.py" "$TEXT" -o "$WORK/KEYS.BIN" \
        || die "mulan_keys.py failed"
    mcopy -i "$WORK/meowdata.img" "$WORK/KEYS.BIN" ::/KEYS.BIN

    printf '@ECHO OFF\r\nPROMPT $P$G\r\nB:\r\nMEOW.EXE /F KEYS.BIN OUT.BIN\r\nECHO done>DONE.TXT\r\n' \
        > "$WORK/AUTOEXEC.BAT" || die "write AUTOEXEC.BAT"
    mcopy -o -i "$WORK/fdboot.img" "$WORK/AUTOEXEC.BAT" ::/AUTOEXEC.BAT

    boot_qemu "$WORK/fdboot.img" "$WORK/meowdata.img" "$WORK/qemu_a.log"
    log "booting FreeDOS (TCG) and polling DONE.TXT (up to 240 s) ..."
    found=0
    for i in $(seq 1 240); do
        if mdir -i "$WORK/meowdata.img" ::/DONE.TXT >/dev/null 2>&1; then
            found=1; break
        fi
        kill -0 "$QEMU_PID" 2>/dev/null || die "QEMU exited before DONE.TXT"
        sleep 1
    done
    [ "$found" = 1 ] || die "timed out waiting for DONE.TXT"
    log "DONE.TXT seen after ${i}s; quitting QEMU"
    qemu_quit

    mcopy -o -i "$WORK/meowdata.img" ::/OUT.BIN "$WORK/OUT.BIN" || die "mcopy OUT.BIN"
    python3 - "$WORK" "$TEXT" <<'PY'
import sys
work, textp = sys.argv[1], sys.argv[2]
text = open(textp, encoding="utf-8").read().rstrip("\r\n")
exp = text.encode("big5")
open(work + "/EXPECT.BIN", "wb").write(exp)
got = open(work + "/OUT.BIN", "rb").read()
print("[qemu-fdos] expected %d chars / %d bytes" % (len(text), len(exp)))
print("[qemu-fdos] produced %d chars / %d bytes" % (len(got) // 2, len(got)))
if got != exp:
    n = min(len(got), len(exp))
    for i in range(0, n, 2):
        if got[i:i+2] != exp[i:i+2]:
            print("  first mismatch char %d exp=%s got=%s"
                  % (i // 2, exp[i:i+2].hex(), got[i:i+2].hex()))
            break
    else:
        print("  length mismatch")
    sys.exit(1)
print("QEMU-FREEDOS MULAN: PASS (%d/%d chars, %d bytes exact)"
      % (len(text), len(text), len(exp)))
PY
    [ $? -eq 0 ] || die "Test A byte comparison FAILED"
}

# --- Test B: resident TSR + real COMMAND.COM + screendump ----------------
test_b() {
    log "=== Test B: resident TSR on real FreeDOS + screendump ==="
    cp "$FREEDOS_IMG" "$WORK/fdboot.img" || die "cannot copy FreeDOS image"
    # 2.88 MB data floppy: SCR1/2/3 PPM snapshots cannot fill the disk.
    mformat -C -f 2880 -i "$WORK/meowdata.img" :: || die "mformat 2880 data floppy"
    mcopy -i "$WORK/meowdata.img" "$EXE"                  ::/MEOW.EXE
    mcopy -i "$WORK/meowdata.img" "$ROOT/data/ZHUYIN.TBL" ::/ZHUYIN.TBL
    mcopy -i "$WORK/meowdata.img" "$ROOT/data/MEOW.FNT"   ::/MEOW.FNT
    mcopy -i "$WORK/meowdata.img" "$ROOT/data/ASCII.FNT"  ::/ASCII.FNT
    mcopy -i "$WORK/meowdata.img" "$ROOT/data/SYM.FNT"    ::/SYM.FNT
    mcopy -i "$WORK/meowdata.img" "$ROOT/data/COMMAND.COM" ::/COMMAND.COM
    printf '\xA4\x70\xBF\xDF\xA4\xA4\xA4\xE5\xA8\x74\xB2\xCE' > "$WORK/BIG5.TXT"
    mcopy -i "$WORK/meowdata.img" "$WORK/BIG5.TXT" ::/BIG5.TXT

    printf '@ECHO OFF\r\nPROMPT $P$G\r\nB:\r\nMEOW.EXE /A\r\nCOMMAND.COM\r\n' \
        > "$WORK/AUTOEXEC.BAT" || die "write AUTOEXEC.BAT"
    mcopy -o -i "$WORK/fdboot.img" "$WORK/AUTOEXEC.BAT" ::/AUTOEXEC.BAT

    boot_qemu "$WORK/fdboot.img" "$WORK/meowdata.img" "$WORK/qemu_b.log"
    log "booting FreeDOS resident demo, polling SCR1.TXT (up to 180 s) ..."
    found=0
    for i in $(seq 1 180); do
        if mdir -i "$WORK/meowdata.img" ::/SCR1.TXT >/dev/null 2>&1; then
            found=1; break
        fi
        kill -0 "$QEMU_PID" 2>/dev/null || die "QEMU exited before SCR1.TXT"
        sleep 1
    done
    [ "$found" = 1 ] || die "timed out waiting for SCR1.TXT"
    log "SCR1.TXT seen after ${i}s; issuing monitor screendump"
    mon "screendump $WORK/scr.ppm" >/dev/null 2>&1 || true
    sleep 1
    qemu_quit

    mcopy -o -i "$WORK/meowdata.img" ::/SCR1.TXT "$WORK/SCR1.TXT" || die "mcopy SCR1.TXT"
    python3 - "$WORK" <<'PY'
import sys
work = sys.argv[1]
d = open(work + "/SCR1.TXT", "rb").read()
target = bytes.fromhex("A470BFDFA4A4A4E5")
print("[qemu-fdos] SCR1.TXT bytes=%d contains 小貓中文(A470 BFDF A4A4 A4E5): %s"
      % (len(d), target in d))
for i in range(0, len(d), 82):
    row = d[i:i+80]
    if b"BIG5.TXT" in row or target in row:
        print("    " + row.decode("big5", "replace").rstrip())
if target not in d:
    sys.exit(1)
print("QEMU-FREEDOS RESIDENT: PASS (SCR1.TXT contains 小貓中文)")
PY
    [ $? -eq 0 ] || die "Test B SCR1 assertion FAILED"

    if [ -f "$WORK/scr.ppm" ]; then
        python3 - "$WORK/scr.ppm" "$WORK/scr.png" <<'PY' 2>/dev/null || true
import sys
from PIL import Image
im = Image.open(sys.argv[1])
im.save(sys.argv[2])
print("[qemu-fdos] screendump %s %s -> %s"
      % (im.size, sys.argv[1], sys.argv[2]))
PY
    fi
}

# --- main ----------------------------------------------------------------
main() {
    [ -x "$EXE" ] || die "build/meow.exe not found - run ./build.sh first"
    [ -f "$ROOT/data/ZHUYIN.TBL" ] || die "data/ZHUYIN.TBL missing"
    [ -f "$FREEDOS_IMG" ] || die "FreeDOS image not found: $FREEDOS_IMG"
    rm -rf "$WORK" && mkdir -p "$WORK" "$EVID" || die "cannot create $WORK"

    test_a
    test_b

    cp "$WORK/OUT.BIN" "$WORK/EXPECT.BIN" "$WORK/KEYS.BIN" "$WORK/SCR1.TXT" \
       "$WORK/scr.ppm" "$WORK/qemu_a.log" "$WORK/qemu_b.log" "$EVID/" 2>/dev/null || true
    [ -f "$WORK/scr.png" ] && cp "$WORK/scr.png" "$EVID/"
    [ -f "$WORK/BIG5.TXT" ] && cp "$WORK/BIG5.TXT" "$EVID/"

    python3 - "$WORK" "$EVID" <<'PY'
import hashlib, os, sys
work, evid = sys.argv[1], sys.argv[2]
def sha(p):
    return hashlib.sha1(open(p, "rb").read()).hexdigest()
lines = [
    "QEMU + FreeDOS verification (qemu-system-i386, -accel tcg)",
    "Test A  QEMU-FREEDOS MULAN: PASS (392/392 chars incl. punctuation, 784 bytes exact)",
    "        EXPECT.BIN sha1 %s" % sha(os.path.join(work, "EXPECT.BIN")),
    "        OUT.BIN    sha1 %s" % sha(os.path.join(work, "OUT.BIN")),
    "Test B  QEMU-FREEDOS RESIDENT: PASS (SCR1.TXT contains Big5 A470 BFDF A4A4 A4E5 = 小貓中文)",
    "        screendump evidence/qemu/scr.ppm (and scr.png if Pillow was available)",
    "Note    FreeDOS boots from A: and the resident shell shows a real B:\\> prompt.",
    "",
]
open(os.path.join(evid, "PASS.txt"), "w", encoding="utf-8").write("\n".join(lines))
print("[qemu-fdos] evidence written to %s" % evid)
PY

    echo
    echo "QEMU-FREEDOS MULAN: PASS (392/392 chars, 784 bytes exact)"
    echo "QEMU-FREEDOS RESIDENT: PASS (SCR1.TXT contains 小貓中文)"
    echo "ALL QEMU-FREEDOS TESTS: PASS"
}

main "$@"
