#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the XP Start panel, shortcuts, Run and search on an APFS clone."""
import argparse
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
from unittest.mock import patch

from host_window_lists import tops
from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import run_desktop
from test_neoxp_explorer import start_item
from test_neoxp_launch import EXPLORER


def make_fixture(drive):
    # Retain the XP Shell Link's item list, LinkInfo and ExtraData, changing
    # only the two counted strings. The file exists only in the working folder.
    folder = drive / 'Fixture'
    folder.mkdir()
    nested = folder / 'Nested'
    nested.mkdir()
    (nested / 'Launch Search Test.txt').write_bytes(b'XP start fixture\r\n')
    programs = drive / 'Documents and Settings/Administrator/Start Menu/Programs'
    original = (programs / 'Accessories/Notepad.lnk').read_bytes()
    flags = struct.unpack_from('<I', original, 20)[0]
    if not flags & 128 or original[:4] != b'L\0\0\0':
        raise AssertionError('Expected a Unicode XP Notepad link')
    pos = 76
    if flags & 1:
        pos += 2 + struct.unpack_from('<H', original, pos)[0]
    if flags & 2:
        pos += struct.unpack_from('<I', original, pos)[0]
    link = bytearray(original[:pos])
    struct.pack_into('<I', link, 20, flags | 0x30)
    values = {16: r'C:\Fixture\Nested', 32: '"Launch Search Test.txt"'}
    for bit in (4, 8, 16, 32, 64):
        begin = pos
        if flags & bit:
            pos += 2 + 2 * struct.unpack_from('<H', original, pos)[0]
        if bit in values:
            link += struct.pack('<H', len(values[bit])) + values[bit].encode('utf-16le')
        else:
            link += original[begin:pos]
    link += original[pos:]
    for target in (drive / 'Launch Demo.lnk', programs / 'Z XP Test.lnk'):
        with target.open('xb') as out:
            out.write(link)


def foreground(frame, klass, title=None):
    visible = [w for w in frame['windows'] if w['visible']]
    targets = [w for w in visible if w['class'] == klass and (title is None or w['title'] == title)]
    if len(targets) != 1 or targets[0]['id'] != frame['foreground']:
        raise AssertionError(f'Expected one foreground {title or klass}')
    if any(w['class'] in ('DV2ControlHost', 'BaseBar') for w in visible):
        raise AssertionError('A Start menu was left open')
    if sum(w['class'] == 'Shell_TrayWnd' for w in visible) != 1:
        raise AssertionError('Expected one taskbar')


def process(log, program):
    if log.lower().count(f'createprocess application="{program.lower()}"') != 1:
        raise AssertionError('Expected one launch of ' + program)


def check_document(log, frame, *, link):
    foreground(frame, 'Notepad', 'Launch Search Test.txt - Notepad')
    process(log, r'C:\WINDOWS\system32\notepad.exe')
    argument = '"Launch Search Test.txt"' if link else r'C:\Fixture\Nested\Launch Search Test.txt'
    if not any('CreateProcess application=' in line and argument in line for line in log.splitlines()):
        raise AssertionError('The shell lost the document argument')
    if 'class=Edit title=XP start fixture' not in log:
        raise AssertionError('Notepad did not read the expected document')


