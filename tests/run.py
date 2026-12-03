#!/usr/bin/env python3
# SPDX-License-Identifier: MIT

# run.py: build TEW_Tweaks and run every test
#
#   run.py <x86_64-w64-mingw32-clang++> [--image <EvilWithin memory image>] [--wine <wine>]
#
# checks that src/arc-modkit/ is the copy its STAMP describes; builds TEW_Tweaks.asi (build.py), a test program for each
# tests/core/<name>_test.cpp and tests/features/<name>_test.cpp, and load_test.exe, into build/; runs each test (with
# --image, the game test also checks the real game's code) and the load test, which loads the built DLL from a folder of
# its own holding a test TEW_Tweaks.ini: once as TEW_Tweaks.asi, as the ASI loader loads it, and once renamed
# dinput8.dll, as the game loads it without one. the tests run under Wine when not on Windows (wine from PATH, or
# --wine; WINEPREFIX as set in the environment). exit status 0 if everything passes.
#
# a test compiles in the sources it names (#include "features/<name>.cpp"), so its cases reach their state; the other
# sources, main.cpp aside, are linked in as built once for the tests.

import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
SRC = os.path.join(PROJECT, 'src')
CXXFLAGS = ['-std=c++20', '-fno-exceptions', '-fno-rtti', '-O2', '-Wall', '-Wextra', '-Wdocumentation', '-Werror',
            '-I', SRC]
TEST_INI = '[fov]\r\nfov=70\r\naim_fov=60\r\naim_distance=5\r\n[main]\r\nlog=1\r\n'


def modkit_copy_ok():
    """the copy in src/arc-modkit/ hashes to its STAMP (each file's name and contents in name order, CRLF read as LF)"""
    folder = os.path.join(SRC, 'arc-modkit')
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


def ini_defaults_match():
    """each setting in the shipped TEW_Tweaks.ini states its default on the line above it, and that default is both the
    value shipped and the one settings.h gives a missing line; every setting in settings.h is in the ini"""
    with open(os.path.join(SRC, 'core', 'settings.h')) as f:
        header = f.read()
    names = {(m.group(1), m.group(2)): re.findall(r'"([^"]*)"', m.group(3))
             for m in re.finditer(r"/// \[(\w+)\] (\w+)'s names.*\n.*\{([^}]*)\}", header)}
    code = {}
    for m in re.finditer(r'^\s+(float|int|bool) \w+ = ([^;]+);\s+///< \[(\w+)\] (\w+)\b', header, re.M):
        kind, init, key = m.group(1), m.group(2), (m.group(3), m.group(4))
        if kind == 'bool':
            code[key] = '1' if init == 'true' else '0'
        elif key in names:
            code[key] = names[key][int(init)]
        else:
            code[key] = f'{float(init.rstrip("f")):g}'
    stated, shipped, section, prev = {}, {}, None, ''
    with open(os.path.join(PROJECT, 'TEW_Tweaks.ini')) as f:
        for line in f.read().splitlines():
            if line.startswith('['):
                section = line.strip('[]')
            elif line and not line.startswith(';'):
                key, value = line.split('=', 1)
                m = re.match(r'; Default: (\S+) \| ', prev)
                stated[(section, key)] = m.group(1) if m else None
                shipped[(section, key)] = value
            prev = line
    ok = True
    for key in sorted(set(code) | set(shipped)):
        got = (stated.get(key), shipped.get(key), code.get(key))
        if None in got or len(set(got)) != 1:
            print(f'      [{key[0]}] {key[1]}: stated {got[0]}, shipped {got[1]}, settings.h {got[2]}')
            ok = False
    return ok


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
    print(f'{"ok  " if ok else "FAIL"}  src/arc-modkit matches its STAMP', flush=True)
    if not ok:
        failed.append('modkit copy')

    ok = ini_defaults_match()
    print(f'{"ok  " if ok else "FAIL"}  TEW_Tweaks.ini states each default, as shipped and as settings.h has it',
          flush=True)
    if not ok:
        failed.append('ini defaults')

    out = os.path.join(PROJECT, 'build')
    subprocess.run([sys.executable, '-I', os.path.join(PROJECT, 'build.py'), cxx, out], check=True)
    objects = os.path.join(out, 'tests')
    os.makedirs(objects, exist_ok=True)
    sources = {}
    for folder in ('core', 'features'):
        for f in sorted(os.listdir(os.path.join(SRC, folder))):
            if f.endswith('.cpp'):
                sources[f'{folder}/{f}'] = os.path.join(objects, f[:-4] + '.o')
                subprocess.run([cxx, *CXXFLAGS, '-c', '-o', sources[f'{folder}/{f}'], os.path.join(SRC, folder, f)],
                               check=True)
    tests = [f'{folder}/{f[:-4]}' for folder in ('core', 'features')
             for f in sorted(os.listdir(os.path.join(HERE, folder))) if f.endswith('_test.cpp')]
    for test in tests:
        path = os.path.join(HERE, test + '.cpp')
        with open(path) as f:
            compiled_in = set(re.findall(r'^#include "((?:core|features)/\w+\.cpp)"', f.read(), re.M))
        linked = [o for src, o in sources.items() if src not in compiled_in]
        exe = os.path.join(objects, os.path.basename(test) + '.exe')
        subprocess.run([cxx, *CXXFLAGS, '-static', '-o', exe, path, *linked], check=True)
        cmd = [*wine, exe]
        if opts['--image']:
            cmd += ['--image', windows_path(os.path.abspath(opts['--image']))]
        print(f'== {test}', flush=True)
        if subprocess.run(cmd, env=env).returncode:
            failed.append(test)

    subprocess.run([cxx, *CXXFLAGS, '-static', '-o', os.path.join(out, 'load_test.exe'),
                    os.path.join(HERE, 'load_test.cpp')], check=True)

    for name in ('TEW_Tweaks.asi', 'dinput8.dll'):
        with tempfile.TemporaryDirectory() as folder:
            shutil.copyfile(os.path.join(out, 'TEW_Tweaks.asi'), os.path.join(folder, name))
            with open(os.path.join(folder, 'TEW_Tweaks.ini'), 'w', newline='') as f:
                f.write(TEST_INI)
            load_env = dict(env, WINEDLLOVERRIDES='dinput8=n,b') if name == 'dinput8.dll' else env
            print(f'== load_test as {name}', flush=True)
            if subprocess.run([*wine, os.path.join(out, 'load_test.exe'), windows_path(folder), name],
                              env=load_env).returncode:
                failed.append(f'load_test as {name}')

    print('all tests passed' if not failed else 'FAILED: ' + ', '.join(failed))
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
