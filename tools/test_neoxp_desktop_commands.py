#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise XP desktop commands with a private APFS clone and Mac pasteboard."""
import argparse
import os
from pathlib import Path
import re
import tempfile

from host_window_lists import tops
from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import clone_xp_desktop, run_desktop
from test_neoxp_launch import EXPLORER


def desktop(host, machine, *steps, resolution='1024x768'):
    log = run_desktop(host, machine, ('0:wait=Shell_TrayWnd', *steps),
                      ('--desktop', resolution, '--exe', EXPLORER))
    if ('registry starts from XP SYSTEM and SOFTWARE' not in log or
            r'dll mapped c:\windows\system32\shell32.dll ' not in log.lower() or
            'dll mapped c:\\windows\\system\\' in log.lower() or
            re.search(r'^EXCEPTION \w+', log, re.M)):
        raise AssertionError('Expected a clean XP shell session')
    frames = tops(log)
    if len(frames) != sum(':tops=' in step for step in steps):
        raise AssertionError('Not all desktop checkpoints were reached')
    for frame, piece in zip(frames, log.split('NEO98 HOST tops ')[1:], strict=True):
        frame['focus'] = re.match(r'.*?focus=(\w+)', piece)[1]
        # The optional task pane changes the actual view's origin. Exclude
        # the desktop's full-screen list and hidden Start menu controls.
        frame['lists'] = [(int(x), int(y)) for x, y in re.findall(
            r'^NEO98 HOST child id=\w+ visible=1 frame=(-?\d+),(-?\d+),.*? class=SysListView32\b',
            piece, re.M) if int(x) > 0 and int(y) > 0]
        for klass in ('Progman', 'Shell_TrayWnd'):
            if len(visible(frame, klass)) != 1:
                raise AssertionError('Missing or duplicate ' + klass)
    return log, frames


def visible(frame, klass):
    return [w for w in frame['windows'] if w['visible'] and w['class'] == klass]


def foreground(frame, klass='Progman', title=None, *, menus=0):
    windows = visible(frame, klass)
    if (len(windows) != 1 or windows[0]['id'] != frame['foreground'] or
            (title is not None and windows[0]['title'] != title) or
            len(visible(frame, '#32768')) != menus):
        raise AssertionError('Unexpected focus, window count or menu count for ' + (title or klass))
    if klass == 'Progman' and (visible(frame, 'CabinetWClass') or visible(frame, '#32770')):
        raise AssertionError('Desktop kept an old folder or dialog')


def after_about(host, machine):
    # Explorer probes the clipboard before opening a background context
    # menu. A nonempty clipboard exercises XP SHELL32's cancellation timer.
    sample = machine / 'sample.txt'
    sample.write_text('Private desktop fixture', encoding='utf-8')
    log, frames = desktop(host, machine,
        '2.5:dblclick=34,15', '3:wait=CabinetWClass|My Computer', '4:tops=1',
        '4.5:click=263,71', '5.1:click=289,135', '5.7:wait=#32770|About Windows',
        '6.3:tops=1', '6.7:button=OK', '7.4:tops=1', '7.8:close=My Computer',
        '8.5:tops=1', f'8.8:pbtext={sample}', '9.5:rclick=420,200', '10.2:tops=1',
        '10.6:key=1b', '11.2:tops=1', '11.6:rclick=420,200', '12.3:tops=1',
        '12.6:key=26', '12.8:key=0d', '13.5:wait=#32770|Display Properties', '14.6:tops=1',
        '15:key=1b', '16:tops=1', '16.5:menu=quit')
    for name in ('CountClipboardFormats', 'CoEnableCallCancellation', 'OleGetClipboard',
                 'CoDisableCallCancellation'):
        if name not in log.splitlines():
            raise AssertionError('Desktop clipboard path missed ' + name)
    if f'input pbtext {sample} ok' not in log:
        raise AssertionError('Private Mac pasteboard was not populated')
    folder, about, returned, closed, menu, dismissed, reopened, properties, done = frames
    foreground(folder, 'CabinetWClass', 'My Computer')
    foreground(about, '#32770', 'About Windows')
    foreground(returned, 'CabinetWClass', 'My Computer')
    if folder['foreground'] != returned['foreground'] or visible(returned, '#32770'):
        raise AssertionError('About did not return to its own folder')
    for frame in (closed, dismissed, done):
        foreground(frame)
    for frame in (menu, reopened):
        foreground(frame, menus=1)
    if not dismissed['focus'] or dismissed['focus'] == '0' or dismissed['focus'] != menu['focus']:
        raise AssertionError('Escape lost focus on the desktop list')
    foreground(properties, '#32770', 'Display Properties')
    print('PASS My Computer > Help > About, close, clipboard, Escape, Display Properties', flush=True)


