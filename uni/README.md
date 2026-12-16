# Universal install stick (Android Auto + CarPlay)

One USB stick that installs both plugins: AAPlugin (Android Auto, [`aa/`](../aa/README.md)) and CPPlugin
(CarPlay, [`cpl/`](../cpl/README.md)). Its installer never changes. You only drop the latest release zips,
unmodified, into their folders; the stick runs each package's own installer, then restarts the CIC once if
anything was installed.

## Stick layout

```
copie_scr.sh          the universal installer (encoded; from cic_universal-stick.zip, never edited)
UNI/unish             its helper
UNI-INSTALL.txt       short instructions; UNI-LICENSE.md, UNI-NOTICE.md
PKG/AA/               the AA release zip (AAPlugin-<ver>-usb.zip), extracted here as is
PKG/CPL/              the CarPlay release zip (cic_cpl-<ver>.zip), extracted here as is
AAHU.CRT, AAHU.KEY    yours: the Android Auto head-unit certificate (PEM)
geom.txt, ...         yours: AA settings (geom, keymap, vlead_ms, video, driver, gps, fullscreen)
AASET/                yours, optional: any other AA setting files (copied next to the AA package)
MFI/                  yours: certificate.p7b + identity.pk8 (CarPlay MFi identity)
CPLSET/               yours: CarPlay settings (made from the package's CPLSET/ the first time)
UNIINSTALL.TXT        the report of the last run (each package's own report is appended)
```

Either package may be left out: an empty `PKG/AA` or `PKG/CPL` is skipped. A zip extracted into its own
subfolder (`PKG/AA/AAPlugin-1.2-usb/...`) is found too, but only when it is the only one: with two such
subfolders nothing is installed from that slot (`UNI_MANY_PACKAGES`).

Also written to the stick root: `AASPLASH.TXT` (log of AAPlugin's progress screen, whose path is fixed) and
`CPLSET/` (see below).

## Setup and updates

1. Extract `cic_universal-stick.zip` to the root of a FAT32 USB stick.
2. Extract the AA release zip into `PKG/AA` and the CarPlay release zip into `PKG/CPL`.
3. Put your own files at the stick root (list above). Never into `PKG/`: they would be lost with the next
   update.
4. Plug the stick into the CIC (see "When the CIC runs the stick" below). Read `UNIINSTALL.TXT` afterwards.

To update a plugin, delete everything in its `PKG/` folder except `README.txt` and extract the new zip there.
Extracting over the old files leaves files the new version no longer has, which the installers may still act
on (e.g. an old `h264blob_*.bin`). The stick root and the other package are left alone. The package's logs
(`AALOGS/`, `CPLOGS/`, `AADUMP/`, ...) are in its folder: copy them off first if you need them.

## Your files

The packages' installers read everything from their own folder, so before each run the universal installer
copies your files from the stick root into the package folder. What it copied is listed in
`PKG/AA/UNISET.LST` and `PKG/CPL/UNIUSER.LST` and deleted again at the start of the next run, so a file you
delete from the root is gone for the installer too. Anything else in `PKG/` is never deleted by it.

* **AA**:
  * `AAHU.CRT` + `AAHU.KEY`, when both are on the root. Without them, a copy shipped inside the AA zip (if it
    has one) or the certificate already on the CIC is used.
  * Every file in `AASET/`, except `*.sh` and names the AA package already has (`UNI_AA_SETTING_REFUSED`).
  * The settings `geom.txt keymap.txt vlead_ms.txt video.txt driver.txt gps.txt fullscreen.txt` from the
    root (any letter case, as AAPlugin accepts them), unless `AASET/` has the same one (`AASET/` wins).
  * If a copy fails, AA is not installed in that run (`UNI_AA_SETTING_FAILED`), so a setting is never
    removed from the car by mistake.
  * The AA installer's own rule still applies: **a setting that is not on the stick is removed from the CIC**
    (its built-in default applies).
* **CarPlay**:
  * `MFI/certificate.p7b` + `MFI/identity.pk8`, when both are on the root.
  * `CPLSET/`: when the root has none, it is made from the package's `CPLSET/` (the defaults), so you edit it
    on the root and it is kept across updates. Before the run the package's `CPLSET/` becomes a copy of the
    root's, after the run the root's becomes a copy of the package's (the installer renames a one-shot switch
    such as `aecrec.on` to `aecrec.used`; that is kept). CarPlay's rule applies as well: a switch of its list
    that is not in `CPLSET/` is removed from the CIC.
  * Because the root `CPLSET/` wins, **default switches added by a later CarPlay release are not picked up**.
    After updating `PKG/CPL`, compare the root `CPLSET/` with `PKG/CPL/CPLSET/` as extracted from the new zip
    (before plugging the stick in), or delete the root `CPLSET/` to start again from the new defaults and redo
    your own changes.
  * The OEM icons always come from the package (`PKG/CPL/ICONS/`); an `ICONS/` folder on the root is ignored.

Copies of the certificate, key and MFi identity end up in `PKG/AA` and `PKG/CPL/MFI`: treat the whole stick
as private.

## What the installer does

For AA, then CarPlay:

