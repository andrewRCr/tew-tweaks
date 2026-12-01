#!/usr/bin/env python3
# SPDX-License-Identifier: MIT

# run.py: build TEW_Tweaks and run every test
#
#   run.py <x86_64-w64-mingw32-clang++> [--image <EvilWithin memory image>] [--wine <wine>]
#
# checks that src/modkit/ is the copy its STAMP describes; builds dinput8.dll (build.py), patch_test.exe and
# load_test.exe into build/; runs the patch test (with --image, also against the real game's code) and the load test,
# which loads the built DLL from a folder of its own holding a test TEW_Tweaks.ini. the tests run under Wine when not
# on Windows (wine from PATH, or --wine; WINEPREFIX as set in the environment). exit status 0 if everything passes.

import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
CXXFLAGS = ['-std=c++20', '-fno-exceptions', '-fno-rtti', '-O2', '-Wall', '-Wextra', '-Wdocumentation', '-Werror', '-static']
TEST_INI = '[fov]\r\nfov=70\r\naim_fov=60\r\naim_distance=5\r\n[main]\r\nlog=1\r\n'


def modkit_copy_ok():
    """the copy in src/modkit/ hashes to its STAMP (each file's name and contents in name order, CRLF read as LF)"""
    folder = os.path.join(PROJECT, 'src', 'modkit')
    try:
        with open(os.path.join(folder, 'STAMP')) as f:
            m = re.search(r'^sha256 ([0-9a-f]{64})$', f.read(), re.M)
    except OSError:
        return False
    h = hashlib.sha256()
    for name in sorted(n for n in os.listdir(folder) if n != 'STAMP' and os.path.isfile(os.path.join(folder, n))):
        with open(os.path.join(folder, name), 'rb') as f:
            h.update(name.encode() + b'\0' + f.read().replace(b'\r\n', b'\n') + b'\0')
    return bool(m) and h.hexdigest() == m.group(1)


def windows_path(path):
    return path if os.name == 'nt' else 'Z:' + path.replace('/', '\\')


def main():
    args = sys.argv[1:]
    if not args:
        sys.exit('usage: run.py <x86_64-w64-mingw32-clang++> [--image <file>] [--wine <wine>]')
    cxx, args = args[0], args[1:]
    opts = {'--image': None, '--wine': 'wine'}
    while args:
        if args[0] in opts and len(args) > 1:
            opts[args[0]] = args[1]
            args = args[2:]
        else:
            sys.exit(f'unknown argument {args[0]}')
    wine = [] if os.name == 'nt' else [opts['--wine']]
    env = dict(os.environ, WINEDEBUG=os.environ.get('WINEDEBUG', '-all'))
    failed = []

    ok = modkit_copy_ok()
    print(f'{"ok  " if ok else "FAIL"}  src/modkit matches its STAMP', flush=True)
    if not ok:
        failed.append('modkit copy')

    out = os.path.join(PROJECT, 'build')
    subprocess.run([sys.executable, '-I', os.path.join(PROJECT, 'build.py'), cxx, out], check=True)
    for test in ('patch_test', 'load_test'):
        subprocess.run([cxx, *CXXFLAGS, '-o', os.path.join(out, test + '.exe'), os.path.join(HERE, test + '.cpp')],
                       check=True)

    cmd = [*wine, os.path.join(out, 'patch_test.exe')]
    if opts['--image']:
        cmd += ['--image', windows_path(os.path.abspath(opts['--image']))]
    if subprocess.run(cmd, env=env).returncode:
        failed.append('patch_test')

    with tempfile.TemporaryDirectory() as folder:
        shutil.copyfile(os.path.join(out, 'dinput8.dll'), os.path.join(folder, 'dinput8.dll'))
        with open(os.path.join(folder, 'TEW_Tweaks.ini'), 'w', newline='') as f:
            f.write(TEST_INI)
        load_env = dict(env, WINEDLLOVERRIDES='dinput8=n,b')
        if subprocess.run([*wine, os.path.join(out, 'load_test.exe'), windows_path(folder)], env=load_env).returncode:
            failed.append('load_test')

    print('all tests passed' if not failed else 'FAILED: ' + ', '.join(failed))
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