def move_icon(host, machine, resolution):
    # Separate move packets put COMCTL32 in its normal LVN_BEGINDRAG path.
    # A subsequent Escape has to release capture without moving the icon.
    _, frames = desktop(host, machine,
        '2.4:down=34,15', '2.7:move=58,26', '3:move=177,310', '3.3:move=268,338',
        '3.7:up=268,338', '4.4:tops=1', '4.7:down=268,338', '5:move=294,355',
        '5.3:move=520,428', '5.6:key=1b', '5.9:up=520,428', '6.4:tops=1',
        '7:dblclick=268,338', '7.5:wait=CabinetWClass|My Computer', '8.3:tops=1',
        '8.8:close=My Computer', '9.7:tops=1', '10:menu=quit', resolution=resolution)
    moved, cancelled, opened, done = frames
    for frame in (moved, cancelled, done):
        foreground(frame)
    foreground(opened, 'CabinetWClass', 'My Computer')
    print('PASS XP desktop drag, cancel, activation, close at ' + resolution, flush=True)


def restore_and_arrange(host, machine, resolution):
    # Cold launch with the previous session's journal. Check the actual
    # item at the new location before and after a keyboard Refresh.
    _, frames = desktop(host, machine,
        '2.5:dblclick=268,338', '4:tops=1', '4.3:close=My Computer', '5:click=420,390',
        '5.5:key=74', '6.5:click=268,338', '6.9:key=0d', '8:tops=1', '8.4:close=My Computer',
        '9:rclick=420,200', '9.6:click=462,211', '10.2:tops=1', '10.6:click=581,211',
        '11.4:tops=1', '11.9:dblclick=34,15', '13.5:tops=1', '14:close=My Computer',
        '15:tops=1', '15.5:menu=quit', resolution=resolution)
    restored, refreshed, submenu, sorted_view, arranged, done = frames
    for frame in (restored, refreshed, arranged):
        foreground(frame, 'CabinetWClass', 'My Computer')
    foreground(submenu, menus=2)
    foreground(sorted_view)
    foreground(done)
    print('PASS XP desktop restart, F5, Enter, Arrange Icons by Name at ' + resolution, flush=True)


def new_folder(host, machine):
    # The arranged first item and the newly created item must both be
    # activatable, with no manual Refresh after creation.
    pattern = 'C/Documents and Settings/*/Desktop/New Folder'
    before = set(machine.glob(pattern))
    _, frames = desktop(host, machine,
        '2.5:dblclick=34,15', '4:tops=1', '4.3:close=My Computer', '5.3:rclick=420,200',
        '5.8:key=26', '6.2:key=26', '6.6:key=27', '7.3:tops=1', '7.8:key=0d',
        '8.8:tops=1', '9.3:dblclick=34,338', '10.8:tops=1', '11.3:close=New Folder',
        '12:tops=1', '12.5:menu=quit')
    arranged, submenu, created, folder, done = frames
    foreground(arranged, 'CabinetWClass', 'My Computer')
    foreground(submenu, menus=2)
    foreground(created)
    foreground(folder, 'CabinetWClass', 'New Folder')
    foreground(done)
    added = set(machine.glob(pattern)) - before
    if len(added) != 1 or not all(p.is_dir() and not p.is_symlink() for p in added):
        raise AssertionError('Explorer did not create one desktop directory')
    print('PASS XP saved arrangement, New Folder, visible and openable without F5', flush=True)


