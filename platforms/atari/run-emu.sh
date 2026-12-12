#!/bin/sh
# GEOS_FUJINET_130XE.ATR in atari800 (a PAL 130XE), served by FujiNet-PC over NetSIO in D1: (read/write), with a
# window to use it in.
#
#   platforms/atari/run-emu.sh                    build/GEOS_FUJINET_130XE.ATR
#   platforms/atari/run-emu.sh DISK.ATR           another disk
#   platforms/atari/run-emu.sh DISK.ATR DISK2.ATR and a second in D2:, GEOS's drive B (a big GEOS disk of the same
#                                                 size: make data gives an empty one, build/DATA.ATR)
#   FUJINET_DIR=dir     an Atari FujiNet-PC; INSTANCE=n its ports: NetSIO 9997+n, web 8000+n (default 6). Its own
#                       SD folder's files are linked into the session's SD: CPM/ (RunCPM's disks, CPM/A/0/...)
#                       for N:CPM://; the SSH key is read from FUJINET_DIR/SD/.ssh/id_ed25519 anyway
#   HSIO=n              FujiNet's high-speed SIO index (default 8, ~25 s to DeskTop; -1: 19200, ~50 s). In
#                       atari800, index 3 stalls MyPicoDOS at GEOS.XEX's second sector on this disk (index 0 too,
#                       says syn-ack-wire): not known yet whether real hardware does
#   TNFS=host           D2: from a TNFS server instead (read/write): geos-tnfsd's folder as drive B (TNFS=localhost
#                       with ../../tools/geos-tnfsd.py running here; TNFS_DISK=name, default BUILD.ATR)
#   KEEP=1              write back to DISK.ATR (and DISK2.ATR) itself (default: copies, named when atari800 quits)
#   PREFS=0             a copy starts without the last session's FujiNet Prefs (the apps' settings: Weather's place,
#                       units, Headlines' source...; kept in build/prefs.cvt when atari800 quits, put on the next copy)
#   GEOS_ATARI=dir      geos-atari (tools/geosimg.py), default next to this checkout
#   TIMEZONE=tz         FujiNet's time zone, which GEOS's clock gets at start-up (a POSIX TZ string; default this
#                       PC's, from /etc/localtime, e.g. CST6CDT,M3.2.0,M11.1.0)
#
# The pointer: the PC's mouse stands in for the joystick in port 1 (moving it pushes the stick, its button is
# fire), MOUSESPEED=1-9 (default 3); or the numeric keypad's 8, 4, 6, 2 and Right Ctrl. Headlines, Weather and the Store
# need the server: python3 server/serve.py --port 8089 (the disk's default, N:HTTP://localhost:8089).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
# a disk as given, or else relative to platforms/atari (build/DATA.ATR from the top of the checkout too)
find_disk() {
    if [ -f "$1" ]; then echo "$1"
    elif [ -f "$HERE/$1" ]; then echo "$HERE/$1"
    else echo "no $1 (here or in $HERE): make, make data" >&2; exit 1
    fi
}
DISK=$(find_disk "${1:-build/GEOS_FUJINET_130XE.ATR}")
DISK2=
[ -z "${2:-}" ] || DISK2=$(find_disk "$2")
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
put() {      # put DISK.ATR NAME: the disk in FujiNet-PC's SD as NAME, itself (KEEP=1) or a copy
    if [ "${KEEP:-0}" = 1 ]; then
        ln -s "$(cd "$(dirname "$1")" && pwd)/$(basename "$1")" "$WORK/sd/$2"
    else
        cp "$1" "$WORK/sd/$2"
    fi
}
put "$DISK" geos.atr
[ -z "$DISK2" ] || put "$DISK2" data.atr
# and what FujiNet-PC's own SD folder has (CPM/ for N:CPM://, RunCPM's disks CPM/A/0..; .ssh/...), linked
for f in "$FUJINET_DIR"/SD/* "$FUJINET_DIR"/SD/.[!.]*; do
    [ -e "$f" ] && [ ! -e "$WORK/sd/$(basename "$f")" ] && ln -s "$(cd "$(dirname "$f")" && pwd)/$(basename "$f")" "$WORK/sd/" || true
done

# the apps' settings from the last session (a fresh copy of the disk has none)
GEOSIMG="python3 ${GEOS_ATARI:-$HERE/../../../geos-atari}/tools/geosimg.py"
PREFS_CVT=$HERE/build/prefs.cvt
if [ "${KEEP:-0}" != 1 ] && [ "${PREFS:-1}" = 1 ] && [ -f "$PREFS_CVT" ]; then
    $GEOSIMG add --replace "$WORK/sd/geos.atr" "$PREFS_CVT" >/dev/null 2>&1 && echo "FujiNet Prefs from the last session"
fi

TIMEZONE=${TIMEZONE:-$(tail -n1 /etc/localtime 2>/dev/null | tr -cd ' -~')}
awk -v netsio=$NETSIO -v hsio="${HSIO:-8}" -v tz="$TIMEZONE" -v tnfs="${TNFS:-}" '/^\[/ { skip = /^\[(Mount|Printer)[0-9]+\]/ || (tnfs != "" && /^\[Host8\]/); boip = /^\[BOIP\]/ }
     /^timezone=/ { next }
     /^\[General\]/ && tz != "" { print; print "timezone=" tz; next }
     /^configenabled=/ { $0 = "configenabled=0" }
     /^boot_mode=/ { $0 = "boot_mode=0" }
     /^hsioindex=/ { $0 = "hsioindex=" hsio }
     boip && /^port=/ { $0 = "port=" netsio }
     !skip' "$FUJINET_DIR/fnconfig.ini" > "$WORK/fnconfig.ini"
# and its printer an Epson 80, for FujiNet Epson (the PDF: FujiNet's web page, http://localhost:$WEB/print)
printf '\n[Mount1]\nhostslot=1\npath=/geos.atr\nmode=w\n\n[Printer1]\ntype=12\nport=1\n' >> "$WORK/fnconfig.ini"
[ -z "$DISK2" ] || printf '\n[Mount2]\nhostslot=1\npath=/data.atr\nmode=w\n' >> "$WORK/fnconfig.ini"
# or D2: from a TNFS server (host slot 8): geos-tnfsd
if [ -n "${TNFS:-}" ] && [ -z "$DISK2" ]; then
    printf '\n[Host8]\ntype=TNFS\nname=%s\n\n[Mount2]\nhostslot=8\npath=/%s\nmode=w\n' "$TNFS" "${TNFS_DISK:-BUILD.ATR}" \
        >> "$WORK/fnconfig.ini"
fi

(cd "$FUJINET_DIR" && while :; do
    rc=0
    stdbuf -oL ./fujinet -c "$WORK/fnconfig.ini" -s "$WORK/sd" -u "http://0.0.0.0:$WEB" || rc=$?
    [ $rc -eq 75 ] || break      # 75: restart me (the Atari reset FujiNet)
done) > "$WORK/fujinet.log" 2>&1 &
FN=$!
done_emu() {
    # (not set -e here: pgrep finding nothing, or a kill of what has gone, ended the script before the prefs were
    # kept and the disks named)
    set +e
    # FujiNet-PC can hang on its way out (after a CP/M session: NetworkProtocolCPM's destructor waits for RunCPM),
    # keeping its ports: KILL whatever is left after a few seconds
    fnpids=$(pgrep -P $FN)
    kill $FN $fnpids 2>/dev/null
    for _ in 1 2 3 4 5 6; do
        kill -0 $fnpids 2>/dev/null || break
        sleep 0.5
    done
    kill -9 $fnpids 2>/dev/null
    # keep the session's FujiNet Prefs for the next one
    if $GEOSIMG extract "$WORK/sd/geos.atr" "FujiNet Prefs" "$PREFS_CVT.new" >/dev/null 2>&1; then
        mv "$PREFS_CVT.new" "$PREFS_CVT"
    fi
    echo "disks: $WORK/sd  logs: $WORK"
}
trap done_emu EXIT INT TERM
sleep 2

# a copy of ~/.atari800.cfg (atari800 rewrites its config on exit), without the OS's SIO patch: the disk is FujiNet's
[ -f "$HOME/.atari800.cfg" ] && grep -v '^ENABLE_SIO_PATCH=' "$HOME/.atari800.cfg" > "$WORK/atari800.cfg"
echo ENABLE_SIO_PATCH=0 >> "$WORK/atari800.cfg"
"$ATARI800" -config "$WORK/atari800.cfg" -xe -pal -nobasic -netsio $NETSIO -mouse joy -mousespeed "${MOUSESPEED:-3}"
