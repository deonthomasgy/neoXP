#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise XP Explorer's common folder tasks on a private offline Mac clone."""
import argparse
import os
from pathlib import Path
import re
import tempfile

from PIL import Image, ImageChops

from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import COMCTL_V6, clone_xp_desktop
from test_neoxp_desktop_commands import desktop, foreground, visible
from test_neoxp_explorer import start_item


OPEN = ('2.5:dblclick=34,15', '3.2:wait=CabinetWClass|My Computer')
CHILD = re.compile(r'^NEO98 HOST child id=\w+ visible=1 frame=(-?\d+),(-?\d+),(-?\d+),(-?\d+) '
                   r'.*? class=(.*?) title=(.*)$', re.M)


def controls(log, frames):
    if 'MISSING IMPORT ' in log or 'DLL dependency load failed' in log:
        raise AssertionError('Missing dependency during XP folder tasks')
    for frame, piece in zip(frames, log.split('NEO98 HOST tops ')[1:], strict=True):
        if visible(frame, '#32770') or visible(frame, '#32768'):
            raise AssertionError('Unexpected dialog or popup during folder tasks')
        frame['children'] = [(name, text, tuple(map(int, box)))
                             for *box, name, text in CHILD.findall(piece)]


def cabinet(frame, title, *, address=None, classic=False):
    foreground(frame, 'CabinetWClass', title)
    children = frame['children']
    if not any(name == 'Edit' and text == (address or title) for name, text, _ in children):
        raise AssertionError('Incorrect address for ' + title)
    panes = [box for name, _, box in children if name == 'DirectUIHWND']
    views = [box for name, _, box in children if name == 'SHELLDLL_DefView' and box[0] > 0]
    if len(views) != 1 or panes != ([] if classic else views):
        raise AssertionError('Unexpected DirectUI host for ' + title)
    left, top, right, bottom = views[0]
    if title != 'Control Panel':
        lists = [box for name, _, box in children if name == 'SysListView32' and box[0] > 0]
        if lists != [(left if classic else left + 210, top, right, bottom)]:
            raise AssertionError('XP folder list did not fit beside the task pane')
    return left, top, left + 210, bottom


def painted_pane(shot, box, *, collapsed=False):
    with Image.open(shot) as screen:
        pane = screen.crop(box).convert('RGB')

    def blue(rect):
        return sum(n for n, (r, g, b) in pane.crop(rect).getcolors(8192)
                   if r < 90 and g < 145 and b > 154)

    # English SP3 Luna. Collapsing System Tasks moves the other two
    # groups up by its body height. Their headings and links stay visible.
    shift = 77 if collapsed else 0
    for y in (12, 129-shift, 266-shift):
        header = pane.crop((18, y+3, 166, y+22)).convert('L')
        if sum(header.histogram()[233:]) < 1300 or blue((21, y+5, 165, y+21)) < 55:
            raise AssertionError('Missing XP task header bitmap or caption')
    links = [y-shift for y in (162, 182, 202, 222)]
    if not collapsed:
        links.extend((47, 67, 87))
    for y in links:
        icon = pane.crop((24, y, 43, y+16))
        if icon.getcolors(20) is not None or blue((47, y, 169, y+16)) < 80:
            raise AssertionError('Missing XP task icon or link')
    detail = pane.crop((23, 299-shift, 164, 333-shift)).convert('L')
    for y in (2, 16):
        if sum(detail.crop((0, y, 140, y+13)).histogram()[:80]) < 45:
            raise AssertionError('Missing name or type in Details')
    return detail


def panel(host, machine):
    shots = [machine / f'pane-{n}.bmp' for n in range(4)]
    log, frames = desktop(host, machine, *OPEN,
        '4.4:tops=3', f'4.6:shot={shots[0]}', '5:click=278,193', '5.6:move=943,653',
        '6.2:tops=3', f'6.4:shot={shots[1]}', '6.8:click=215,164', '7.5:move=943,653',
        '8.1:tops=3', f'8.3:shot={shots[2]}', '8.7:click=215,164', '9.4:move=943,653',
        '10:tops=3', f'10.2:shot={shots[3]}', '10.5:click=110,332', '12:tops=3',
        '12.4:click=49,99', '14:tops=3', '14.4:click=110,372', '16:tops=3',
        '16.4:close=Control Panel', '17.5:tops=2', '18:menu=quit')
    controls(log, frames)
    for dll in (COMCTL_V6, r'DLL mapped C:\WINDOWS\system32\duser.dll ',
                r'DLL mapped C:\WINDOWS\system32\msimg32.dll '):
        if dll.lower() not in log.lower():
            raise AssertionError('Missing XP pane provider')
    details = [painted_pane(shot, cabinet(frame, 'My Computer'), collapsed=i == 2)
               for i, (shot, frame) in enumerate(zip(shots, frames[:4], strict=True))]
    if (sum(ImageChops.difference(details[0], details[1]).histogram()[80:]) < 100
            or any(ImageChops.difference(details[1], d).getbbox() for d in details[2:])):
        raise AssertionError('Details did not track the drive selection across collapse and expansion')
    cabinet(frames[4], 'My Documents')
    cabinet(frames[5], 'My Computer')
    cabinet(frames[6], 'Control Panel')
    if len({frame['foreground'] for frame in frames[:-1]}) != 1:
        raise AssertionError('A task link opened a second cabinet')
    foreground(frames[-1])
    print('PASS XP task headings, icons, selection, collapse, expansion and folder links', flush=True)


