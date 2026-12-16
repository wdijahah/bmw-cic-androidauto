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
subfolder (`PKG/AA/AAPlugin-1.2-usb/...`) is found too.

## Setup and updates

1. Extract `cic_universal-stick.zip` to the root of a FAT32 USB stick.
2. Extract the AA release zip into `PKG/AA` and the CarPlay release zip into `PKG/CPL`.
3. Put your own files at the stick root (list above). Never into `PKG/`: they would be lost with the next
   update.
4. Plug the stick into the CIC (see "When the CIC runs the stick" below). Read `UNIINSTALL.TXT` afterwards.

To update a plugin, delete everything in its `PKG/` folder except `README.txt` and extract the new zip there.
Extracting over the old files leaves files the new version no longer has, which the installers may still act
on (e.g. an old `h264blob_*.bin`). The stick root and the other package are left alone.

## Your files

The packages' installers read everything from their own folder, so before each run the universal installer
copies your files from the stick root into the package folder:

* **AA**: `AAHU.CRT` + `AAHU.KEY` (only when both are on the root; otherwise a copy shipped in the AA zip, or
  the one already on the CIC, is used). The settings `geom.txt keymap.txt vlead_ms.txt video.txt driver.txt
  gps.txt fullscreen.txt` (any letter case, as AAPlugin accepts them) and every file in `AASET/` (except
  `*.sh`). The AA installer's own rule still applies: **a setting that is not on the stick is removed from
  the CIC** (its built-in default applies). Settings copied by the last run are taken back first
  (`PKG/AA/UNISET.LST`), so deleting a setting from the root removes it from the car too.
* **CarPlay**: `MFI/certificate.p7b` + `MFI/identity.pk8` (only when both are on the root). `CPLSET/`: when the
  root has none, it is made from the package's `CPLSET/` (the defaults), so you edit it on the root and it is
  kept across updates. Before the run the package's `CPLSET/` becomes a copy of the root's, after the run the
  root's becomes a copy of the package's (the installer renames a one-shot switch such as `aecrec.on` to
  `aecrec.used`; that is kept). CarPlay's rule applies as well: a switch of its list that is not in `CPLSET/`
  is removed from the CIC. The OEM icons (`ICONS/`) come from the package.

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
folder (empty) for the AA run and removes it at the end.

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

Needs the QNX Momentics 6.3 SH4 toolchain (`QNX_HOST`, `QNX_TARGET`, as for `aa/tools/build.py`) for
`UNI/unish` and uses `aa/tools/encdec_sh.py` for `copie_scr.sh`. Result: `DIR/usb/` and
`DIR/cic_universal-stick.zip`.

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
9. The CarPlay recovery zip extracted into `PKG/CPL`: `UNI_REFUSED`, nothing uninstalled.
10. A zip extracted into a subfolder of `PKG/AA`: found (`UNI_PACKAGE_IN_SUBFOLDER`).

## Licence

PolyForm Noncommercial 1.0.0 ([LICENSE.md](LICENSE.md), [NOTICE.md](NOTICE.md)), like AAPlugin, whose
`copie_scr.sh` encoding `unish` implements. The packages keep their own licences.
