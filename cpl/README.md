# cpl: CarPlay for the BMW CIC

CPPlugin and libcicplay: wired and wireless Apple CarPlay on the CIC HIGH head unit (QNX 6.3.2, SH4), with its
installer and the stick's settings. It is installed by its own USB stick and leaves Android Auto (`../aa/`) alone.

## Getting the sources

```
git clone --recurse-submodules <this repo>      # or, after a plain clone: git submodule update --init --recursive
```

The build uses mbed TLS from `aa/third_party/mbedtls`, FAAD2, lwIP and Monocypher from `cpl/third_party/` (all git
submodules), the c64avc decoder from `com/c64avc/` and the RTL8821CU firmware from `com/wireless/realtek/`.

## What you need

- **QNX Momentics 6.3.0 SP3**, its SH4 GNU tools (`ntosh-gcc-3.3.5` ...): `QNX_HOST` / `QNX_TARGET` point at it.
  Only the GNU tools are run (no qcc, no licence check).
- **TI C6000 code generation tools 7.4.24** (the last release for the plain C64x): `TI_CGT` points at it.
- Python 3.9+, and Pillow for `cpl/tools/make_oem_icon.py`.
- An **MFi identity** (`certificate.p7b`, `identity.pk8`) in a directory of your own, outside the repo: `MFI_DIR`.
  Without it the stick is built without `MFI/`.

## Building the stick

From the repository's root:

```bash
python3 cpl/tools/make_oem_icon.py --out /path/to/icons      # once: the CarPlay OEM exit icons
QNX_HOST=... QNX_TARGET=... TI_CGT=... DSP_BUILD=/path/to/dsp-build \
MFI_DIR=/path/to/mfi ICONS_DIR=/path/to/icons \
    python3 cpl/tools/build.py --out /path/to/out
```

The stick is `out/usb/` (copy its contents to the root of a FAT32 stick); `out/cic_cpl-<version>.zip` is the same
without the MFi identity, `out/cic_cpl-recovery.zip` is a stick that uninstalls CarPlay, and `out/cic_cpl-fs0.zip`
is a read-only stick that dumps `/dev/fs0` (also buildable standalone with `cpl/tools/build_fs0_stick.py`). `--no-blob`
builds without the DSP decoder blobs (the TI tools are then not needed).

## Supported HmiMain builds

| HmiMain build                             | Date       | DSP image |
| ----------------------------------------- | ---------- | --------- |
| `CIC_L6_Release B1003-500-0947B` Build 51 | 2009/11/13 | 2026684   |
| `CIC_L6_1009 B1009-500-1019C` Build 91    | 2010/05/06 | 2356132   |
| `CIC_L6_1009 B1009-500-1023AJ` Build 100  | 2010/06/09 | 2356132   |
| `CIC_L6_1009 B1009-500-1023B` Build 103   | 2010/06/14 | 2362232   |
| `CIC_L6_1009 B1009-500-1023BJ` Build 106  | 2010/07/01 | 2356132   |
| `CIC_L6_1009 B1009-500-1023C` Build 107   | 2010/07/01 | 2362340   |
| `CIC_L6_1103 B1103-500-1048A` Build 43    | 2010/11/26 | 2363004   |
| `CIC_L6_1103 B1103-500-1049A` Build 44    | 2010/12/03 | 2363004   |
| `CIC_L6_1107 B1107-501-1121A` Build 11    | 2011/05/20 | 2363004   |
| `CIC_L6_1107 B1107-501-1123B` Build 14    | 2011/06/06 | 2363004   |
| `CIC_L6_1107 B1107-501-1123C` Build 15    | 2011/07/12 | 2363004   |
| `CIC_L6_1107 B1107-501-1123I` Build 23    | 2011/08/31 | 2363004   |
| `CIC_L6_1107 B1107-501-1123L` Build 32    | 2011/10/21 | 2363004   |
| `CIC_L6_1107 B1107-501-1123Q` Build 41    | 2012/01/12 | 2363004   |
| `CIC_L6_1107 B1107-501-1123S` Build 46    | 2012/04/05 | 2363004   |
| `CIC_L6_1203 B1203-490-1135A` Build 68    | 2011/08/31 | 2363004   |
| `CIC_L6_1203 B1203-490-1143A` Build 72    | 2011/10/21 | 2363004   |
| `CIC_L6_1203 B1203-490-1215A` Build 105   | 2012/04/05 | 2363004   |
| `CIC_L5_1107 B1107-501-1121A` Build 12    | 2011/05/20 | 2363004   |
| `CIC_L5_1203 B1203-490-1207A` Build 77    | 2012/02/09 | 2363004   |

If your HmiMain or DSP image is not listed:

1. Copy the contents of `cic_cpl-fs0.zip` (built by `cpl/tools/build.py` or `cpl/tools/build_fs0_stick.py`) to the root
   of a FAT32 USB stick and plug it into the running CIC. It is read-only on the CIC and writes `CICVER/fs0.img`
   (raw copy of `/dev/fs0`), then reboots once when done.
