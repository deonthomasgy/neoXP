#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise XP's installed Folder Options pages in an isolated English profile."""
import argparse
import os
from pathlib import Path
import re
import tempfile

from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import clone_xp_desktop
from test_neoxp_desktop_commands import desktop, foreground, visible


def home_key(host, machine):
    # Move off the first item before Home, then verify Enter opens the folder.
    _, (menu, opened, closed) = desktop(host, machine,
        '2.1:click=520,340', '2.4:type=Receive', '2.8:key=5d', '3.6:tops=1',
        '3.9:key=28', '4.1:key=28', '4.3:key=24', '4.6:key=0d', '6.2:tops=2',
        '6.7:close=Receive', '8:tops=1', '8.5:menu=quit')
    foreground(menu, menus=1)
    foreground(opened, 'CabinetWClass', 'Receive')
    foreground(closed)
    print('PASS XP Home selects the first popup command', flush=True)


def label(frame, children, shown, *, folder=False):
    # F2 exposes the actual displayed name even when desktop text has
    # shadows or is wrapped. Escape leaves the original file untouched.
    if folder:
        foreground(frame, 'CabinetWClass', 'Receive')
    else:
        foreground(frame)
    expected = 'Transfer.txt' if shown else 'Transfer'
    titles = re.findall(rf"^NEO98 HOST child id={frame['focus']} visible=1 .* class=Edit title=(.*)$",
                        children, re.M | re.I)
    if titles != [expected]:
        raise AssertionError('The label editor did not reflect Hide extensions for known file types')


def options(host, machine, shown, *, cancel=False):
    # Capture the cold-start desktop label and keep Receive open while
    # a separate My Computer window owns the options sheet. No folder
    # list coordinates depend on whether XP shows its common tasks pane.
    log, frames = desktop(host, machine,
        '2.1:click=520,340', '2.4:type=Transfer', '2.9:key=71', '3.3:tops=2', '3.7:key=1b',
        '4.1:click=520,340', '4.4:type=Receive', '4.8:key=0d', '5.4:wait=CabinetWClass|Receive',
        '6.1:type=Transfer', '6.5:key=71', '7:tops=2', '7.3:key=1b',
        '7.7:click=940,365', '8:type=My C', '8.3:key=0d', '8.7:wait=CabinetWClass|My Computer',
        '9.1:click=190,42@CabinetWClass|My Computer', '9.8:tops=1',
        '10.1:key=23', '10.5:key=0d', '11:wait=#32770|Folder Options', '11.8:tops=2',
        '12.2:click=123,45@#32770|Folder Options', '13.6:tops=2',
        '14:click=75,45@#32770|Folder Options', '15.4:tops=2',
        # Hide extensions for known file types in the installed XP tree.
        '15.9:click=61,373@#32770|Folder Options', '16.6:tops=2',
        '17:key=1b' if cancel else '17:button=OK', '18.7:tops=1',
        '19.1:close=My Computer', '20.3:click=475,380@CabinetWClass|Receive',
        '20.8:type=Transfer', '21.2:key=71', '21.7:tops=2', '22.1:key=1b',
        '22.5:close=Receive', '23.7:click=520,340', '24.1:type=Transfer', '24.5:key=71',
        '25:tops=2', '25.4:key=1b',
        # Verify a subsequent explicit refresh preserves both the label and focus.
        '26:key=74', '27:type=Transfer', '27.5:key=71', '28:tops=2', '28.4:key=1b',
        '29:tops=1', '29.5:menu=quit')
    (initial, folder, tools, general, types, view, changed, closed,
     folder_after, desktop_after, refreshed, done) = frames
    children = log.split('NEO98 HOST tops ')[1:]
    label(initial, children[0], shown)
    label(folder, children[1], shown, folder=True)
    for frame, menus in ((tools, 1), (closed, 0)):
        cabinets = {w['title']: w['id'] for w in visible(frame, 'CabinetWClass')}
        if (len(visible(frame, 'CabinetWClass')) != 2 or
                cabinets != {'Receive': folder['foreground'], 'My Computer': frame['foreground']} or
                len(visible(frame, '#32768')) != menus or visible(frame, '#32770')):
            raise AssertionError('Opening or closing Tools lost the active cabinet or background folder')
    for page in (general, types, view, changed):
        foreground(page, '#32770', 'Folder Options')
        if page['foreground'] != general['foreground']:
            raise AssertionError('Navigating Folder Options replaced the active sheet')
    if 'StringFromCLSID' not in log.splitlines():
        raise AssertionError('The Tools menu did not request the XP class name')
    for index, title, control in ((3, 'General', 'SysTabControl32'),
                                  (4, 'File Types', 'SysListView32'), (5, 'View', 'SysTreeView32')):
        if (not re.search(rf'^NEO98 HOST child id=\S+ visible=1 .* class=#32770 title={title}$',
                          children[index], re.M)
                or f'class={control} ' not in children[index]):
            raise AssertionError(f'Folder Options did not load its {title} page')
    for page, dirty in ((5, False), (6, True)):
        buttons = re.findall(r'^NEO98 HOST child id=\S+ visible=1 .* style=(\w+) .* class=Button title=&?Apply$',
                             children[page], re.M)
        if len(buttons) != 1 or bool(int(buttons[0], 16) & 0x08000000) == dirty:
            raise AssertionError('The View checkbox did not change the Apply button state')
    if folder_after['foreground'] != folder['foreground']:
        raise AssertionError('A different cabinet replaced the existing Receive window')
    expected = shown if cancel else not shown
    label(folder_after, children[8], expected, folder=True)
    label(desktop_after, children[9], expected)
    label(refreshed, children[10], expected)
    foreground(done)


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Expected a native neoXP executable')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-options-') as work:
        machine = Path(work).resolve()
        drive = clone_xp_desktop(root / 'C', machine)
        before = hive_digests(drive)
        desktop_dir = drive / 'Documents and Settings/Administrator/Desktop'
        folder = desktop_dir / 'Receive'
        folder.mkdir()
        fixtures = {desktop_dir / 'Transfer.txt': b'Desktop label', folder / 'Transfer.txt': b'Folder label'}
        for fixture, data in fixtures.items():
            fixture.write_bytes(data)
        home_key(host, machine)
        options(host, machine, False, cancel=True)
        options(host, machine, False)
        options(host, machine, True)
        log, (editing, done) = desktop(host, machine,
            '2.1:click=520,340', '2.4:type=Transfer', '2.9:key=71', '3.3:tops=2',
            '3.7:key=1b', '4.2:tops=1', '4.6:menu=quit')
        label(editing, log.split('NEO98 HOST tops ')[1], False)
        foreground(done)
        for fixture, data in fixtures.items():
            if fixture.is_symlink() or not fixture.is_file() or fixture.read_bytes() != data:
                raise AssertionError('A display preference changed a test file')
        if hive_digests(drive) != before or (machine / 'Runtime').exists():
            raise AssertionError('Folder Options changed the imported hives or installed the legacy runtime')
    print('PASS XP Tools > End > Folder Options, all pages, Escape, live desktop and folder labels, cold restore',
          flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