def icon_menus(host, machine):
    log, frames = desktop(host, machine,
        '2.4:click=34,15', '2.9:key=5d', '3.5:tops=1', '3.9:key=1b', '4.5:tops=1',
        '4.9:keydown=10', '5:key=79', '5.1:keyup=10', '5.7:tops=1', '6.1:key=1b',
        '6.9:keydown=12', '7:key=0d', '7.1:keyup=12', '8.6:tops=1', '9:key=1b',
        '9.8:tops=1', '10.3:rclick=34,175', '11:tops=1', '11.4:key=26', '11.8:key=0d',
        '13.5:tops=1', '14:key=1b', '14.8:tops=1', '15.3:rclick=975,668', '16:tops=1',
        '16.4:key=26', '16.8:key=0d', '18.4:tops=1', '19:key=1b', '19.8:tops=1',
        '20.3:rclick=34,94', '20.9:tops=1', '21.3:key=1b', '22:tops=1',
        '22.5:rclick=34,175', '23.2:click=79,186', '24.8:tops=1', '25.3:close=My Documents',
        '26.2:tops=1', '26.6:menu=quit')
    for index in (0, 2, 5, 8, 11):
        foreground(frames[index], menus=1)
    for index in (1, 4, 7, 10, 12, 14):
        foreground(frames[index])
    for index, title in ((3, 'System Properties'), (6, 'My Documents Properties'),
                         (9, 'Recycle Bin Properties')):
        foreground(frames[index], '#32770', title)
    foreground(frames[13], 'CabinetWClass', 'My Documents')
    if not all(name in log.lower() for name in ('urlmon.dll', 'verclsid.exe', 'mydocs.dll')):
        raise AssertionError('Missing XP policy, verifier or property handler')
    print('PASS XP Menu key, Shift+F10, Alt+Enter, icon Properties, Escape and Open', flush=True)


def ordinary_items(host, machine):
    desktop_path = machine / 'C/Documents and Settings/Administrator/Desktop'
    folder = desktop_path / 'Receive'
    file = desktop_path / 'Transfer.txt'
    data = b'Desktop property fixture\r\n'
    folder.mkdir()
    with file.open('xb') as output:
        output.write(data)
    _, frames = desktop(host, machine,
        '2.4:rclick=34,257', '3:tops=1', '3.5:key=26', '3.9:key=0d', '5.5:tops=1',
        '5.9:key=1b', '6.7:tops=1', '7.2:rclick=34,338', '7.8:tops=1', '8.3:key=26',
        '8.7:key=0d', '10.3:tops=1', '10.8:key=1b', '11.6:tops=1',
        '12:dblclick=34,257', '13.6:tops=1', '14:close=Receive', '14.8:tops=1',
        '15.2:menu=quit')
    dir_menu, dir_props, back, file_menu, file_props, returned, opened, done = frames
    for frame in (dir_menu, file_menu):
        foreground(frame, menus=1)
    for frame in (back, returned, done):
        foreground(frame)
    foreground(dir_props, '#32770', 'Receive Properties')
    foreground(file_props, '#32770')
    if visible(file_props, '#32770')[0]['title'] not in ('Transfer.txt Properties', 'Transfer Properties'):
        raise AssertionError('Unexpected desktop file property sheet')
    foreground(opened, 'CabinetWClass', 'Receive')
    if file.read_bytes() != data or not folder.is_dir():
        raise AssertionError('Properties changed a desktop fixture')
    print('PASS XP desktop regular folder and file Properties, folder activation', flush=True)


def exercise(root, host):
    source = root / 'C'
    if host.name != 'neoXP' or source.is_symlink() or not (source / '.neoxp-standalone').is_file():
        raise ValueError('Expected a native neoXP host and standalone XP drive')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-desktop-') as temp:
        for resolution in ('1024x768', '1152x864'):
            machine = Path(temp).resolve() / resolution
            machine.mkdir()
            clone_xp_desktop(source, machine)
            before = hive_digests(machine / 'C')
            if resolution == '1024x768':
                after_about(host, machine)
                icon_menus(host, machine)
            move_icon(host, machine, resolution)
            restore_and_arrange(host, machine, resolution)
            if resolution == '1024x768':
                new_folder(host, machine)
            if (machine / 'Runtime').exists() or before != hive_digests(machine / 'C'):
                raise AssertionError('Desktop created a legacy runtime or changed an NT hive')
        machine = Path(temp).resolve() / 'items'
        machine.mkdir()
        clone_xp_desktop(source, machine)
        before = hive_digests(machine / 'C')
        ordinary_items(host, machine)
        if (machine / 'Runtime').exists() or before != hive_digests(machine / 'C'):
            raise AssertionError('Desktop item test changed an NT hive or created a legacy runtime')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
