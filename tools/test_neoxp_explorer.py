#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Drive XP Explorer via SDL's dummy display in an APFS clone of an imported profile."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def children(log, klass, title=''):
    pattern = (r'^NEO98 HOST child id=\w+ visible=1 frame=(-?\d+),(-?\d+),(-?\d+),(-?\d+) '
               r'.*? class=' + re.escape(klass) + r' title=' + re.escape(title) + r'$')
    return sorted(tuple(map(int, frame)) for frame in re.findall(pattern, log, re.M))


PINS = ('Calculator', 'Minesweeper', 'Pinball', 'Notepad')
PLACES = ('My Documents', 'Recent Documents', 'My Pictures', 'My Music', 'My Computer',
          'Control Panel', 'Printers and Faxes', 'Help and Support', 'Search', 'Run')


def tile_center(row, places):
    # SP3's Luna Start panel groups Places after My Computer and Printers.
    # v6 tiles have 36/26 pixels of content and four pixels between rows.
    if places:
        return 13 + 30 * row + 8 * ((row >= 5) + (row >= 7))
    return 18 + 40 * row


def start_item(name, bounds=None):
    """Center a click on a standalone Luna tile. Default to the 1024x768 fixture."""
    places = name in PLACES
    row = (PLACES if places else PINS).index(name)
    x, y = bounds[:2] if bounds else (196 if places else 8, 349)
    return f'{x+55},{y+tile_center(row, places)}'


