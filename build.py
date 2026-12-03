#!/usr/bin/env python3
# SPDX-License-Identifier: MIT

# build.py: build TEW_Tweaks
#
#   build.py <x86_64-w64-mingw32-clang++> [out dir]
#
# the compiler is llvm-mingw's (UCRT). out (default build/): TEW_Tweaks.asi, the DLL, built from every .cpp under src/
# with no PE timestamp, so the same compiler gives the same bytes, and TEW_Tweaks.ini. prints each file's sha256 and
# the DLL's imports and exports, read back from the written file.
#
# the sources are listed sorted by file name, not path: the order decides the functions' order in the DLL, so a file
# moved between src/'s folders leaves the bytes unchanged. two sources with one name would make that order unclear,
# so the build stops. includes name a file's path from src/ (-I src).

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


def cpp_files(src):
    """every .cpp under src, sorted by file name"""
    found = {}
    for folder, _, files in os.walk(src):
        for f in files:
            if f.endswith('.cpp'):
                if f in found:
                    sys.exit(f'two sources named {f}: {found[f]} and {os.path.join(folder, f)}')
                found[f] = os.path.join(folder, f)
    return [found[f] for f in sorted(found)]


def main():
    if len(sys.argv) < 2:
        sys.exit('usage: build.py <x86_64-w64-mingw32-clang++> [out dir]')
    cc = sys.argv[1]
    out = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 else os.path.join(HERE, 'build')
    os.makedirs(out, exist_ok=True)
    dll = os.path.join(out, 'TEW_Tweaks.asi')
    sources = cpp_files(os.path.join(HERE, 'src'))
    subprocess.run([cc, *FLAGS, '-I', os.path.join(HERE, 'src'), '-o', dll, *sources], check=True)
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
