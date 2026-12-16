#!/bin/ksh
# Universal install stick for the BMW CIC HIGH (encoded as /fs/usb0/copie_scr.sh): installs the Android Auto
# package (AAPlugin) and the CarPlay package (CPPlugin) from one stick. This script never changes: the packages
# are dropped, unmodified, into PKG/AA and PKG/CPL (each its release zip, extracted).
#
# For each package (AA first, then CarPlay):
#  1. Finds PKG/<P>/copie_scr.sh (or one in a single subfolder of PKG/<P>). The package must have its payload
#     folder (AAP/ or CPL/): uninstall/recovery sticks are refused (they have none).
#  2. Copies the user's own files from the stick root into the package folder: AAHU.CRT/AAHU.KEY and the AA
#     settings (geom.txt ... at the root, or anything in AASET/); MFI/ and CPLSET/ for CarPlay (CPLSET/ is
#     seeded from the package when the root has none, and the package's installer changes are copied back).
#  3. Decodes the package's own copie_scr.sh to /tmp with UNI/unish, which checks it is that package's
#     installer, points its USB= line at the package folder and turns its reboot into a request
#     (uni_rb: /tmp/uni_reboot). Runs it with ksh in its own process and logs its exit code and its report.
#  4. At the end reboots the CIC once, only if an installer asked for it (so it never loops).
# Report: UNIINSTALL.TXT on the stick root (each package's own report is appended to it).
PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/bin:/mnt/EFS_RO/opt/bin:/mnt/EFS_RO/bin:/proc/boot
export PATH
umask 022
USB=/fs/usb0
LOG="$USB/UNIINSTALL.TXT"
H=/tmp/uni_unish
RB=/tmp/uni_reboot
[ -d "$USB/PKG" ] || exit 0
echo "Universal install stick @VERSION@" >"$LOG" || exit 80
exec >>"$LOG" 2>&1
flush() {
    /bin/sync 2>/dev/null
    sync 2>/dev/null
}
date 2>/dev/null
rm -f "$RB"
cp "$USB/UNI/unish" "$H" && chmod 755 "$H" || {
    echo "UNI_NO_HELPER (UNI/unish missing on the stick?)"
    flush
    exit 81
}
SH=/bin/ksh
[ -x "$SH" ] || SH=ksh
# The AA settings AAPlugin reads from its stick root (aa/installer/copie_scr.plain.sh).
AASETS="geom keymap vlead_ms video driver gps fullscreen"
MADEAAP=0

# One level only: the CIC's mkdir -p walks up to /mnt and fails there.
mkdir1() {
    [ -d "$1" ] || mkdir "$1"
}

# mirror SRC DST: DST's files become exactly SRC's (one level, files only).
mirror() {
    mkdir1 "$2" || {
        echo "UNI_NO_DIR $2"
        return 1
    }
    for F in "$2"/*; do
        [ -f "$F" ] || continue
        [ -f "$1/${F##*/}" ] || rm -f "$F"
    done
    for F in "$1"/*; do
        [ -f "$F" ] || continue
        cp "$F" "$2/${F##*/}" || {
            echo "UNI_COPY_FAILED $F"
            return 1
        }
    done
    return 0
}