2. On a PC, extract `HmiMain` and `dvd_dm642.bin` from the dump:

   ```bash
   python3 cpl/tools/extract_fs0.py CICVER/fs0.img
   ```

3. Open an issue with `HmiMain`, `dvd_dm642.bin`, `CICVER.TXT`, and your `plugin.log`. Do not share `fs0.img` itself:
   it contains private vehicle and owner data.

## Wireless

Wireless CarPlay needs a USB Wi-Fi + Bluetooth dongle with the Realtek **RTL8821CU** chip. Tested: TP-Link Archer
T2UB Nano. Other RTL8821CU Wi-Fi + Bluetooth dongles should work but are untested. Dongles with other Realtek chips
(RTL8811CU, RTL8812BU, RTL8188 and so on) are not supported.

## Button remapping (`CPLSET/buttons.txt`)

See [`CPLSET/buttons.txt`](stick/CPLSET/buttons.txt) on the USB stick. Defaults:

- **iDrive hardkeys** (active while CarPlay is on screen and not under camera/PDC): `menu` (default `home`), `option` (`cic_home`), `media` / `cd` (`now_playing`), `radio` (`stock`), `tel` (`phone`), `nav` (`maps`).
- **Steering wheel / center stack**: `mfl_voice` / `ptt` (`siri`), `mfl_tel` (`call`), `mfl_skip` (`skip`), `panel_skip` (`skip`), `mfl_wheel` / `wheel` (F-series steering-wheel scroll wheel turned, one track a flick: `skip` or `stock`; `mfl_wheel_inverted=1` for up = next / down = previous, default `0`), `mfl_wheel_press` / `wheel_press` (its short push, on the release: `play_pause` or any single-button action). While CarPlay audio is the source, the skip keys and the scroll wheel are CarPlay's alone (the car does not react to them, and a long push of the scroll wheel does nothing); on any other source they are the car's. A scroll wheel push set to a non-media action (e.g. `select`) is CarPlay's whenever that action is, like the other steering-wheel buttons.
- **Actions**: `stock` (pass through to CIC), `home`, `back`, `select` (the knob's push), `cic_home` (leave CarPlay to CIC Main Menu), `maps`, `now_playing`, `phone`, `music`, `siri`, `play_pause`, `play`, `pause`, `next`, `prev`, `call` (answer/end active call even when hidden, else CarPlay Phone), `call_only` (answer/end calls, else stock CIC), `call_accept`, `call_end`, `mute`, and `skip` (`mfl_skip` / `panel_skip` / `mfl_wheel` only).

If `CHmiApplicationManager` cannot be resolved at runtime, `menu` and any `cic_home` binding stay stock CIC so you cannot be stranded without a CIC Main Menu button.

## Dark mode

**Apple CarPlay > Dark mode** sets when CarPlay is dark. A choice applies at once; only in a session that began with "Never" it applies from the next Connect. It is kept in `/mnt/hbdebug/cpl/dark.txt`, which the installer never touches.

- **Never** (default): CarPlay looks as it did without this setting.
- **With lights on**: while the dipped beam is on, also in daylight when it rains.
- **At night**: by the car's own day / night signal, which the CIC's map follows when its colours are automatic. A car that does not send it gets "With lights on".
- **Always**.

"With lights on" and "At night" need the car's signals, read so far in `B1107-501-1123B` only. The line under the choices shows what the car says now.

## Languages

The CarPlay page follows the language set on the CIC: the button labels, the settings line under them and the status
line are shown in English, German, French, Italian, Spanish, Dutch, Portuguese or Polish (any other language: English).
CPPlugin.so reads the CIC's RHMI data model `mmi.language` the same way it reads `vehicle.location`, so no HmiMain
addresses are involved and every supported build gets it; a language change shows up while the page is open. Texts go
to the CIC as UTF-16, so accents and Polish letters come out right.

The English texts are in `src/cic/cpl_messages.h`, their translations in `src/cic/cpl_i18n.h`. CPPlugin.so (NOR flash)
holds only the button labels and the settings words; every other text is translated by libcicplay.so, so a status
shown before libcicplay.so is loaded (for example "Corrupt Install") stays English. `plugin.log` is always English and
records the CIC's language number (`mmi.language=`).

## Troubleshooting

- **No call or Siri audio (voice connection refused):** Create an empty file named `nosvs.on` inside `CPLSET/` on the USB stick
  and reinstall.

## Licence

GPL-3.0 (`LICENSE`), except `src/dsp/` (cicaalive and dspload, AAPlugin's code with our changes: PolyForm
Noncommercial 1.0.0, `src/dsp/LICENSE.md`). The third-party components are in `../NOTICE`.

## References

- [DiPlay](https://github.com/shihabal3amri/DiPlay) (GPL-3.0): CarPlay for BYD Android head units. The AirPlay
  pairing (`src/airplay/ap_pairing.c`, `ap_crypto.c`), the timing channel (`ap_ntp.c`), the audio streams
  (`ap_audio.c`), the receiver identity (`ap_identity.c`) and the local MFi authentication (`src/mfi/mfi_local.c`)
  follow its implementation.