def system_links(host, machine):
    # Dispatch the actual XP System Tasks verbs. Their paths differ from
    # the Properties menu and launching Control Panel from Start.
    log, frames = desktop(host, machine, *OPEN, '4.8:tops=3', '5.3:click=110,195',
        '8.4:tops=2', '9:key=1b', '10.5:tops=3', '11:click=110,236', '13.5:tops=3',
        '14:keydown=12', '14.1:key=73', '14.2:keyup=12', '15.4:tops=3', '16:menu=quit')
    first, system, restored, panel, done = frames
    foreground(system, '#32770', 'System Properties')
    if (r'dll mapped c:\windows\system32\sysdm.cpl ' not in log.lower() or
            any('title=' + field not in log for field in
                ('Microsoft Windows XP', 'Professional', 'Version 2002', 'Service Pack 3'))):
        raise AssertionError('View system information did not identify XP Professional SP3')
    for frame in (first, restored, panel):
        foreground(frame, 'CabinetWClass', 'Control Panel' if frame is panel else 'My Computer')
        if frame['foreground'] != first['foreground'] or frame['focus'] == '0' or visible(frame, '#32770'):
            raise AssertionError('System Tasks did not preserve the original folder window')
    foreground(done)
    print('PASS View system information, XP identity, Change a setting and close', flush=True)


def category_view(host, machine):
    # Capture each pane before sending more input. An idle Explorer used
    # to leave its task groups a few pixels tall until a resize or click.
    shots = [machine / f'category-{n}.bmp' for n in range(4)]
    switch = 'click=97,175@CabinetWClass|Control Panel'
    log, frames = desktop(host, machine, *OPEN, '4.6:tops=3',
        '5:click=83,207@CabinetWClass|My Computer', f'7.7:shot={shots[0]}', '7.9:tops=3',
        f'8.3:{switch}', f'10.7:shot={shots[1]}', '11:tops=3',
        f'11.5:{switch}', f'13.9:shot={shots[2]}', '14.1:tops=3',
        '14.6:close=Control Panel', '15.6:tops=2', '16:click=22,752',
        f'17:click={start_item("Control Panel")}', f'20:shot={shots[3]}', '20.2:tops=3',
        '20.7:close=Control Panel', '22:tops=2', '22.4:menu=quit')
    controls(log, frames)
    cabinet(frames[0], 'My Computer')
    if len({frame['foreground'] for frame in frames[:4]}) != 1:
        raise AssertionError('Switching Control Panel views replaced the original cabinet')
    for i, index in enumerate((1, 2, 3, 5)):
        frame = frames[index]
        box = cabinet(frame, 'Control Panel')
        # XP shows the actual list beside common tasks in Classic View,
        # and parks that control behind the DirectUI categories otherwise.
        if frame['lists'] != ([(box[2], box[1])] if i == 1 else []):
            raise AssertionError('Control Panel did not switch Category and Classic views')
        with Image.open(shots[i]) as screen:
            pane = screen.crop(box).convert('RGB')
        # Check the switch link and both See Also links on English SP3.
        # Category View has one extra link at the bottom of the group.
        for top, bottom in [(49, 78), (127, 145), (147, 165)] + ([(167, 198)] if i != 1 else []):
            colors = pane.crop((49, top, 174, bottom)).getcolors(4096)
            ink = sum(n for n, (r, g, b) in colors if r < 90 and g < 145 and b > 154)
            if ink < 80 or sum(n for n, rgb in colors if min(rgb) > 204) < 1300:
                raise AssertionError('Control Panel left a task link blank or clipped')
    foreground(frames[4])
    foreground(frames[6])
    print('PASS Change a setting, Switch to Classic View, return to Category View and reopen from Start',
          flush=True)