def panel_layout(log, shot, *, tiles=False):
    from PIL import Image

    if 'class=DV2ControlHost title=Start Menu' not in log:
        raise AssertionError('Missing XP Start panel')
    hosts = children(log, 'DesktopSFTBarHost')
    if len(hosts) != 2:
        raise AssertionError('Expected two Start menu columns')
    views = children(log, 'SysListView32')
    lists = []
    for left, top, right, bottom in hosts:
        matches = [v for v in views if left <= v[0] < v[2] <= right and top <= v[1] < v[3] <= bottom]
        if len(matches) != 1:
            raise AssertionError('Missing Start menu list view')
        lists.append(matches[0])
    # A missing icon and repeated generic placeholders both fail this check.
    # The legacy report view keeps just one pixel between rows.
    with Image.open(shot) as image:
        for (x, y, right, bottom), size, count in zip(lists, (32, 24), (len(PINS), len(PLACES))):
            places = size == 24
            rows = set()
            for i in range(count):
                top = y + (tile_center(i, places) - size // 2 if tiles else i * (size + 1))
                if top + size > bottom:
                    raise AssertionError('A Start menu list was clipped')
                if tiles:
                    # A report view can leave the Luna blue margin visible
                    # while clearing every row itself to white.
                    label = image.crop((x + 40, top, right - 2, top + size)).convert('RGB')
                    colors = {rgb: n for n, rgb in label.getcolors(label.width * size)}
                    background = (211, 229, 250) if places else (255, 255, 255)
                    ink = (10, 36, 106) if places else (55, 55, 56)
                    if colors.get(background, 0) < label.width * size // 2 or colors.get(ink, 0) < 16:
                        raise AssertionError(f'Missing Luna background or text on Start row {i + 1}')
                row = tuple(image.getpixel((x + u, top + v))[:3]
                            for v in range(1, size) for u in range(1, size))
                if len(set(row)) < 12 or row in rows:
                    raise AssertionError(f'Missing or repeated Start menu icon on row {i + 1}')
                rows.add(row)
    return (lists[0], lists[1], children(log, 'Button', 'All &Programs')[0],
            children(log, 'MSTaskSwWClass', 'Running Applications')[0])


def check_tile_hover(menu, hover, bounds, row, *, places):
    from PIL import Image

    x, top, right, _ = bounds
    size = 24 if places else 32
    y = top + tile_center(row, places) - size // 2
    with Image.open(menu) as before, Image.open(hover) as after:
        # Changing the background must leave the opaque icon interior
        # intact. A spurious alpha channel tints it with the highlight.
        icon = (x + 4, y, x + 4 + size, y + size)
        idle, hot = (image.crop(icon).convert('RGB') for image in (before, after))
        stable = sum(idle.getpixel((u, v)) == hot.getpixel((u, v))
                     for u in range(size) for v in range(size))
        blue = (49, 106, 197)
        if stable < size * size // 4 or after.getpixel((x + 2, y + size // 2))[:3] != blue:
            raise AssertionError('Start menu hover lost the icon or its highlight')
        label = after.crop((x + 40, y, right - 2, y + size)).convert('RGB')
        colors = {rgb: n for n, rgb in label.getcolors(label.width * size)}
        if colors.get(blue, 0) < label.width * size // 2 or colors.get((255, 255, 255), 0) < 32:
            raise AssertionError('Missing white-on-blue Start selection')


def task_color(shot, taskbar):
    from PIL import Image

    # The underlying toolbar can respond to clicks while the parent paints
    # over a task. Require both a readable label and a Luna blue interior.
    x, y = taskbar[:2]
    with Image.open(shot) as image:
        icon = image.crop((x + 5, y + 7, x + 22, y + 23)).convert('RGB')
        if icon.getcolors(maxcolors=24) is not None:
            raise AssertionError(f'{shot.name} has no My Computer task icon')
        text = image.crop((x + 26, y + 5, x + 115, y + 22)).convert('RGB')
        if sum(min(text.getpixel((i, j))) > 225 for i in range(text.width) for j in range(text.height)) < 40:
            raise AssertionError(f'{shot.name} has no visible My Computer task label')
        r, g, b = image.getpixel((x + 123, y + 12))[:3]
        if b < 110 or b < r + 65 or b < g + 40:
            raise AssertionError(f'{shot.name} lost its Luna button background')
        if image.getpixel((x + 123, y + 3))[0] > 150:
            raise AssertionError(f'{shot.name} has a classic fill above the task button')
        return b


def exercise(root, host):
    import import_xp
    from host_window_lists import tops, window
    from test_neoxp_desktop import run_desktop

    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    import_xp.check_xp(root / 'C')
    with tempfile.TemporaryDirectory(prefix='neoxp-explorer-') as folder:
        machine = Path(folder).resolve()
        for name in ('C', 'Runtime', 'C.registry'):
            source = root / name
            if source.is_symlink() or not (source.is_file() if name == 'C.registry' else source.is_dir()):
                raise ValueError(f'Expected an imported {name}')
            subprocess.run(['cp', '-c' if name == 'C.registry' else '-cR', source, machine], check=True)
        import_xp.install_shortcuts(machine / 'C', upgrade=True)

        def start(*steps):
            return run_desktop(host, machine, [
                '0:wait=Shell_TrayWnd', '3:click=22,753', '3.2:wait=DV2ControlHost|Start Menu',
                *steps,
            ])

        shot = machine / 'start.bmp'
        log = start('4:tops=2', f'4.5:shot={shot}', '5:menu=quit')
        pins, places, programs, taskbar = panel_layout(log, shot)
        print('PASS XP Start menu and both lists of icons', flush=True)

        def select(row):
            return f'4:click={places[0]+40},{places[1]+25*row+12}'

        def opened(log, klass, title):
            windows = tops(log)
            if not windows or not any(w['visible'] and w['class'] == klass and w['title'] == title
                                      for w in windows[-1]['windows']):
                raise AssertionError('Expected a visible ' + title + ' window')

        task = f'click={taskbar[0]+38},{(taskbar[1]+taskbar[3])//2}'
        active, hidden, restored = (machine / (name + '.bmp') for name in ('active','minimized','restored'))
        log = start(select(4), '5:wait=CabinetWClass|My Computer', '6:tops=1',
                    f'6.3:shot={active}', f'7:{task}', '8:tops=1', f'8.3:shot={hidden}',
                    f'9:{task}', '10:tops=1', f'10.3:shot={restored}', '11:menu=quit')
        frames = [window(state, 'CabinetWClass') for state in tops(log)]
        if len(frames) != 3 or not all(frames):
            raise AssertionError('Task button did not retain My Computer')
        minimized = [bool(frame['style'] & 0x20000000) for frame in frames]
        if minimized != [False, True, False]:
            raise AssertionError('Task button did not minimize and restore My Computer')
        if task_color(hidden, taskbar) <= max(task_color(active, taskbar), task_color(restored, taskbar)):
            raise AssertionError('The active task button should appear pressed')
        print('PASS My Computer, taskbar minimize and restore', flush=True)

        log = start(f'4:click={pins[0]+45},{pins[1]+3*33+16}', '5:wait=Notepad|Untitled - Notepad',
                    '6:tops=1', '7:menu=quit')
        opened(log, 'Notepad', 'Untitled - Notepad')
        left, top, right, bottom = programs
        log = start(f'4:click={(left+right)//2},{(top+bottom)//2}', f'5:move={right+22},{top+8}',
                    f'7:click={right+114},{top+30}', '8:wait=SciCalc|Calculator',
                    '9:tops=1', '10:menu=quit')
        opened(log, 'SciCalc', 'Calculator')
        print('PASS pinned Notepad and All Programs > Accessories > Calculator', flush=True)

        for row, klass, title in [(7, 'HH Parent', 'Windows XP Professional Help'),
                                  (8, 'CabinetWClass', 'Search Results')]:
            log = start(select(row), f'5:wait={klass}|{title}', '7:tops=1', '8:menu=quit')
            opened(log, klass, title)
        log = start(select(9), '5:wait=#32770|Run', '6:type=calc', '7:key=0d',
                    '8:wait=SciCalc|Calculator', '9:tops=1', '10:menu=quit')
        opened(log, 'SciCalc', 'Calculator')
        print('PASS offline XP Help, Search and Run > calc', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