# pkgdir P: D = the folder of package slot P (PKG/P, or a single subfolder holding copie_scr.sh).
pkgdir() {
    D="$USB/PKG/$1"
    [ -f "$D/copie_scr.sh" ] && return 0
    for S in "$USB/PKG/$1"/*; do
        [ -f "$S/copie_scr.sh" ] || continue
        D=$S
        echo "UNI_PACKAGE_IN_SUBFOLDER $D"
        return 0
    done
    return 1
}

# aa_user DIR: certificate and settings from the stick root (and AASET/) into the AA package folder.
# The settings copied there by the last run are taken back first (UNISET.LST), so a setting deleted
# from the stick root is also gone for the installer (which then removes it from the CIC, as AAPlugin does).
aa_user() {
    if [ -f "$USB/AAHU.CRT" ] && [ -f "$USB/AAHU.KEY" ]; then
        cp "$USB/AAHU.CRT" "$1/AAHU.CRT" && cp "$USB/AAHU.KEY" "$1/AAHU.KEY" || {
            echo "UNI_AA_CERT_COPY_FAILED"
            return 1
        }
        echo "UNI_AA_CERT (AAHU.CRT + AAHU.KEY from the stick root)"
    fi
    if [ -f "$1/UNISET.LST" ]; then
        while read N; do
            case "$N" in "" | */* | .*) continue ;; esac
            rm -f "$1/$N"
        done <"$1/UNISET.LST"
        rm -f "$1/UNISET.LST"
    fi
    : >"$1/UNISET.LST" || {
        echo "UNI_AA_SETTINGS_FAILED (stick read-only or full?)"
        return 1
    }
    for N in $AASETS; do
        typeset -u U=$N
        for S in "$USB/$N.txt" "$USB/$N.TXT" "$USB/$U.TXT"; do
            [ -f "$S" ] || continue
            cp "$S" "$1/$N.txt" && echo "$N.txt" >>"$1/UNISET.LST" && echo "UNI_AA_SETTING $N.txt"
            break
        done
    done
    if [ -d "$USB/AASET" ]; then
        for S in "$USB/AASET"/*; do
            [ -f "$S" ] || continue
            B=${S##*/}
            case "$B" in
            *.sh | *.SH | *.Sh | *.sH | UNISET.LST | uniset.lst)
                echo "UNI_AA_SETTING_REFUSED $B"
                continue
                ;;
            esac
            [ -d "$1/$B" ] && {
                echo "UNI_AA_SETTING_REFUSED $B (a folder of the package)"
                continue
            }
            cp "$S" "$1/$B" && echo "$B" >>"$1/UNISET.LST" && echo "UNI_AA_SETTING $B (AASET/)"
        done
    fi
    return 0
}

# cpl_user DIR: MFi identity and CPLSET/ from the stick root into the CarPlay package folder.
cpl_user() {
    if [ -f "$USB/MFI/certificate.p7b" ] && [ -f "$USB/MFI/identity.pk8" ]; then
        mkdir1 "$1/MFI" && cp "$USB/MFI/certificate.p7b" "$1/MFI/certificate.p7b" &&
            cp "$USB/MFI/identity.pk8" "$1/MFI/identity.pk8" || {
            echo "UNI_CPL_MFI_COPY_FAILED"
            return 1
        }
        echo "UNI_CPL_MFI (MFI/ from the stick root)"
    fi
    if [ ! -d "$USB/CPLSET" ] && [ -d "$1/CPLSET" ]; then
        mirror "$1/CPLSET" "$USB/CPLSET" || return 1
        echo "UNI_CPLSET_SEEDED (CPLSET/ on the stick root, from the package: edit it there)"
    fi
    if [ -d "$USB/CPLSET" ]; then
        mirror "$USB/CPLSET" "$1/CPLSET" || return 1
        echo "UNI_CPLSET (CPLSET/ from the stick root)"
    fi
    return 0
}

# cpl_back DIR: the installer renames one-shot switches (aecrec.on -> aecrec.used): keep that on the root.
cpl_back() {
    [ -d "$USB/CPLSET" ] && [ -d "$1/CPLSET" ] || return 0
    mirror "$1/CPLSET" "$USB/CPLSET" && echo "UNI_CPLSET_SYNCED_BACK"
}