def create_folder(host, machine):
    folder = machine / 'C/TaskProbe'
    folder.mkdir()
    log, frames = desktop(host, machine, *OPEN,
        '3.9:click=172,127', r'4.4:type=C:\TaskProbe', '5:key=0d', '5.6:wait=CabinetWClass|TaskProbe',
        '6.5:tops=3', '7:click=115,194', '8.5:tops=3', '8.9:key=0d', '9.6:key=74', '11:tops=3',
        '11.5:down=824,626', '11.8:move=778,587', '12.2:move=744,554', '12.6:up=744,554',
        '13.7:tops=3', '14:close=TaskProbe', '15:tops=2', '15.4:menu=quit')
    controls(log, frames)
    boxes = [cabinet(frame, 'TaskProbe', address=r'C:\TaskProbe') for frame in frames[:-1]]
    if boxes[0][3] - boxes[-1][3] < 50:
        raise AssertionError('DirectUI did not resize with the cabinet')
    foreground(frames[-1])
    created = folder / 'New Folder'
    items = [entry for entry in folder.iterdir() if entry.name != '.neo98-index']
    if (items != [created] or not created.is_dir() or created.is_symlink()
            or 'CreateDirectoryW' not in log.splitlines()):
        raise AssertionError('The Make a new folder link did not create a directory')
    print('PASS XP Make a new folder, refresh, resize and close', flush=True)


def two_windows(host, machine, first):
    other = 'My Documents' if first == 'My Computer' else 'My Computer'
    log, frames = desktop(host, machine, *OPEN,
        '4.1:click=110,332', '5.5:tops=3', '6:dblclick=34,15', '7.6:tops=3',
        f'8.1:close={first}', '9.8:tops=3', '10.3:key=74', '11.9:tops=3',
        f'12.4:close={other}', '13.9:tops=2', '14.4:menu=quit')
    controls(log, frames)
    cabinet(frames[0], 'My Documents')
    windows = visible(frames[1], 'CabinetWClass')
    handles = {w['title']: w['id'] for w in windows}
    if (len(windows) != 2 or set(handles) != {first, other}
            or handles['My Documents'] != frames[0]['foreground']):
        raise AssertionError('Expected two XP cabinets')
    for frame in frames[2:4]:
        cabinet(frame, other)
        if frame['foreground'] != handles[other]:
            raise AssertionError('The surviving cabinet was replaced')
    foreground(frames[-1])
    print(f'PASS close {first}, refresh and close {other}', flush=True)


def preferences(host, machine):
    def choose(classic, *, cancel=False):
        # Exercise the General page and the change broadcast, including
        # Explorer attaching the task pane to an already open classic list.
        log, frames = desktop(host, machine, *OPEN, '4:tops=3',
            '4.4:click=190,42@CabinetWClass|My Computer', '5.1:key=23', '5.5:key=0d',
            '6:wait=#32770|Folder Options',
            f'7:click=81,{112 if classic else 94}@#32770|Folder Options',
            '7.8:key=1b' if cancel else '7.8:button=OK', '9.5:tops=3',
            '10.1:close=My Computer', '11.3:tops=2', '11.8:menu=quit')
        controls(log, frames)
        cabinet(frames[0], 'My Computer', classic=not classic)
        cabinet(frames[1], 'My Computer', classic=classic != cancel)
        if frames[0]['foreground'] != frames[1]['foreground']:
            raise AssertionError('Folder Options replaced the active cabinet')
        foreground(frames[2])

    def restart(classic):
        log, frames = desktop(host, machine, *OPEN, '4.7:tops=3', '5.3:close=My Computer',
                              '6.4:tops=2', '6.8:menu=quit')
        controls(log, frames)
        cabinet(frames[0], 'My Computer', classic=classic)
        foreground(frames[1])

    choose(True, cancel=True)
    choose(True)
    restart(True)
    choose(False)
    restart(False)
    print('PASS Folder Options Cancel, live classic and common tasks changes, cold restart', flush=True)

    # A partial installation must leave that saved preference intact.
    for name in ('duser.dll', 'msimg32.dll'):
        source = machine / 'C/WINDOWS/system32' / name
        if source.resolve() != source or not source.is_file():
            raise ValueError('Expected local XP task pane providers on the test clone')
        parked = source.rename(machine / name)
        try:
            restart(True)
        finally:
            parked.rename(source)
        restart(False)
    print('PASS temporary classic fallback and restoration of saved common tasks', flush=True)


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-tasks-') as private:
        machine = Path(private).resolve()
        drive = clone_xp_desktop(root / 'C', machine)
        before = hive_digests(drive)
        panel(host, machine)
        system_links(host, machine)
        category_view(host, machine)
        for first in ('My Computer', 'My Documents'):
            two_windows(host, machine, first)
        preferences(host, machine)
        create_folder(host, machine)
        if (machine / 'Runtime').exists() or before != hive_digests(drive):
            raise AssertionError('Explorer created a legacy runtime or changed the XP hives')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
