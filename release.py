#!/usr/bin/env python3
# SPDX-License-Identifier: MIT

# release.py: build TEW_Tweaks' release zip
#
#   release.py <x86_64-w64-mingw32-clang++> <out dir> --loader <loader zip> [--image <memory image>] [--wine <wine>]
#   release.py <x86_64-w64-mingw32-clang++> <out dir> --loader <loader zip> --no-tests
#
# runs every test (tests/run.py, which builds TEW_Tweaks.asi into build/), or with --no-tests only builds it (build.py),
# as CI's release job does on Linux while its Windows job runs the tests. the loader zip is Ultimate ASI Loader's
# release asset named in LOADER_URL, downloaded beforehand. then checks before writing anything: that the DLL is the
# build tested in game (TESTED_DLL; llvm-mingw 20261117 UCRT builds the same source to the same bytes), that the loader
# zip and the dinput8.dll in it are the ones pinned, that THIRD-PARTY.md's notices match the toolchain's own copies and
# the loader's license word for word, and that the README names this version as the one tested. writes
# <out>/TEW_Tweaks_<version>.zip, which mirrors the game's folder: the loader as dinput8.dll, TEW_Tweaks.asi,
# TEW_Tweaks.ini, TEW_Tweaks_README.txt (the README as plain text, without its build section), TEW_Tweaks_LICENSE.txt,
# TEW_Tweaks_THIRD-PARTY.md and EXTRACT_TO_GAME_FOLDER.txt; and reads the zip back. standard library only.

import hashlib
import os
import re
import subprocess
import sys
import textwrap
import time
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
NAME = 'TEW_Tweaks'
TESTED_DLL = '850ee819377ace293aae3394b20eb0c7e90c71dd7b17155c0268c5d591c45194'  # 1.1, tested in game
# Ultimate ASI Loader, bundled as dinput8.dll: its release asset, the DLL in it, and its license (its repository's
# `license` at the release's tag), the text THIRD-PARTY.md's third notice must hold
LOADER_URL = ('https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/v10.1.2/'
              'Ultimate-ASI-Loader-NoPDB_x64.zip')
LOADER_ZIP = 'b0ba9ddb919ea41f206c3acfbb016264bfecbb4a1683a8c3529ce02eec330c9f'
LOADER_DLL = 'f85af01776718fada6c3fb555b47d85239c3e81e0221f4af479983e5afa85776'
LOADER_LICENSE = 'ceca73c504e39084b0b80d2a437aea9988313d1915418d3c629c3e4a8313f5a1'
EXTRACT_NOTE = b"Extract everything here into The Evil Within's folder, beside EvilWithin.exe.\r\n"
RUNTIME_NOTICE = os.path.join('x86_64-w64-mingw32', 'share', 'mingw32', 'COPYING.MinGW-w64-runtime.txt')
LEGACY_LLVM = '==============================================================================\nLegacy LLVM License'
WIDTH = 100


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def read(*parts, mode='r'):
    with open(os.path.join(*parts), mode, **({} if 'b' in mode else {'encoding': 'utf-8', 'newline': ''})) as f:
        return f.read()


def version():
    m = re.search(r'^#define VERSION "([0-9.]+)"$', read(HERE, 'src', 'main.cpp'), re.M)
    if not m:
        sys.exit('src/main.cpp holds no VERSION')
    return m.group(1)


def notices_problem(toolchain):
    """what is wrong with THIRD-PARTY.md's notices against the toolchain's copies, or None"""
    blocks = re.findall(r'```text\n(.*?)```', read(HERE, 'THIRD-PARTY.md'), re.S)
    try:
        runtime = read(toolchain, RUNTIME_NOTICE)
        llvm = read(toolchain, 'LICENSE.TXT')
    except OSError as e:
        return f'the toolchain has no {e.filename}'
    if len(blocks) != 3:
        return f'THIRD-PARTY.md has {len(blocks)} notices, not 3'
    if blocks[0] != runtime:
        return f'the MinGW-w64 runtime notice differs from the toolchain\'s {RUNTIME_NOTICE}'
    if not blocks[1].startswith(LEGACY_LLVM) or blocks[1] not in llvm:
        return 'the LLVM notice is not the legacy section of the toolchain\'s LICENSE.TXT'
    if sha256(blocks[2].encode()) != LOADER_LICENSE:
        return 'the third notice is not Ultimate ASI Loader\'s license as pinned'
    return None


def loader(path):
    """the loader's dinput8.dll from its release zip, and what is wrong with either, or None"""
    try:
        data = read(path, mode='rb')
    except OSError as e:
        return None, f'no loader zip: {e}'
    if sha256(data) != LOADER_ZIP:
        return None, f'the loader zip is {sha256(data)[:16]}..., not the one pinned ({LOADER_ZIP[:16]}...)'
    with zipfile.ZipFile(path) as z:
        if z.namelist() != ['dinput8.dll']:
            return None, f'the loader zip holds {z.namelist()}, not dinput8.dll alone'
        dll = z.read('dinput8.dll')
    if sha256(dll) != LOADER_DLL:
        return None, f'the loader\'s dinput8.dll is {sha256(dll)[:16]}..., not the one pinned ({LOADER_DLL[:16]}...)'
    return dll, None