# run KIND DIR: decode the package's copie_scr.sh, adapt it, run it in its own ksh.
run() {
    case "$1" in
    AA)
        REQ='PAY="$USB/AAP"'
        ILOG="$2/AAINSTALL.TXT"
        ;;
    *)
        REQ='PAY="$USB/CPL"'
        ILOG="$2/CPLINSTALL.TXT"
        ;;
    esac
    T="/tmp/uni_$1.sh"
    rm -f "$T"
    # unish dec (\n = newline):
    # -r: it is that package's installer (an uninstall/recovery script has no such line).
    # -s: its own USB=/fs/usb0 line now names the package folder (it must be there, as a whole line).
    # -t: each command line that ends in " sysreboot" (the reboot: "$V" sysreboot) calls dspload with an
    #     unknown mode (it only prints its usage) and then uni_rb, defined by -p, which records the request.
    S1='\nUSB=/fs/usb0\n'
    S2='\nUSB="${UNI_PKG:?}"\n'
    T1=' sysreboot\n'
    T2=' uni_noreboot >/dev/null 2>&1; uni_rb\n'
    PRE='uni_rb() { echo UNI_REBOOT_DEFERRED; : >/tmp/uni_reboot; }\n'
    OUT=$("$H" dec "$2/copie_scr.sh" "$T" -r "$REQ" -s "$S1" "$S2" -t "$T1" "$T2" -p "$PRE")
    RC=$?
    echo "$OUT"
    if [ "$RC" != 0 ]; then
        echo "UNI_REFUSED $1 $2/copie_scr.sh (unish rc=$RC): not installed"
        rm -f "$T"
        return 1
    fi
    case "$OUT" in
    *"UNISH -t 0 "*) echo "UNI_WARNING $1: its reboot is not intercepted; if it reboots the CIC, plug the stick in again for the rest" ;;
    esac
    UNI_PKG=$2
    export UNI_PKG
    echo "UNI_RUN $1 ($2)"
    flush
    "$SH" "$T" </dev/null
    RC=$?
    rm -f "$T"
    echo "UNI_DONE $1 rc=$RC"
    if [ -f "$ILOG" ]; then
        echo "---- $ILOG"
        cat "$ILOG"
        echo "---- end of ${ILOG##*/}"
    fi
    flush
    return 0
}

DONE=
for P in AA CPL; do
    if ! pkgdir "$P"; then
        echo "UNI_NO_PACKAGE PKG/$P"
        continue
    fi
    if [ -d "$D/AAP" ]; then
        K=AA
    elif [ -d "$D/CPL" ]; then
        K=CPL
    else
        echo "UNI_NOT_AN_INSTALLER $D (no AAP/ or CPL/ folder; uninstall/recovery sticks are never run from here)"
        continue
    fi
    [ "$K" = "$P" ] || echo "UNI_NOTE PKG/$P holds the $K package"
    case " $DONE " in *" $K "*)
        echo "UNI_DUPLICATE $K in $D: skipped"
        continue
        ;;
    esac
    DONE="$DONE $K"
    if [ "$K" = AA ]; then
        aa_user "$D" || {
            echo "UNI_SKIPPED AA (user files)"
            continue
        }
        # AAPlugin's progress screen (aapsplash) quits when /fs/usb0/AAP is missing: give it one.
        if [ ! -d "$USB/AAP" ] && mkdir "$USB/AAP"; then MADEAAP=1; fi
        run AA "$D"
    else
        cpl_user "$D" || {
            echo "UNI_SKIPPED CPL (user files)"
            continue
        }
        run CPL "$D" && cpl_back "$D"
    fi
done

[ "$MADEAAP" = 1 ] && rmdir "$USB/AAP"
flush
if [ -f "$RB" ]; then
    rm -f "$RB"
    echo "UNI_INSTALLED_REBOOTING"
    for B in /tmp/cpl_dspload /tmp/aap_dspload /mnt/hbdebug/cpl/dspload /mnt/hbdebug/aap/dspload; do
        [ -x "$B" ] || continue
        echo "UNI_REBOOT_WITH $B"
        flush
        "$B" sysreboot
        echo "UNI_REBOOT_FAILED $B rc=$?"
    done
    echo "UNI_REBOOT_WITH unish"
    flush
    "$H" reboot
    echo "UNI_REBOOT_FAILED (restart the CIC by hand)"
else
    echo "UNI_UP_TO_DATE_NO_REBOOT"
fi
flush
exit 0
