#!/usr/bin/env python3
"""Build the universal install stick (Android Auto + CarPlay) for the BMW CIC HIGH.

The stick's installer (uni/installer/copie_scr.plain.sh) and its helper (UNI/unish, uni/src/unish.c)
never change with the packages: the user extracts the AA release zip (AAPlugin-<ver>-usb.zip) into
PKG/AA and the CarPlay release zip (cic_cpl-<ver>.zip) into PKG/CPL, unmodified. See uni/README.md.

Uses the toolchain of aa/tools/build.py (only ntosh-gcc-3.3.5 and ntosh-strip of QNX Momentics 6.3)
and aa/'s encoder for copie_scr.sh (aa/tools/encdec_sh.py).

Requirements:
  * QNX_HOST   default C:/QNX630/host/win32/x86
    QNX_TARGET default C:/QNX630/target/qnx6
  * Python 3.8+

Usage:  python3 uni/tools/build.py [--out DIR]    (DIR defaults to uni/out)
Result: DIR/usb/                       copy its contents to the root of a FAT32 USB stick:
          copie_scr.sh                 encoded universal installer
          UNI/unish                    its helper (decodes and adapts each package's copie_scr.sh)
          PKG/AA/README.txt            extract the AA release zip here
          PKG/CPL/README.txt           extract the CarPlay release zip here
          UNI-INSTALL.txt              short instructions
          UNI-LICENSE.md, UNI-NOTICE.md
        DIR/cic_universal-stick.zip    the same as a zip
"""
import argparse
import os
import shutil
import subprocess
import sys
import time
import zipfile
from pathlib import Path

sys.dont_write_bytecode = True   # importing aa/'s encdec_sh leaves no __pycache__
ROOT = Path(__file__).resolve().parents[1]
REPO = ROOT.parent
AA = REPO / 'aa'
sys.path.insert(0, str(AA / 'tools'))
from encdec_sh import transform  # noqa: E402

def uni_version():
    """YYYY.M.D of the last commit touching uni/ (today's date when git or the history is not there)."""
    try:
        r = subprocess.run(['git', 'log', '-1', '--format=%cs', '--', '.'], cwd=ROOT,
                           capture_output=True, text=True, timeout=30)
        y, m, d = (int(x) for x in r.stdout.strip().split('-'))
    except (OSError, ValueError, subprocess.SubprocessError):
        t = time.localtime()
        y, m, d = t.tm_year, t.tm_mon, t.tm_mday
    return f'{y}.{m}.{d}'


UNI_VERSION = uni_version()

PKG_README = {
    'AA': ('Android Auto package (AAPlugin)\r\n'
           'Extract the AA release zip (AAPlugin-<version>-usb.zip) here, unmodified, so that\r\n'
           'PKG/AA/copie_scr.sh and PKG/AA/AAP/ exist. To update: delete everything in this\r\n'
           'folder except this file, then extract the new zip.\r\n'
           'Your certificate (AAHU.CRT + AAHU.KEY) and AA settings (geom.txt, ... or AASET/)\r\n'
           'go to the stick root, not here.\r\n'),
    'CPL': ('CarPlay package (CPPlugin)\r\n'
            'Extract the CarPlay release zip (cic_cpl-<version>.zip) here, unmodified, so that\r\n'
            'PKG/CPL/copie_scr.sh and PKG/CPL/CPL/ exist. To update: delete everything in this\r\n'
            'folder except this file, then extract the new zip.\r\n'
            'Your MFi identity (MFI/) and settings (CPLSET/) go to the stick root, not here.\r\n'
            'Never put the CarPlay recovery zip or the AA uninstaller here (they are refused anyway).\r\n'),
}

INSTALL_TXT = (
    f'Universal install stick {UNI_VERSION} - Android Auto + CarPlay for BMW CIC HIGH\r\n'
    '\r\n'
    '1. Extract this zip to the root of a FAT32 USB stick.\r\n'
    '2. Extract the Android Auto release zip into PKG/AA and the CarPlay release zip into\r\n'
    '   PKG/CPL (unmodified; either may be left out).\r\n'
    '3. Your own files go to the stick root: AAHU.CRT + AAHU.KEY (AA certificate), MFI/\r\n'
    '   (CarPlay MFi identity), AA settings (geom.txt, keymap.txt, ... or any file in AASET/),\r\n'
    '   CarPlay settings in CPLSET/ (made from the package the first time if missing).\r\n'
    '   An AA setting missing from the stick is removed from the CIC (as with the AA stick).\r\n'
    '4. Plug the stick in (see the README for when the CIC runs it). The CIC restarts once\r\n'
    '   if anything was installed. Report: UNIINSTALL.TXT.\r\n'
    'To update a package: empty PKG/AA or PKG/CPL (keep README.txt) and extract the new zip.\r\n'
    'Details: uni/README.md in the source repository.\r\n')


