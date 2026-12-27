#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise XP desktop commands with a private APFS clone and Mac pasteboard."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from host_window_lists import tops
from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import run_desktop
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
    for frame, focus in zip(frames, re.findall(r'^NEO98 HOST tops .*?focus=(\w+)', log, re.M), strict=True):
        frame['focus'] = focus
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
        '2.5:dblclick=34,257', '3:wait=CabinetWClass|My Computer', '4:tops=1',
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
        '2.4:down=34,257', '2.7:move=58,268', '3:move=177,310', '3.3:move=268,338',
        '3.7:up=268,338', '4.4:tops=1', '4.7:down=268,338', '5:move=294,355',
        '5.3:move=520,428', '5.6:key=1b', '5.9:up=520,428', '6.4:tops=1',
        '7:dblclick=268,338', '7.5:wait=CabinetWClass|My Computer', '8.3:tops=1',
        '8.8:close=My Computer', '9.7:tops=1', '10:menu=quit', resolution=resolution)
    moved, cancelled, opened, done = frames
    for frame in (moved, cancelled, done):
        foreground(frame)
    foreground(opened, 'CabinetWClass', 'My Computer')
    print('PASS XP desktop drag, cancel, activation, close at ' + resolution, flush=True)


def exercise(root, host):
    source = root / 'C'
    if host.name != 'neoXP' or source.is_symlink() or not (source / '.neoxp-standalone').is_file():
        raise ValueError('Expected a native neoXP host and standalone XP drive')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-desktop-') as temp:
        machine = Path(temp).resolve()
        subprocess.run(['cp', '-cR', source, machine], check=True)
        before = hive_digests(machine / 'C')
        after_about(host, machine)
        for resolution in ('1024x768', '1152x864'):
            move_icon(host, machine, resolution)
        if (machine / 'Runtime').exists() or before != hive_digests(machine / 'C'):
            raise AssertionError('Desktop created a legacy runtime or changed an NT hive')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