1. Finds the package and checks it has its payload folder (`AAP/` or `CPL/`).
2. Copies your files into it (above).
3. Decodes the package's `copie_scr.sh` to `/tmp` with `UNI/unish`, which:
   * refuses it unless it is that package's installer (`PAY="$USB/AAP"` or `PAY="$USB/CPL"` in it): the
     CarPlay recovery stick, the AA uninstaller and the fs0 extractor do not have that line and are never run;
   * replaces its line `USB=/fs/usb0` by `USB="${UNI_PKG:?}"` (the package folder), so it reads its payload,
     your copied files and writes its logs (`AAINSTALL.TXT`, `AALOGS/`, `CPLINSTALL.TXT`, `CPLOGS/`,
     `CICINFO.TXT`, `AADUMP/` ...) in the package folder. This line must be there, exactly, or the package is
     not installed;
   * replaces every command line ending in ` sysreboot` (both installers: `"$DIR/dspload" sysreboot`,
     `"$V" sysreboot`) by `... uni_noreboot >/dev/null 2>&1; uni_rb`: dspload gets a mode it does not know (it
     only prints its usage) and `uni_rb`, a function inserted after the `#!` line, records the reboot request
     in `/tmp/uni_reboot`. If a future installer reboots in another way this is logged as `UNI_WARNING`: it
     then restarts the CIC itself and the next package is installed when the stick is plugged in again.
4. Runs it with `/bin/ksh` in its own process, logs its exit code and appends its report to `UNIINSTALL.TXT`.

At the end it restarts the CIC once if an installer asked for it (with the first dspload found in
`/tmp/cpl_dspload`, `/tmp/aap_dspload`, `/mnt/hbdebug/cpl/dspload`, `/mnt/hbdebug/aap/dspload`, else
`unish reboot`), otherwise logs `UNI_UP_TO_DATE_NO_REBOOT`. Like the plugins' own sticks it never loops: the
run after the restart finds everything installed.

AAPlugin's progress screen (`aapsplash`) quits when `/fs/usb0/AAP` is missing; the installer creates that
folder (empty) for the AA run and removes it at the end (only if it is empty). When AA ended well and CarPlay
follows, the screen shows `50 INSTALLING CARPLAY` during the CarPlay run (instead of AA's `100`, which would
hand back to the HMI after 8 s), then `100 DONE - RESTARTING CIC`, `100 ALREADY UP TO DATE` or a CarPlay
error. aapsplash quits on its own 240 s after it started, so a long run ends without the screen.

## Recovery

The universal stick only installs. To uninstall or recover, use the plugins' own sticks on a separate stick (or
with only their files on it): the CarPlay recovery zip (`cic_cpl-recovery.zip`, which uninstalls CarPlay
unconditionally) and the AA uninstaller. Never put them into `PKG/` (they are refused there anyway).
If a package's installer fails, `UNIINSTALL.TXT` shows its report; what it installed before the error stays,
as with its own stick.

## When the CIC runs the stick

The docs disagree: AA's README says the CIC runs `copie_scr.sh` only while booting (plug the stick in and
restart the CIC), while the installers' own headers say it runs when the stick is plugged into a CIC that has
fully started and not at boot. The universal stick works the same way as the plugins' sticks, whichever it is.
Check it in the car (below).

## Build

```
python3 uni/tools/build.py [--out DIR]     (DIR defaults to uni/out)
```

Needs the QNX Momentics 6.3 SH4 toolchain for `UNI/unish`: set `QNX_HOST` and `QNX_TARGET` (defaults
`C:/QNX630/host/win32/x86` and `C:/QNX630/target/qnx6`, as in `aa/tools/build.py`; for a 6.3.2 install e.g.
`QNX_HOST=C:/QNX632/host/win32/x86`, `QNX_TARGET=C:/QNX632/target/qnx6`). Uses `aa/tools/encdec_sh.py` for
`copie_scr.sh`. The version shown in `UNIINSTALL.TXT` is the date of the last commit touching `uni/`
(`YYYY.M.D`; today's date outside git). Result: `DIR/usb/` and `DIR/cic_universal-stick.zip`.

## Tests in the car (not done yet)

1. Stick with only `PKG/AA` (current AA zip): AA installs, `UNI_REBOOT_DEFERRED` in the AA report, one
   restart; the next run says `UNI_UP_TO_DATE_NO_REBOOT`. The progress screen shows and goes away.
2. Only `PKG/CPL`: the same for CarPlay; `CPLSET/` appears on the root; `CPLOGS/` in `PKG/CPL`.
3. Both: AA, then CarPlay, then exactly one restart; both plugins work afterwards.
4. When the CIC runs the stick: plugged in at boot, or into a running CIC (see above).
5. A long run (AA's DSP dump, a first install of both): the CIC does not stop the script before the end.
6. `mkdir` of `PKG/AA/AALOGS` and `PKG/AA/AADUMP` (AA uses `mkdir -p`, one level deeper than on its own stick).
7. AA settings: `geom.txt` on the root is installed; deleted from the root, it is removed from the CIC.
8. `aecrec.on` in the root `CPLSET/` becomes `aecrec.used` on the root after the run.
9. The CarPlay recovery zip extracted into an empty `PKG/CPL`: `UNI_NOT_AN_INSTALLER`; extracted over a
   CarPlay package (its `copie_scr.sh` replaced): `UNI_REFUSED`. Nothing uninstalled either way.
10. A zip extracted into a subfolder of `PKG/AA`: found (`UNI_PACKAGE_IN_SUBFOLDER`).
11. Both packages: the progress screen shows `50 INSTALLING CARPLAY` during the CarPlay run, then the final text.

## Licence

PolyForm Noncommercial 1.0.0 ([LICENSE.md](LICENSE.md), [NOTICE.md](NOTICE.md)), like AAPlugin, whose
`copie_scr.sh` encoding `unish` implements. The packages keep their own licences.
