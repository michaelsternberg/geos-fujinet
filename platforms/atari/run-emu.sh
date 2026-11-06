#!/bin/sh
# GEOS_FUJINET.ATR in atari800 (a PAL 130XE), served by FujiNet-PC over NetSIO in D1: (read/write), with a window to
# use it in. atari800's own disk drive can't: it reads only the first 32768 sectors of an image, and this one has
# 65392 (MyPicoDOS starts, but GEOS never comes).
#
#   platforms/atari/run-emu.sh                    build/GEOS_FUJINET.ATR
#   platforms/atari/run-emu.sh DISK.ATR           another disk
#   FUJINET_DIR=dir     an Atari FujiNet-PC; INSTANCE=n its ports: NetSIO 9997+n, web 8000+n (default 6)
#   HSIO=n              FujiNet's high-speed SIO index (default 8, ~25 s to DeskTop; -1: 19200, ~50 s). In
#                       atari800, index 3 stalls MyPicoDOS at GEOS.XEX's second sector on this disk (index 0 too,
#                       says syn-ack-wire): not known yet whether real hardware does
#   KEEP=1              write back to DISK.ATR itself (default: a copy, named when atari800 quits)
#   TIMEZONE=tz         FujiNet's time zone, which GEOS's clock gets at start-up (a POSIX TZ string; default this
#                       PC's, from /etc/localtime, e.g. CST6CDT,M3.2.0,M11.1.0)
#
# The pointer: the PC's mouse stands in for the joystick in port 1 (moving it pushes the stick, its button is
# fire), MOUSESPEED=1-9 (default 3); or the numeric keypad's 8, 4, 6, 2 and Right Ctrl. News, Weather and the Store
# need the server: python3 server/serve.py --port 8089 (the disk's default, N:HTTP://localhost:8089).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
DISK=${1:-$HERE/build/GEOS_FUJINET.ATR}
[ -f "$DISK" ] || { echo "no $DISK: make" >&2; exit 1; }
ATARI800=${ATARI800:-atari800}
FUJINET_DIR=${FUJINET_DIR:-$HOME/Nextcloud/Projects/computers/atari8/emulators/fujisan-portable/bin/fujinet-pc}
INSTANCE=${INSTANCE:-6}
NETSIO=$((9997 + INSTANCE))
WEB=$((8000 + INSTANCE))
for p in $NETSIO $WEB; do
    if ss -ltnu | grep -q ":$p\b"; then
        echo "port $p is in use: pick another INSTANCE" >&2
        exit 1
    fi
done
WORK=$(mktemp -d "${TMPDIR:-/tmp}/geos-fujinet.XXXXXX")
mkdir "$WORK/sd"
if [ "${KEEP:-0}" = 1 ]; then
    ln -s "$(cd "$(dirname "$DISK")" && pwd)/$(basename "$DISK")" "$WORK/sd/geos.atr"
else
    cp "$DISK" "$WORK/sd/geos.atr"
fi

TIMEZONE=${TIMEZONE:-$(tail -n1 /etc/localtime 2>/dev/null | tr -cd ' -~')}
awk -v netsio=$NETSIO -v hsio="${HSIO:-8}" -v tz="$TIMEZONE" '/^\[/ { skip = /^\[(Mount|Printer)[0-9]+\]/; boip = /^\[BOIP\]/ }
     /^timezone=/ { next }
     /^\[General\]/ && tz != "" { print; print "timezone=" tz; next }
     /^configenabled=/ { $0 = "configenabled=0" }
     /^boot_mode=/ { $0 = "boot_mode=0" }
     /^hsioindex=/ { $0 = "hsioindex=" hsio }
     boip && /^port=/ { $0 = "port=" netsio }
     !skip' "$FUJINET_DIR/fnconfig.ini" > "$WORK/fnconfig.ini"
# and its printer an Epson 80, for FujiNet Epson (the PDF: FujiNet's web page, http://localhost:$WEB/print)
printf '\n[Mount1]\nhostslot=1\npath=/geos.atr\nmode=w\n\n[Printer1]\ntype=12\nport=1\n' >> "$WORK/fnconfig.ini"

(cd "$FUJINET_DIR" && while :; do
    rc=0
    stdbuf -oL ./fujinet -c "$WORK/fnconfig.ini" -s "$WORK/sd" -u "http://0.0.0.0:$WEB" || rc=$?
    [ $rc -eq 75 ] || break      # 75: restart me (the Atari reset FujiNet)
done) > "$WORK/fujinet.log" 2>&1 &
FN=$!
trap 'pkill -P $FN 2>/dev/null; kill $FN 2>/dev/null; echo "disk: $WORK/sd/geos.atr  logs: $WORK"' EXIT INT TERM
sleep 2

# a copy of ~/.atari800.cfg (atari800 rewrites its config on exit), without the OS's SIO patch: the disk is FujiNet's
[ -f "$HOME/.atari800.cfg" ] && grep -v '^ENABLE_SIO_PATCH=' "$HOME/.atari800.cfg" > "$WORK/atari800.cfg"
echo ENABLE_SIO_PATCH=0 >> "$WORK/atari800.cfg"
"$ATARI800" -config "$WORK/atari800.cfg" -xe -pal -nobasic -netsio $NETSIO -mouse joy -mousespeed "${MOUSESPEED:-3}"
