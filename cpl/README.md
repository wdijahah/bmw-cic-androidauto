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
- **Steering wheel / center stack**: `mfl_voice` / `ptt` (`siri`), `mfl_tel` (`call`), `mfl_skip` (`skip`), `panel_skip` (`skip`), `mfl_wheel` / `wheel` (F-series steering-wheel scroll wheel turned, one track a flick: `skip`, or `list` to scroll the playing queue in the instrument cluster, where a push plays the marked track (needs `CPLSET/queue.on`, tested in `B1107-501-1123B`; skips where there is no queue or the cluster's list code is another), or `stock`; `mfl_wheel_inverted=1` for up = next / down = previous when skipping, default `0`), `mfl_wheel_press` / `wheel_press` (its short push, on the release: `play_pause` or any single-button action). While CarPlay audio is the source, the skip keys and the scroll wheel are CarPlay's alone (the car does not react to them, and a long push of the scroll wheel does nothing; where the cluster shows the track, a turn of the scroll wheel also opens the cluster's list, see [Music in the instrument cluster](#music-in-the-instrument-cluster)); on any other source they are the car's. A scroll wheel push set to a non-media action (e.g. `select`) is CarPlay's whenever that action is, like the other steering-wheel buttons.
- **Actions**: `stock` (pass through to CIC), `home`, `back`, `select` (the knob's push), `cic_home` (leave CarPlay to CIC Main Menu), `maps`, `now_playing`, `phone`, `music`, `siri`, `play_pause`, `play`, `pause`, `next`, `prev`, `call` (answer/end active call even when hidden, else CarPlay Phone), `call_only` (answer/end calls, else stock CIC), `call_accept`, `call_end`, `mute`, and `skip` (`mfl_skip` / `panel_skip` / `mfl_wheel` only).

If `CHmiApplicationManager` cannot be resolved at runtime, `menu` and any `cic_home` binding stay stock CIC so you cannot be stranded without a CIC Main Menu button.

## Music in the instrument cluster

The instrument cluster shows what CarPlay plays. With CarPlay the car's source is AUX, for which the
cluster's entertainment list (the one the steering-wheel scroll wheel opens) only says "AUX active / Steer. wheel switch
controls inactive!". While CarPlay plays, those lines are the track's title, artist and album instead. Nothing to set, and
it works with every app that tells iOS what it plays. The code in HmiMain that sends this list is found from its vtable
and compared with the code of `B1107-501-1123B`, where it was read and tested: a build with the same code gets the track
info, any other is left alone (`plugin.log`: `cluster track hook`). A line shows about 21 characters (a longer title is broken over two), in the letters the cluster's font has.

With `mfl_wheel=list` in `buttons.txt` and the switch `CPLSET/queue.on` the same list becomes the phone's playback queue
(where the code that sends the list's position and style is that of `B1107-501-1123B` too, and the two are found beside
the list in the car's memory; `plugin.log` says so: `cluster track: the queue as a list`, `cluster list: position and style`), in
the look of the car's own track lists: the scroll wheel moves the mark, a push plays the marked track, and the track that
plays has the tick. Left alone for a few seconds, the list goes back to the track's three lines. `queue.on` makes CarPlay
ask the phone for its queue and offer to set its position (iAP2 `0x5003`); a phone that refuses the identification with
that gets it again without, and where an app has no queue, or the checks above do not hold, the wheel skips as with
`mfl_wheel=skip`. Both parts are tested in `B1107-501-1123B` only; reports from other builds are welcome.

What the apps give (iPhone 16 Pro Max, iOS 27.2.1, December 2026):

| App | Title, artist, album | Queue as a list | Play an entry |
| --- | --- | --- | --- |
| Apple Music: album or playlist | yes | yes | yes |
| Apple Music: autoplay or a station | yes | the list it came from, then previous / this / next | within that list; then one step |
| Spotify | yes | no (it tells no queue) | no: the wheel skips |
| foobar2000 | yes | no | no: the wheel skips |
| VLC | yes | no | no: the wheel skips |

- Apple Music sends the list a moment after an album begins; until then a track without a title is "Track 3".
- A track picked among those autoplay added turns the queue into a station, for which the phone sends no list and no
  position. It plays on in the order of the list it was picked from, so that list stays until its end; after that the
  list is "Previous track", the track that plays and "Next track".
- A queue may also come as ids without titles. The titles could only be had by reading all of the phone's music library,
  which is not done: the tracks that have played have their titles, the others their number.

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

## Android Auto on the same CIC

CarPlay and Android Auto (`../aa/`, installed by its own stick) can be used one after the other without a CIC reboot.
Only CarPlay does anything for this; Android Auto is used as it is. Each plugin links its own patched DSP image over
the car's `dvd_dm642.bin` (a link in RAM, `dspload on`), and both hook the same steering-wheel keys.

- **DSP image.** CarPlay's `dspload on` removes Android Auto's link before it links its own image (the DSP is then
  rebooted, as in the first session of a boot). When Android Auto is installed (`/mnt/hbdebug/aap/dvd_dm642_aa.bin`
  exists), every CarPlay session removes its own link when it ends (`dspload release`, no DSP reboot), because
  Android Auto's `dspload on` links only over the stock image. So with both installed, each CarPlay session starts
  with a DSP reboot; with CarPlay alone the link stays for the whole boot, as before.
- **Steering-wheel keys.** CarPlay hooks its keys when a session starts and gives them back when it ends; Android
  Auto hooks the skip keys and the voice key at its first Connect of a boot and keeps them. A CarPlay session that
  finds Android Auto's hook goes in front of it: what CarPlay does not take goes on to Android Auto's hook (which
  gives it to the CIC), and at the end of the session the key goes back to Android Auto's hook. For the voice key
  CarPlay needs the CIC's own handler, which it remembers in `/mnt/hbdebug/cpl/ptt_stock.bin`: CPPlugin.so reads it
  when it is loaded at boot (before Android Auto's autoconnect can hook the key) and any session that finds it free
  writes it too.
- **Video and the stop file.** CarPlay has its own ring `/cpl_live` and stop file `/dev/shmem/cpl.live.stop`; Android
  Auto's `/cicaa_live` is only looked at. CarPlay does not start its `cicaalive` or relink the DSP while Android Auto's
  `cicaalive` reads `/cicaa_live`.

Known limitations (Android Auto itself does not check for CarPlay):

- Do not start Android Auto while a CarPlay session runs (e.g. wireless CarPlay and an Android phone plugged in):
  Android Auto would find CarPlay's DSP link and the video route in use. End the CarPlay session first (Disconnect, or
  the phone gone).
- If Android Auto's first Connect of a boot falls inside a CarPlay session, Android Auto has no steering-wheel keys
  until the next CIC reboot (it tries to hook them only once).
- The voice key goes to Siri while Android Auto's hook is in the entry only if the CIC's handler is remembered
  (normally from the boot itself, see above; `plugin.log`: `voice key: HmiMain's handler remembered`). If it is not,
  the voice key starts BMW voice control during CarPlay in that boot. The skip keys do not need this.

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