def check(host, machine):
    def run(*steps, start=True):
        script = ['0:wait=Shell_TrayWnd']
        if start:
            script += ['2.5:click=22,752', '2.8:wait=DV2ControlHost|Start Menu']
        log = run_desktop(host, machine, [*script, *steps], ('--desktop', '1024x768', '--exe', EXPLORER))
        if ('registry starts from XP SYSTEM and SOFTWARE' not in log or
                re.search(r'exception [0-9a-f]{8}|unimplemented api |NEO98 HOST failed|'
                          r'dll mapped c:\\windows\\system\\|\\command\\start.exe', log, re.I)):
            raise AssertionError('XP shell encountered a guest failure or compatibility module')
        return log, tops(log)

    log, (calc,) = run('3.8:key=27', '4.1:key=24', '4.5:key=0d', '6:tops=1', '6.6:menu=quit')
    foreground(calc, 'SciCalc', 'Calculator')
    process(log, r'C:\WINDOWS\system32\calc.exe')
    log, (pinball,) = run(f'3.8:click={start_item("Pinball")}', '6.8:tops=1', '7.4:menu=quit')
    foreground(pinball, '1c7c22a0-9576-11ce-bf80-444553540000')
    process(log, r'C:\Program Files\Windows NT\Pinball\PINBALL.EXE')
    print('PASS keyboard activation and Pinball pin', flush=True)

    log, (notice, retry, note) = run('2.6:keydown=5b', '2.7:key=52', '2.8:keyup=5b',
        '4:type=mspaint', '4.5:key=0d', '6:tops=2', '6.4:key=0d', '7.1:tops=1',
        r'7.5:type="C:\Launch Demo.lnk"', '8:key=0d', '10.5:tops=2', '11:menu=quit', start=False)
    foreground(notice, '#32770', 'mspaint')
    foreground(retry, '#32770', 'Run')
    if 'The request is not supported.' not in log or 'mspaint.exe" command=' in log.lower():
        raise AssertionError('Unsupported launch was not declined through the Run dialog')
    check_document(log, note, link=True)
    print('PASS Win+R, unsupported application and retry with a quoted shortcut', flush=True)

    log, (prompt, calc, done) = run('3.8:key=52', '4.9:tops=1', '5.2:type=calc',
        '5.8:key=0d', '7.6:tops=1', '8.1:close=Calculator', '9.3:tops=1', '10:menu=quit')
    foreground(prompt, '#32770', 'Run')
    foreground(calc, 'SciCalc', 'Calculator')
    foreground(done, 'Progman')
    process(log, r'C:\WINDOWS\system32\calc.exe')
    if 'class=#32770 title=Shortcut' in log:
        raise AssertionError('The Run mnemonic opened the create shortcut prompt')
    print('PASS Start R, Run, single launch and desktop focus', flush=True)

    log, (menu, note) = run('3.8:click=96,678', '4.7:tops=2', '5:key=5a', '7.6:tops=2', '8.2:menu=quit')
    if not any(w['visible'] and w['class'] == 'BaseBar' for w in menu['windows']):
        raise AssertionError('Missing Programs menu')
    check_document(log, note, link=True)
    print('PASS per-user Programs, Shell Link arguments and working directory', flush=True)

    # The earlier shortcut launch already made a matching Recent .lnk.
    # Include the extension to select just the underlying text document.
    log, (search, found, note) = run(f'3.8:click={start_item("Search")}', '4.7:tops=2', '5:type=Launch Search Test.txt',
        '5.6:key=0d', '8:tops=2', '8.8:button=Open', '10.8:tops=2', '11.5:menu=quit')
    for frame in (search, found):
        foreground(frame, '#32770', 'Search Results')
    if 'class=Static title=1 item found.' not in log:
        raise AssertionError('Search did not find the nested test file')
    check_document(log, note, link=False)
    print('PASS Search, file contents and XP text association', flush=True)

    recent = machine / 'C/Documents and Settings/Administrator/Recent'
    link = recent / 'Launch Search Test.lnk'
    if not link.is_file() or link.read_bytes()[:4] != b'L\0\0\0':
        raise AssertionError('XP did not record the opened document as a Shell Link')
    # Check the persisted MRU using Explorer after a cold restart. A menu
    # containing only the disabled Empty entry cannot reopen the document.
    log, (history, note) = run(f'3.8:move={start_item("Recent Documents")}', '4.9:tops=2',
        '5.7:click=418,388', '8:tops=2', '8.9:menu=quit')
    if len([w for w in history['windows'] if w['visible'] and w['class'] == 'BaseBar']) != 1:
        raise AssertionError('Missing Recent Documents menu')
    check_document(log, note, link=False)
    if len(list(recent.glob('Launch Search Test*.lnk'))) != 1:
        raise AssertionError('Reopening a recent item duplicated its shortcut')
    print('PASS Recent Documents, XP shortcut persistence and reopening', flush=True)

    log, (help_page, taskbar, closed) = run(f'3.8:click={start_item("Help and Support")}', '4.7:tops=2',
        '5:key=28', '5.4:key=28', '6.4:tops=2', '7:key=1b', '7.7:tops=1', '8.2:menu=quit')
    for frame in (help_page, taskbar):
        foreground(frame, '#32770', 'Help and Support - Windows XP Tour')
    foreground(closed, 'Progman')
    if any('class=Static title=' + name not in log for name in ('The Windows Desktop', 'Taskbar')):
        raise AssertionError('Could not browse installed XP Tour lessons')
    print('PASS Help, local XP Tour topics, Escape and desktop focus', flush=True)

    for title in ('Printers and Faxes', 'Control Panel'):
        log, (cabinet, closed) = run(f'3.8:click={start_item(title)}', '6.8:tops=2', '7.3:keydown=12',
            '7.4:key=73', '7.5:keyup=12', '8.7:tops=1', '9.2:menu=quit')
        foreground(cabinet, 'CabinetWClass', title)
        foreground(closed, 'Progman')
        process(log, EXPLORER)
        if any(w['visible'] and w['class'] == 'CabinetWClass' for w in closed['windows']):
            raise AssertionError('Cabinet remained open after Alt+F4')
        print('PASS', title, 'and return to desktop', flush=True)


def check_classic(host, machine):
    # Classic uses SHELL32's Start Menu COM class, separate from DV2ControlHost.
    steps = ['0:wait=Shell_TrayWnd', '2.7:click=22,752', '3.8:tops=2', '4.1:key=52',
             '5.3:tops=2', '5.5:key=1b', '5.9:keydown=5b', '6.1:keyup=5b', '7.4:tops=2',
             '7.8:key=52', '9:tops=2', '9.2:key=1b', '10.1:tops=2', '10.6:menu=quit']
    log = run_desktop(host, machine, steps, ('--desktop', '1024x768', '--exe', EXPLORER), classic=True)
    if 'neoXP visual style: Classic' not in log or re.search(r'exception [0-9a-f]{8}|missing import ', log, re.I):
        raise AssertionError('Classic Start encountered a guest failure or wrong visual style')
    clicked, first, keyboard, second, closed = tops(log)
    for frame in (clicked, keyboard):
        classes = [w['class'] for w in frame['windows'] if w['visible']]
        if classes.count('BaseBar') != 1 or 'DV2ControlHost' in classes:
            raise AssertionError('Expected a single Classic Start menu')
    for frame in (first, second):
        foreground(frame, '#32770', 'Run')
    foreground(closed, 'Progman')
    print('PASS Classic Start by click and Windows key, Run and Escape', flush=True)


def exercise(root, host):
    source = root / 'C'
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Expected the native neoXP executable')
    if source.is_symlink() or not (source / '.neoxp-standalone').is_file():
        raise ValueError('Expected an XP-only drive')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='start-') as temp:
        machine = Path(temp).resolve()
        subprocess.run(['cp', '-cR', source, machine], check=True)
        drive = machine / 'C'
        before = hive_digests(drive)
        make_fixture(drive)
        home = machine / 'home'
        home.mkdir()
        with patch.dict(os.environ, {'HOME': str(home)}):
            check(host, machine)
            check_classic(host, machine)
        if hive_digests(drive) != before or (machine / 'Runtime').exists():
            raise AssertionError('The shell changed source hives or added compatibility files')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
