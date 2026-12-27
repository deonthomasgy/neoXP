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


def label(frame, children, shown):
    # F2 exposes the actual displayed name even when desktop text has
    # shadows or is wrapped. Escape leaves the original file untouched.
    foreground(frame)
    expected = 'Transfer.txt' if shown else 'Transfer'
    titles = re.findall(rf"^NEO98 HOST child id={frame['focus']} visible=1 .* class=Edit title=(.*)$",
                        children, re.M | re.I)
    if titles != [expected]:
        raise AssertionError('The label editor did not reflect Hide extensions for known file types')


def options(host, machine, shown, *, cancel=False):
    # The first F2 is a cold-start check of the preceding session. Tools
    # is on the cabinet menu bar. All page controls use sheet coordinates
    # so a different folder view or task pane cannot move our targets.
    log, frames = desktop(host, machine,
        '2.1:click=520,340', '2.4:type=Transfer', '2.9:key=71', '3.3:tops=2', '3.7:key=1b',
        '4.1:click=520,340', '4.4:type=My C', '4.8:key=0d', '5.4:wait=CabinetWClass|My Computer',
        '6.2:click=190,42@CabinetWClass|My Computer', '7.2:tops=1',
        '7.5:key=23', '7.9:key=0d', '8.4:wait=#32770|Folder Options', '9.2:tops=2',
        '9.6:click=123,45@#32770|Folder Options', '11:tops=2',
        '11.4:click=75,45@#32770|Folder Options', '12.8:tops=2',
        # Hide extensions for known file types in the installed XP tree.
        '13.3:click=61,373@#32770|Folder Options', '14:tops=2',
        '14.4:key=1b' if cancel else '14.4:button=OK', '16:tops=1',
        '16.4:close=My Computer', '17.6:click=520,340', '18:key=74',
        '19:type=Transfer', '19.5:key=71', '20:tops=2', '20.4:key=1b',
        '21:tops=1', '21.5:menu=quit')
    initial, tools, general, types, view, changed, closed, editing, done = frames
    children = log.split('NEO98 HOST tops ')[1:]
    label(initial, children[0], shown)
    foreground(tools, 'CabinetWClass', 'My Computer', menus=1)
    for page in (general, types, view, changed):
        foreground(page, '#32770', 'Folder Options')
        if page['foreground'] != general['foreground']:
            raise AssertionError('Navigating Folder Options replaced the active sheet')
    if 'StringFromCLSID' not in log.splitlines():
        raise AssertionError('The Tools menu did not request the XP class name')
    for index, title, control in ((2, 'General', 'SysTabControl32'),
                                  (3, 'File Types', 'SysListView32'), (4, 'View', 'SysTreeView32')):
        if (not re.search(rf'^NEO98 HOST child id=\S+ visible=1 .* class=#32770 title={title}$',
                          children[index], re.M)
                or f'class={control} ' not in children[index]):
            raise AssertionError(f'Folder Options did not load its {title} page')
    for page, dirty in ((4, False), (5, True)):
        buttons = re.findall(r'^NEO98 HOST child id=\S+ visible=1 .* style=(\w+) .* class=Button title=&?Apply$',
                             children[page], re.M)
        if len(buttons) != 1 or bool(int(buttons[0], 16) & 0x08000000) == dirty:
            raise AssertionError('The View checkbox did not change the Apply button state')
    foreground(closed, 'CabinetWClass', 'My Computer')
    if visible(closed, '#32770'):
        raise AssertionError('The options sheet did not close')
    label(editing, children[7], shown if cancel else not shown)
    foreground(done)


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Expected a native neoXP executable')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-options-') as work:
        machine = Path(work).resolve()
        drive = clone_xp_desktop(root / 'C', machine)
        before = hive_digests(drive)
        desktop_dir = drive / 'Documents and Settings/Administrator/Desktop'
        (desktop_dir / 'Receive').mkdir()
        fixture = desktop_dir / 'Transfer.txt'
        data = b'Folder Options label check'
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
        if fixture.is_symlink() or not fixture.is_file() or fixture.read_bytes() != data:
            raise AssertionError('A display preference changed the test file')
        if hive_digests(drive) != before or (machine / 'Runtime').exists():
            raise AssertionError('Folder Options changed the imported hives or installed the legacy runtime')
    print('PASS XP Tools > End > Folder Options, all three pages, Escape, extension display and cold restore',
          flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