def exe(name):
    return name + '.exe' if os.name == 'nt' else name


class Tool:
    def __init__(self):
        self.host = Path(os.environ.get('QNX_HOST', 'C:/QNX630/host/win32/x86'))
        self.target = Path(os.environ.get('QNX_TARGET', 'C:/QNX630/target/qnx6'))
        self.bin = self.host / 'usr/bin'
        if not (self.bin / exe('ntosh-gcc-3.3.5')).exists():
            raise SystemExit(f'QNX SH toolchain not found in {self.bin} (set QNX_HOST)')
        self.env = os.environ.copy()
        self.env.update(QNX_HOST=str(self.host), QNX_TARGET=str(self.target))
        self.env['PATH'] = str(self.bin) + os.pathsep + self.env['PATH']

    def run(self, tool, args):
        cmd = [str(self.bin / exe(tool))] + [str(a) for a in args]
        for _ in range(10):  # the old cygwin toolchain fails transiently on fork
            r = subprocess.run(cmd, env=self.env, capture_output=True, text=True)
            if r.returncode == 0:
                if r.stderr.strip():
                    print(r.stderr.rstrip())
                return r.stdout + r.stderr
            if not any(k in r.stderr for k in ('fork', 'heap allocated', 'died')):
                break
            time.sleep(0.3)
        raise SystemExit(f'FAILED: {" ".join(cmd)}\n{r.stdout}{r.stderr}')


def build_unish(t, b):
    o = b / 'unish.o'
    t.run('ntosh-gcc-3.3.5', ['-m4', '-ml', '-std=c99', '-D_QNX_SOURCE', '-Os', '-Wall',
                              '-c', ROOT / 'src/unish.c', '-o', o])
    out = b / 'unish'
    t.run('ntosh-gcc-3.3.5', ['-m4', '-ml', o, '-o', out])
    t.run('ntosh-strip', [out])
    return out


def installer():
    """The plain wrapper as the CIC gets it: LF only, version filled in, checked."""
    plain = (ROOT / 'installer/copie_scr.plain.sh').read_text(encoding='utf-8')
    plain = plain.replace('\r\n', '\n').replace('@VERSION@', UNI_VERSION)
    if not plain.startswith('#!/bin/ksh\n'):
        raise SystemExit('installer/copie_scr.plain.sh must start with #!/bin/ksh')
    if '\r' in plain or '@VERSION@' in plain:
        raise SystemExit('installer/copie_scr.plain.sh: stray CR or @VERSION@')
    data = plain.encode('ascii')   # the CIC's ksh gets plain ASCII only
    enc = transform(data)
    assert transform(enc) == data
    return plain, enc


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', default=str(ROOT / 'out'))
    args = ap.parse_args()
    out = Path(args.out)
    b = out / 'build'
    b.mkdir(parents=True, exist_ok=True)
    plain, enc = installer()
    t = Tool()
    print('== universal stick', UNI_VERSION)
    unish = build_unish(t, b)

    usb = out / 'usb'
    if usb.exists():
        shutil.rmtree(usb)
    (usb / 'UNI').mkdir(parents=True)
    (usb / 'copie_scr.sh').write_bytes(enc)
    (out / 'copie_scr.plain.sh').write_text(plain, newline='\n')   # for reading; the stick gets the encoded one
    shutil.copyfile(unish, usb / 'UNI/unish')
    for slot, text in PKG_README.items():
        (usb / 'PKG' / slot).mkdir(parents=True)
        (usb / 'PKG' / slot / 'README.txt').write_bytes(text.encode('ascii'))
    (usb / 'UNI-INSTALL.txt').write_bytes(INSTALL_TXT.encode('ascii'))
    shutil.copyfile(ROOT / 'LICENSE.md', usb / 'UNI-LICENSE.md')
    shutil.copyfile(ROOT / 'NOTICE.md', usb / 'UNI-NOTICE.md')

    rel = out / 'cic_universal-stick.zip'
    with zipfile.ZipFile(rel, 'w', zipfile.ZIP_DEFLATED) as z:
        for f in sorted(usb.rglob('*')):
            if f.is_file():
                z.write(f, f.relative_to(usb).as_posix())
    print(f'== stick: {usb}')
    for f in sorted(usb.rglob('*')):
        if f.is_file():
            print(f'  {f.relative_to(usb).as_posix():28s} {f.stat().st_size:9d}')
    print(f'zip: {rel}')
    print('Extract the AA release zip into PKG/AA and the CarPlay release zip into PKG/CPL.')


if __name__ == '__main__':
    main()
