#!/bin/ksh
# CarPlay (CPPlugin) installer for the BMW CIC HIGH (encoded as /fs/usb0/copie_scr.sh).
#
#  1. Copies dspload from the stick to /tmp: the helper for byte compares, the DSP image and the reboot.
#  2. CPL/install.sh: logs to the stick, CarPlay's files, its settings.
#  3. Reboots the CIC only if something changed (so it never loops).
# Its report goes to the stick only: CPLINSTALL.TXT.
#
# Optional progress screen: when both CPLSPLASH and SPLASH.ON are on the stick
# root, /tmp/cplsplash is started from the stick. Neither file is installed to
# flash, so the default (no SPLASH.ON) stick behaves exactly as before.
PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/bin:/mnt/EFS_RO/opt/bin:/mnt/EFS_RO/bin:/proc/boot
export PATH
umask 022
USB=/fs/usb0
PAY="$USB/CPL"
LOG="$USB/CPLINSTALL.TXT"
PLUG=/mnt/EFS_RO/Hmi/data/ro/Plugins
V=/tmp/cpl_dspload
[ -d "$PAY" ] || exit 0
VER=
[ -f "$USB/VERSION" ] && read VER <"$USB/VERSION"
echo "CarPlay installer ${VER:-(no VERSION on the stick)}" >"$LOG" || exit 80
exec >>"$LOG" 2>&1
flush() {
    /bin/sync 2>/dev/null
    sync 2>/dev/null
}
prog() { echo "$*" >/tmp/cpl_progress; }
trap 'RC=$?; if [ "$RC" != 0 ]; then prog "ERR ERROR $RC - SEE CPLINSTALL.TXT"; sleep 2; fi; prog EXIT; sleep 1; rm -f /tmp/cpl_progress /tmp/cplsplash 2>/dev/null; flush' EXIT

prog "2 STARTING"
# Opt-in only: the splash binary and the marker both live on the stick root.
if [ -f "$USB/CPLSPLASH" ] && [ -f "$USB/SPLASH.ON" ]; then
    cp "$USB/CPLSPLASH" /tmp/cplsplash && chmod 755 /tmp/cplsplash && {
        LD_LIBRARY_PATH=/usr/lib:/lib:/lib/dll:/proc/boot:$LD_LIBRARY_PATH \
            /tmp/cplsplash </dev/null >/dev/null 2>&1 &
        echo "SPLASH_STARTED"
    }
fi

prog "10 CHECKING FILES"
cp "$PAY/dspload" "$V" && chmod 755 "$V" || {
    echo NO_HELPER
    flush
    exit 81
}
"$V" verify "$V" "$PAY/dspload" || {
    echo HELPER_BAD
    flush
    exit 81
}
CHANGED=0
# inst SRC DST MODE: copy only if different, verify, atomic rename
inst() {
    if "$V" verify "$2" "$1"; then
        echo "SAME $2"
        return 0
    fi
    cp "$1" "$2.new" || {
        echo "CP_FAIL $2"
        return 1
    }
    "$V" verify "$2.new" "$1" || {
        echo "VERIFY_FAIL $2"
        rm -f "$2.new"
        return 1
    }
    chmod "$3" "$2.new"
    mv -f "$2.new" "$2" || {
        echo "MV_FAIL $2"
        return 1
    }
    "$V" verify "$2" "$1" || {
        echo "FINAL_FAIL $2"
        return 1
    }
    echo "INSTALLED $2"
    CHANGED=1
}

prog "25 INSTALLING"
. "$PAY/install.sh"

prog "90 FINISHING"
flush
if [ "$CHANGED" = 1 ]; then
    prog "100 INSTALLED"
    echo "INSTALLED_REBOOTING"
    flush
    "$V" sysreboot
else
    prog "100 UP TO DATE"
    echo "UP_TO_DATE_NO_REBOOT"
fi
flush
exit 0