def inline(text):
    """markdown inline marks as plain text"""
    text = re.sub(r'\[([^]]+)\]\(([^)]+)\)', r'\1 (\2)', text)
    return text.replace('**', '').replace('`', '')


def readme_txt(md):
    """the README as plain text with CRLF lines: headings underlined, the settings table as a list, no build section"""
    md = md.split('\n## Build\n')[0].strip('\n')
    out = []
    for block in md.split('\n\n'):
        lines = block.split('\n')
        if lines[0].startswith('#'):
            title = lines[0].lstrip('#').strip()
            out += [title, ('=' if lines[0].startswith('# ') else '-') * len(title)]
        elif lines[0].startswith('|'):
            for line in lines[2:]:  # past the header and its rule
                name, default, unmodded, what = (inline(c.strip()) for c in line.strip('|').split('|'))
                head = f'- {name} (default {default}' + (f', unmodded {unmodded})' if unmodded else ')')
                out += textwrap.wrap(f'{head}: {what}', WIDTH, subsequent_indent='  ', break_on_hyphens=False)
        else:
            items = []  # a paragraph, or a list's items, each joined from its lines
            for line in lines:
                if line.startswith('- ') or not items:
                    items.append(line.strip())
                else:
                    items[-1] += ' ' + line.strip()
            for item in items:
                indent = '  ' if item.startswith('- ') else ''
                out += textwrap.wrap(inline(item), WIDTH, subsequent_indent=indent, break_on_hyphens=False)
        out.append('')
    return '\r\n'.join(out).encode('utf-8')


def main():
    args = sys.argv[1:]
    if len(args) < 4 or '--loader' not in args[2:-1]:
        sys.exit('usage: release.py <x86_64-w64-mingw32-clang++> <out dir> --loader <loader zip> '
                 '[--image <file>] [--wine <wine>] | --no-tests')
    cxx, out, rest = args[0], args[1], args[2:]
    at = rest.index('--loader')
    loader_zip = rest[at + 1]
    del rest[at:at + 2]
    ver = version()
    toolchain = os.path.dirname(os.path.dirname(os.path.abspath(cxx)))

    if rest == ['--no-tests']:
        if subprocess.run([sys.executable, '-I', os.path.join(HERE, 'build.py'), cxx,
                           os.path.join(HERE, 'build')]).returncode:
            sys.exit('the build failed; nothing written')
    elif '--no-tests' in rest:
        sys.exit('--no-tests takes no other options')
    elif subprocess.run([sys.executable, '-I', os.path.join(HERE, 'tests', 'run.py'), cxx, *rest]).returncode:
        sys.exit('the tests failed; nothing written')

    dll = read(HERE, 'build', 'TEW_Tweaks.asi', mode='rb')
    ini = read(HERE, 'TEW_Tweaks.ini', mode='rb')
    problems = []
    if sha256(dll) != TESTED_DLL:
        problems.append(f'TEW_Tweaks.asi is {sha256(dll)[:16]}..., not the build tested in game ({TESTED_DLL[:16]}...)')
    loader_dll, problem = loader(loader_zip)
    if problem:
        problems.append(problem)
    if read(HERE, 'build', 'TEW_Tweaks.ini', mode='rb') != ini:
        problems.append('build/TEW_Tweaks.ini differs from the shipped TEW_Tweaks.ini')
    problem = notices_problem(toolchain)
    if problem:
        problems.append(problem)
    md = read(HERE, 'README.md')
    if not re.search(rf'^## Tested\n\nVersion {re.escape(ver)} was tested', md, re.M):
        problems.append(f'the README\'s Tested section doesn\'t name version {ver}')
    if problems:
        sys.exit('nothing written:\n  ' + '\n  '.join(problems))

    members = {
        'dinput8.dll': loader_dll,
        f'{NAME}.asi': dll,
        f'{NAME}.ini': ini,
        f'{NAME}_README.txt': readme_txt(md),
        f'{NAME}_LICENSE.txt': read(HERE, 'LICENSE', mode='rb'),
        f'{NAME}_THIRD-PARTY.md': read(HERE, 'THIRD-PARTY.md', mode='rb'),
        'EXTRACT_TO_GAME_FOLDER.txt': EXTRACT_NOTE,
    }
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, f'{NAME}_{ver}.zip')
    when = time.localtime()[:6]
    with zipfile.ZipFile(path + '.part', 'w', zipfile.ZIP_DEFLATED) as z:
        for name, data in members.items():
            info = zipfile.ZipInfo(name, when)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, data)
    with zipfile.ZipFile(path + '.part') as z:
        if z.testzip() is not None or sorted(z.namelist()) != sorted(members):
            sys.exit('the zip read back wrong; nothing written')
        for name, data in members.items():
            if z.read(name) != data:
                sys.exit(f'{name} read back wrong; nothing written')
    os.replace(path + '.part', path)
    print(f'{path}: sha256 {sha256(read(path, mode="rb"))}')
    for name, data in members.items():
        print(f'  {name}  {len(data)} bytes  {sha256(data)[:16]}...')


if __name__ == '__main__':
    main()
