#!/usr/bin/env python3
# SPDX-License-Identifier: MIT

# build.py: build TEW_Tweaks
#
#   build.py <x86_64-w64-mingw32-clang++> [out dir]
#
# the compiler is llvm-mingw's (UCRT). out (default build/): dinput8.dll, built from src/*.cpp in name order
# (arc-modkit's copy in src/arc-modkit/) with no PE timestamp, so the same compiler gives the same bytes, and
# TEW_Tweaks.ini. prints each file's sha256 and the DLL's imports and exports, read back from the written file.

import hashlib
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CXXFLAGS = ['-std=c++20', '-fno-exceptions', '-fno-rtti', '-O2', '-Wall', '-Wextra', '-Wdocumentation', '-Werror']
FLAGS = [*CXXFLAGS, '-shared', '-s', '-static', '-Wl,--no-insert-timestamp']


def sha256(path):
    with open(path, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()


def main():
    if len(sys.argv) < 2:
        sys.exit('usage: build.py <x86_64-w64-mingw32-clang++> [out dir]')
    cc = sys.argv[1]
    out = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 else os.path.join(HERE, 'build')
    os.makedirs(out, exist_ok=True)
    dll = os.path.join(out, 'dinput8.dll')
    src = os.path.join(HERE, 'src')
    sources = [os.path.join(src, f) for f in sorted(os.listdir(src)) if f.endswith('.cpp')]
    subprocess.run([cc, *FLAGS, '-o', dll, *sources], check=True)
    ini = os.path.join(out, 'TEW_Tweaks.ini')
    shutil.copyfile(os.path.join(HERE, 'TEW_Tweaks.ini'), ini)
    objdump = os.path.join(os.path.dirname(cc), 'llvm-objdump')
    if os.path.exists(objdump):
        p = subprocess.run([objdump, '-p', dll], check=True, capture_output=True, text=True).stdout
        dlls = [ln.split(':', 1)[1].strip() for ln in p.splitlines() if 'DLL Name:' in ln]
        exports = [ln.split()[-1] for ln in p.split('Export Table:')[-1].splitlines() if ln.strip().startswith('1 ')]
        print('imports:', ', '.join(dlls))
        print('exports:', ', '.join(exports))
    for f in (dll, ini):
        print(f'{sha256(f)}  {os.path.basename(f)} ({os.path.getsize(f)} bytes)')


if __name__ == '__main__':
    main()
