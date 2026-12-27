#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify XP-only Explorer travel, shortcuts, view changes and picture extraction.

On an Apple silicon Mac run build/analysis-venv/bin/python tools/test_neoxp_folders.py.
The host sees only an offline, headless APFS clone under the private build directory.
"""
import argparse
from collections import Counter
import os
from pathlib import Path
import re
import subprocess
import tempfile

from PIL import Image

from host_window_lists import tops
from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import COMCTL_V6, FOLDER_VIEW, clone_xp_desktop
from test_neoxp_launch import EXPLORER

# LVM_SETVIEW, LVM_ENABLEGROUPVIEW, LVM_INSERTGROUPSORTED and LVM_SETTILEVIEWINFO.
LIST_MESSAGE = re.compile(rb'APISEND \d+ hwnd=([0-9a-f]+) msg=0000(108e|109d|109f|10a2) '
                          rb'wp=([0-9a-f]+) lp=[0-9a-f]+ -> ([0-9a-f]+)')
PERSONAL = r'C:\Documents and Settings\Administrator\My Documents'
SHARED = r'C:\Documents and Settings\All Users\Documents'
FIXTURE = 'ExplorerProbe'
COMPUTER = ('My Computer', 'My Computer')
DRIVE = ('neoXP (C:)', 'C:\\')
PICTURES = ('My Pictures', PERSONAL + r'\My Pictures')
SAMPLES = ('Sample Pictures', SHARED + r'\My Pictures\Sample Pictures')
MUSIC = ('My Music', PERSONAL + r'\My Music')
SONGS = ('Sample Music', SHARED + r'\My Music\Sample Music')
TEST = (FIXTURE, 'C:\\' + FIXTURE)
FAILURE = re.compile(rb'EXCEPTION [0-9a-f]{8}|Unimplemented API |FAULT BOX|CRASHREPORT|'
                     rb'NEO98 HOST (?:failed|deadline|input .*: no window /)|DLL dependency load failed|MISSING IMPORT |'
                     rb'CreateThread failed|DLL mapped C:\\WINDOWS\\SYSTEM\\|'
                     rb'\\WINDOWS\\NEO98HW.EXE|\\COMMAND\\START.EXE|class=AutoRunMain', re.I)


def fixture(folder):
    # The images have different color layouts. Uniform placeholders, inverted
    # scanlines, a cached neighbor, or a swapped channel must all fail.
    folder.mkdir()
    colors = [(230, 10, 20), (10, 230, 20), (10, 20, 230),
              (240, 220, 0), (220, 0, 210), (10, 220, 210)]
    files = []
    for i, suffix in enumerate(('jpg', 'png', 'bmp')):
        path = folder / f'Picture{i}.{suffix}'
        picture = Image.new('RGB', (150, 100))
        for y in range(2):
            for x in range(3):
                picture.paste(colors[(3*y+x+i) % 6], (50*x, 50*y, 50*x+50, 50*y+50))
        picture.save(path)
        files.append(path)
    return files


def thumbnails(shot, origin, files):
    # English XP's 96px thumbnail list has 125px spacing and a 2px border.
    left, top = origin
    with Image.open(shot) as screen:
        for i, path in enumerate(files):
            with Image.open(path) as source:
                for y in range(2):
                    for x in range(3):
                        expected = source.getpixel((25+50*x, 25+50*y))[:3]
                        observed = screen.getpixel((left+32+125*i+31*x, top+36+31*y))[:3]
                        if max(abs(a-b) for a, b in zip(expected, observed)) > 12:
                            raise AssertionError(f'Picture {i+1} did not match its source in {shot.name}')


def run(host, machine, case, steps):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('NEO98_', 'NEOXP_'))}
    env.update(HOME=str(machine), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_HOST_PASTEBOARD='unique',
               NEO98_SETTINGS_DIR=str(machine / 'settings'), NEO98_LOG_DIR=str(machine / 'logs'),
               NEO98_HOST_INPUT=';'.join(['0:wait=Shell_TrayWnd', *steps]), NEO98_HOST_DEADLINE='55')
    messages, snapshots = [], []
    events, callbacks, markers = [], Counter(), set()
    required = {'drive': f'drive C: {machine}/C', 'hives': 'registry starts from XP SYSTEM and SOFTWARE',
                'profile': 'neoXP XP-only data loaded', 'controls': COMCTL_V6, 'quit': 'menu-script quit ok'}
    if case == 'views':
        required.update(viewer=r'DLL mapped C:\WINDOWS\system32\shimgvw.dll ',
                        imaging='\\GdiPlus.dll ')
    elif case == 'travel':
        required.update(save='XpStreamWrite', read='XpStreamRead', caption='GetMenuStringW')
    patterns = {key: value.lower().encode() for key, value in required.items()}
    # Guest output can contain private profile records. Keep only the assertions
    # and window lists in memory, and discard the full trace with the clone.
    with tempfile.TemporaryFile(dir=machine) as log:
        result = subprocess.run([host, '--machine', machine, '--offline', '--no-microphone',
                                 '--desktop', '1024x768', '--exe', EXPLORER],
                                env=env, cwd=machine, stdout=log, stderr=subprocess.STDOUT, timeout=75)
        log.seek(0)
        for line in log:
            if FAILURE.search(line):
                raise AssertionError(f'Guest error or compatibility module during {case}')
            if line.startswith((b'NEO98 HOST top', b'NEO98 HOST child')):
                events.append(line.decode(errors='replace'))
            if line.startswith(b'NEO98 HOST tops '):
                snapshots.append(messages.copy())
            if b'msg=000010' in line and (message := LIST_MESSAGE.search(line)):
                messages.append(tuple(int(n, 16) for n in message.groups()))
            if b'code=-177 ' in line:
                match = re.search(rb'APINOTIFY \d+ from=([0-9a-f]+)', line)
                if match:
                    callbacks[int(match[1], 16)] += 1
            lower = line.lower()
            markers.update(key for key, pattern in patterns.items() if pattern in lower)
    if result.returncode or markers != set(required) or (machine / 'Runtime').exists():
        raise AssertionError(f'{case} exited {result.returncode}, missing checks {sorted(set(required)-markers)}')
    text = ''.join(events)
    frames = tops(text)
    for state, piece, messages in zip(frames, text.split('NEO98 HOST tops ')[1:], snapshots, strict=True):
        state['messages'] = messages
        state['children'] = re.findall(
            r'NEO98 HOST child id=([0-9a-f]+) visible=1 frame=(-?\d+),(-?\d+),-?\d+,-?\d+ '
            r'style=([0-9a-f]+).*? class=(\w+) title=(.*)$', piece, re.M)
    return frames, callbacks


def cabinets(case, frames, expected):
    if len(frames) != len(expected):
        raise AssertionError(f'Unexpected number of snapshots during {case}')
    cabinet = None
    for i, (state, target) in enumerate(zip(frames, expected)):
        visible = [w for w in state['windows'] if w['visible']]
        folders = [w for w in visible if w['class'] == 'CabinetWClass']
        if any(w['class'] == '#32770' for w in visible):
            raise AssertionError(f'Unexpected dialog in {case} at step {i+1}')
        if not any(w['class'] == 'Shell_TrayWnd' for w in visible):
            raise AssertionError(f'Taskbar disappeared during {case}')
        if target is None:
            if folders:
                raise AssertionError('Last cabinet did not close')
            cabinet = None
            continue
        title, path = target
        if (len(folders) != 1 or folders[0]['title'] != title or
                folders[0]['id'] != state['foreground'] or cabinet not in (None, folders[0]['id'])):
            raise AssertionError(f'Expected one active {title} cabinet at {case} step {i+1}')
        cabinet = folders[0]['id']
        if not any(klass == 'Edit' and text.casefold() == path.casefold()
                   for _, _, _, _, klass, text in state['children']):
            raise AssertionError(f'Unexpected address in {case} at step {i+1}')


def folder_view(state, mode):
    lists = [(int(hwnd, 16), (int(x), int(y)))
             for hwnd, x, y, _, klass, _ in state['children']
             if klass == 'SysListView32' and int(x) > 0 and int(y) > 0]
    if len(lists) != 1:
        raise AssertionError('Expected a single XP folder list control')
    view, origin = lists[0]
    # COMCTL32 v6 keeps LVS_TYPEMASK at zero across changes. Check the
    # last LVM_SETVIEW and its reply on the actual cabinet list at this step.
    changes = [(value, reply) for hwnd, msg, value, reply in state['messages']
               if hwnd == view and msg == 0x108e]
    if not changes or changes[-1] != (mode, 1):
        raise AssertionError(f'XP list did not accept view mode {mode}')
    if (mode == 1) != any(child[4] == 'SysHeader32' for child in state['children']):
        raise AssertionError('Expected column headers only in Details')
    return view, origin


def grouped_tiles(state, shot):
    view, (left, top) = folder_view(state, 4)
    if not any(k == 'DirectUIHWND' and left - int(x) >= 190 and int(y) == top
               for _, x, y, _, k, _ in state['children']):
        raise AssertionError('Missing XP common tasks next to My Computer')
    events = [(msg, value, reply) for hwnd, msg, value, reply in state['messages'] if hwnd == view]
    groups = {reply for msg, _, reply in events if msg == 0x109f}
    if (0x10a2, 0, 1) not in events or (0x109d, 1, 1) not in events or groups != {0, 1}:
        raise AssertionError('Expected two sorted groups in My Computer Tiles')
    # English SP3 spaces these two single-row groups 99px apart. The
    # installed 48px icons contain ink wider than an entire large icon.
    with Image.open(shot) as screen:
        for y in (top, top + 99):
            icon = screen.crop((left+10, y+30, left+58, y+80))
            bounds = icon.convert('L').point(lambda level: 255 if level < 245 else 0).getbbox()
            if icon.getcolors(maxcolors=32) is not None or not bounds or bounds[2]-bounds[0] <= 32:
                raise AssertionError('Missing or undersized My Computer tile icon')
            heading = screen.crop((left+9, y+5, left+60, y+18)).convert('L')
            caption = screen.crop((left+63, y+49, left+138, y+68)).convert('L')
            if min(sum(crop.histogram()[:190]) for crop in (heading, caption)) < 60:
                raise AssertionError('Missing My Computer group heading or tile caption')
            if not any(all(screen.getpixel((left+x, row))[2] - screen.getpixel((left+x, row))[0] > 40
                           for x in (30, 100, 180)) for row in range(y+17, y+24)):
                raise AssertionError('Missing My Computer group separator')


def exercise(root, host):
    source = root / 'C'
    if (host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists() or
            source.is_symlink() or not (source / '.neoxp-standalone').is_file()):
        raise ValueError('Specify a native neoXP host and standalone XP profile')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-folders-') as temp:
        machine = Path(temp).resolve()
        drive = clone_xp_desktop(source, machine)
        hives = hive_digests(drive)
        files = fixture(drive / FIXTURE)

        computer = machine / 'computer.bmp'
        frames, _ = run(host, machine, 'travel', [
            '2.2:trace=1', '2.5:dblclick=34,15', '3.1:wait=CabinetWClass|My Computer',
            '3.9:trace=0', f'4:shot={computer}', '4.1:click=47,70', '4.5:tops=2', '4.8:key=1b',
            f'5.5:dblclick=42,49{FOLDER_VIEW}', '6.8:tops=2', '7.1:click=49,99', '8.3:tops=2',
            '8.7:click=114,99', '9.9:tops=2', '10.3:click=156,100', '11.5:tops=2',
            '11.9:click=172,127', f'12.3:type={TEST[1]}', '12.9:key=0d', '14.7:tops=2',
            '15:keydown=12', '15.1:key=25', '15.2:keyup=12', '16.5:tops=2',
            '16.9:close=My Computer', '18:tops=2', '18.4:dblclick=34,172', '19.8:tops=2',
            '20.3:menu=quit'])
        cabinets('travel', frames, [COMPUTER, DRIVE, COMPUTER, DRIVE, COMPUTER, TEST, COMPUTER,
                                     None, ('My Documents', PERSONAL)])
        grouped_tiles(frames[0], computer)
        popups = [w for w in frames[0]['windows'] if w['visible'] and w['class'] == '#32768']
        # The temporary GUID inserted while merging File is over 245px wide.
        if len(popups) != 1 or not 95 <= popups[0]['frame'][2]-popups[0]['frame'][0] < 245:
            raise AssertionError('Unexpected File menu width or unremoved merge marker')
        print('PASS XP grouped Tiles, File menu, single-cabinet Back/Forward/Up, '
              'address entry and reopening', flush=True)

        frames, _ = run(host, machine, 'pictures', [
            '2.5:dblclick=34,172', f'3.8:dblclick=241,29{FOLDER_VIEW}', '5.2:tops=2',
            f'5.6:dblclick=47,39{FOLDER_VIEW}', '7.7:tops=2', '8:click=49,99', '9.5:tops=2',
            '9.9:click=114,99', '11.8:tops=2', '12.2:key=08', '13.7:tops=2',
            '14.2:close=My Pictures', '15.4:tops=2', '16:menu=quit'])
        cabinets('pictures', frames, [PICTURES, SAMPLES, PICTURES, SAMPLES,
                                      ('My Pictures', SHARED + r'\My Pictures'), None])
        frames, _ = run(host, machine, 'music', [
            '2.5:dblclick=34,172', '3.7:type=My Mus', '4:key=0d', '5.2:tops=2',
            '5.6:type=Sample Mus', '6:key=0d', '7.6:tops=2', '8:click=156,100', '9.6:tops=2',
            '10:click=49,99', '11.3:tops=2', '11.6:menu=quit'])
        cabinets('music', frames, [MUSIC, SONGS, ('My Music', SHARED + r'\My Music'), SONGS])
        print('PASS XP keyboard and mouse folder shortcuts, personal and shared parent paths', flush=True)

        first, refreshed = (machine / name for name in ('first.bmp', 'refreshed.bmp'))
        # XP recognizes the picture folder and inserts Filmstrip above Thumbnails.
        frames, callbacks = run(host, machine, 'views', [
            '2.2:trace=1', '2.5:dblclick=34,15', '3:wait=CabinetWClass|My Computer',
            '3.7:click=172,127', f'4.1:type={TEST[1]}', '4.6:key=0d', f'5.3:wait=CabinetWClass|{FIXTURE}',
            '6.5:click=116,69', '7.2:click=137,237', '8.5:tops=2',
            '8.9:click=116,69', '9.6:click=137,220', '10.9:tops=2',
            '11.3:click=116,69', '12:click=137,203', '13.3:tops=2',
            '13.7:click=116,69', '14.4:click=137,186', '15.7:tops=2',
            '16.1:click=116,69', '16.8:click=137,169', '17.4:move=650,500',
            '19:tops=2', f'19.3:shot={first}', '19.8:key=74', '21.6:key=74',
            '23.6:tops=2', f'23.9:shot={refreshed}', '24.4:menu=quit'])
        cabinets('views', frames, [TEST] * 6)
        for state, mode in zip(frames, (1, 3, 0, 4, 0, 0), strict=True):
            view, origin = folder_view(state, mode)
            if not 0 < callbacks[view] <= 128:
                raise AssertionError('Missing or excessive XP list display callbacks')
        thumbnails(first, origin, files)
        thumbnails(refreshed, origin, files)
        if hive_digests(drive) != hives:
            raise AssertionError('Explorer modified the XP hives')
        print('PASS XP Details, List, Icons, Tiles, JPEG/PNG/BMP thumbnails, bounded callbacks and F5', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    options = parser.parse_args()
    os.umask(0o077)
    exercise(options.root.resolve(), options.host.resolve())
