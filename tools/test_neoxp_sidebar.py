#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise XP's Folders and Search bands in one offline, private Mac session."""
import argparse
import os
from pathlib import Path
import re
import tempfile

from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import COMCTL_V6, clone_xp_desktop, open_desktop_item
from test_neoxp_desktop_commands import desktop, foreground, visible
from test_neoxp_start import check_document


def favorites(host, machine):
    # Use only a known folder shortcut. Move any existing bookmarks out
    # of the cloned drive before a pointer action could select one.
    folder = machine / 'C/Documents and Settings/Administrator/Favorites'
    if folder.resolve() != folder:
        raise ValueError('Expected a local Favorites folder')
    if folder.exists():
        folder.rename(machine / 'saved-Favorites')
    folder.mkdir()
    link = folder / 'Window Place.lnk'
    log, frames = desktop(host, machine,
        *open_desktop_item(2.3, 'My Computer'), '5.1:click=172,127', r'5.6:type=C:\Fixture',
        '6.1:key=0d', '7.5:tops=3', '7.8:keydown=11', '7.9:key=49', '8:keyup=11',
        '9.4:tops=3', '9.8:click=56,175', '11.4:tops=3', '11.8:type=Window Place', '12.6:key=0d',
        '14.2:tops=3', '14.6:key=74', '15.9:tops=3', '16.5:click=49,99', '17.8:tops=3',
        '18.2:click=85,204', '20.1:tops=3', '20.6:menu=quit')
    for i, frame in enumerate(frames):
        if i == 2:
            foreground(frame, '#32770', 'Add Favorite')
        else:
            foreground(frame, 'CabinetWClass', 'My Computer' if i == 5 else 'Fixture')
            if frames[0]['foreground'] != frame['foreground'] or visible(frame, '#32770'):
                raise AssertionError('Saved favorite did not reuse the open cabinet')
    if 'class=SysTreeView32 title=Favorites' not in log or 'Browse for Folder' in log:
        raise AssertionError('Favorites failed to enumerate the local folder')
    saved = link.read_bytes()
    if not saved.startswith(b'L\0\0\0'):
        raise AssertionError('Expected an XP shell link')
    log, (source, opened, history, closed) = desktop(host, machine,
        *open_desktop_item(2.3, 'My Computer'), '5.2:keydown=11', '5.3:key=49', '5.4:keyup=11',
        '7:tops=3', '7.5:click=90,203', '9.4:tops=3', '9.9:keydown=11', '10:key=48',
        '10.1:keyup=11', '11.7:tops=3', '12.2:close=Fixture', '13.5:tops=2', '14:menu=quit')
    foreground(source, 'CabinetWClass', 'My Computer')
    for frame in (opened, history):
        foreground(frame, 'CabinetWClass', 'Fixture')
        if frame['foreground'] != source['foreground']:
            raise AssertionError('Favorites opened a duplicate folder')
    foreground(closed)
    if (r'class=Edit title=C:\Fixture' not in log or 'class=SysTreeView32 title=History' not in log
            or link.read_bytes() != saved):
        raise AssertionError('Lost the saved target or failed to switch from Favorites to History')
    print('PASS XP Add Favorite, F5, local folder shortcut after restart and History pane')


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify a native neoXP host')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-sidebar-') as folder:
        machine = Path(folder).resolve()
        drive = clone_xp_desktop(root / 'C', machine)
        hives = hive_digests(drive)
        fixture = drive / 'Fixture'
        fixture.mkdir()
        (fixture / 'Nested').mkdir()
        document = fixture / 'Nested' / 'Launch Search Test.txt'
        content = b'XP start fixture\r\n'
        document.write_bytes(content)
        log, frames = desktop(host, machine,
            '2.3:dblclick=34,15', '3.4:wait=CabinetWClass|My Computer',
            '4:click=301,100', '5.3:tops=3', '5.8:click=110,209', '7.3:tops=3',
            '7.7:key=26', '9:tops=3', '9.5:click=300,99', '10.5:tops=3',
            '11:key=72', '12.4:tops=3', '12.7:type=Launch Search Test.txt',
            '13.2:key=09', '13.6:tops=3', '14:key=0d', '15.9:tops=3',
            '16.2:click=170,309', '17.5:tops=3', '17.8:close=Launch Search Test.txt - Notepad',
            '19:click=56,178', '19.7:click=172,178', '20.5:tops=3', '20.8:click=46,304',
            '21.1:click=71,232', '21.4:type=Launch Search Test.txt', '22:key=0d', '23.7:tops=3',
            '24:key=1b', '25.1:tops=3', '25.6:click=224,100', '26.9:tops=3',
            '27.5:click=304,100', '28.8:tops=3', '29.4:close=My Computer', '30.5:tops=3',
            '31:menu=quit')
        if COMCTL_V6.lower() not in log.lower():
            raise AssertionError('Expected installed XP common controls')
        cabinet = frames[0]['foreground']
        for index, (frame, piece) in enumerate(zip(frames, log.split('NEO98 HOST tops ')[1:], strict=True)):
            title = 'neoXP (C:)' if index == 1 else 'My Computer'
            if index == 13:
                foreground(frame)
            else:
                if index == 7:
                    check_document(log, frame, link=False)
                else:
                    foreground(frame, 'CabinetWClass', title)
                windows = visible(frame, 'CabinetWClass')
                if len(windows) != 1 or windows[0]['id'] != cabinet or visible(frame, '#32770'):
                    raise AssertionError(f'Unexpected cabinet or dialog at step {index}')
            children = re.findall(r'^NEO98 HOST child id=(\w+) visible=1 .*? class=(.*?) title=(.*)$',
                                  piece, re.M)
            def matching(klass, text=None):
                return [child for child, name, label in children
                        if name == klass and (text is None or label == text)]

            tree = matching('SysTreeView32')
            pane = matching('#32770', 'Search')
            if len(tree) != int(index in (0, 1, 2, 12)) or len(pane) != int(index in (4, 5, 6, 7, 8, 9, 11)):
                raise AssertionError(f'Wrong active Explorer band at step {index}')
            if index == 1 and (tree != [frame['focus']] or not matching('Edit', 'C:\\')):
                raise AssertionError('Tree selection did not navigate to the drive')
            if index in (4, 8) and matching('Edit', '') != [frame['focus']]:
                raise AssertionError('Search did not focus an empty file name')
            if index == 5 and matching('Edit', 'C:\\') != [frame['focus']]:
                raise AssertionError('Tab did not move to Look in')
            if index == 6 and not matching('Static', '1 item found.'):
                raise AssertionError('Enter did not find the nested document')
            if index == 8 and not matching('Button', 'Search s&ubfolders'):
                raise AssertionError('Missing subfolder option after New and Customize')
            if index == 9 and not matching('Static', '0 items found.'):
                raise AssertionError('Search ignored the subfolder option')
        print('PASS XP Folders tree, C and parent navigation, toolbar changes and cabinet close', flush=True)
        print('PASS F3, Tab, Enter, nested results, Notepad content, New, Customize and Escape', flush=True)
        favorites(host, machine)
        if document.read_bytes() != content or hive_digests(drive) != hives:
            raise AssertionError('Explorer changed the fixture document or source hives')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    options = parser.parse_args()
    os.umask(0o077)
    exercise(options.root.resolve(), options.host.resolve())
