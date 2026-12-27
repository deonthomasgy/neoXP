#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise Explorer, folders, Properties and application launches on a fresh XP-only APFS clone."""
import argparse
import os
from pathlib import Path
import tempfile

from host_window_lists import tops, window
from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import COMCTL_V6, FOLDER_VIEW, check_wallpaper, clone_xp_desktop, run_desktop
from test_neoxp_explorer import check_tile_hover, panel_layout, start_item, tile_center
from test_neoxp_launch import EXPLORER


def check_recent_arrow(menu, hover, places):
    from PIL import Image

    # The wrong font draws an ordinary digit 8 in this cell. A submenu
    # arrow has a solid left edge and tapers symmetrically to the right.
    _, top, right, _ = places
    center = top + tile_center(1, True)
    for shot, ink in ((menu, (10, 36, 106)), (hover, (255, 255, 255))):
        with Image.open(shot) as image:
            rows = [[x for x in range(right - 14, right - 2) if image.getpixel((x, y))[:3] == ink]
                    for y in range(center - 6, center + 7)]
        rows = [r for r in rows if r]
        if len(rows) < 5 or len(rows) % 2 == 0:
            raise AssertionError('Missing Recent Documents submenu arrow')
        left = rows[0][0]
        for i, row in enumerate(rows):
            if row != list(range(left, left + min(i + 1, len(rows) - i))):
                raise AssertionError('Recent Documents did not show a solid right-pointing arrow')


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    source = root / 'C'
    if source.is_symlink() or not (source / '.neoxp-standalone').is_file():
        raise ValueError('Expected the standalone XP drive')
    with tempfile.TemporaryDirectory(prefix='neoxp-explorer-only-') as temp:
        machine = Path(temp).resolve()
        drive = clone_xp_desktop(source, machine)
        before = hive_digests(drive)
        desk, menu = machine / 'desktop.bmp', machine / 'menu.bmp'

        def run(*steps):
            log = run_desktop(host, machine, ['0:wait=Shell_TrayWnd', *steps],
                              ('--desktop', '1024x768', '--exe', EXPLORER))
            if 'registry starts from XP SYSTEM and SOFTWARE' not in log:
                raise AssertionError('XP hives did not load')
            if any(s in log.lower() for s in ('exception c0000005', 'unimplemented api ',
                    'dll mapped c:\\windows\\system\\', '\\command\\start.exe', '\\windows\\neo98hw.exe')):
                raise AssertionError('Unexpected compatibility module or guest failure')
            for name in ('shell32', 'shlwapi', 'browseui', 'shdocvw', 'msvcrt'):
                if f'dll mapped c:\\windows\\system32\\{name}.dll ' not in log.lower():
                    raise AssertionError(f'XP Explorer did not load {name}')
            if COMCTL_V6.lower() not in log.lower():
                raise AssertionError('Explorer did not load the XP SP3 version 6 common controls')
            return log

        pin, place, recent = (machine / (name + '.bmp') for name in ('pin', 'place', 'recent'))
        log = run(f'2.5:shot={desk}', '3:click=22,752', '3.2:wait=DV2ControlHost|Start Menu',
                  '4:tops=2', f'4.3:shot={menu}', f'4.5:move={start_item("Calculator")}',
                  f'4.7:shot={pin}', f'4.9:move={start_item("My Computer")}',
                  f'5.1:shot={place}', f'5.3:move={start_item("Recent Documents")}',
                  f'5.5:shot={recent}', '6.4:tops=1', '6.7:menu=quit')
        check_wallpaper(desk, drive / 'WINDOWS/Web/Wallpaper/Bliss.bmp')
        pins, places, programs, _ = panel_layout(log, menu, tiles=True)
        check_tile_hover(menu, pin, pins, 0, places=False)
        check_tile_hover(menu, place, places, 4, places=True)
        check_recent_arrow(menu, recent, places)
        if not any(w['visible'] and w['class'] == 'BaseBar' for w in tops(log)[-1]['windows']):
            raise AssertionError('Recent Documents hover did not open a submenu')
        print('PASS XP-only Explorer, wallpaper, 14 Start icons, hover colors and submenu arrow', flush=True)
        for pin, klass, title in (('Calculator', 'SciCalc', 'Calculator'),
                                  ('Minesweeper', 'Minesweeper', 'Minesweeper'),
                                  ('Notepad', 'Notepad', 'Untitled - Notepad')):
            log = run('2.5:click=22,752', '3:wait=DV2ControlHost|Start Menu',
                      f'3.6:click={start_item(pin, pins)}', f'4:wait={klass}|{title}',
                      '5:tops=1', '6:menu=quit')
            frame = tops(log)[-1]
            if not (window(frame, klass) or {}).get('visible') or (window(frame, 'DV2ControlHost') or {}).get('visible'):
                raise AssertionError(f'XP Start did not open {title} and dismiss the menu')
            if 'CreateProcess application=' not in log:
                raise AssertionError('The pin did not use the XP shell shortcut handler')
            print(f'PASS standalone Start > {title}', flush=True)
        # The shared Games folder and the user menu merge at the same
        # MenuSite. Use the English Games and Minesweeper mnemonics so
        # merged entries can change the height of either Programs menu.
        left, top, right, bottom = programs
        log = run('2.5:click=22,752', '3:wait=DV2ControlHost|Start Menu',
                  f'3.8:click={(left+right)//2},{(top+bottom)//2}', '4.9:key=47',
                  '6:tops=2', '6.5:key=4d',
                  '7.6:wait=Minesweeper|Minesweeper', '8.7:tops=1', '9.5:menu=quit')
        menus, target = tops(log)
        if (sum(w['class'] == 'BaseBar' and w['visible'] for w in menus['windows']) < 2 or
                any(w['visible'] and w['class'] in ('DV2ControlHost', 'BaseBar') for w in target['windows']) or
                not (window(target, 'Minesweeper') or {}).get('visible') or
                log.lower().count(r'createprocess application="c:\windows\system32\winmine.exe"') != 1):
            raise AssertionError('Shared All Programs shortcut did not launch once and close its menus')
        print('PASS standalone All Programs > Games > Minesweeper via XP Shell Link', flush=True)
        # Explorer hosts the actual Run dialog. A rejected command returns
        # focus to its edit control, and Enter must launch exactly once.
        log = run('2.5:click=22,752', '3:wait=DV2ControlHost|Start Menu',
                  f'3.7:click={start_item("Run", places)}', '4.7:wait=#32770|Run',
                  '5.5:type=unknown', '5.9:key=0d', '6.5:wait=#32770|unknown',
                  '7:tops=1', '7.6:key=0d', '8.1:tops=1', '8.6:type=calc', '9.1:key=0d',
                  '10:wait=SciCalc|Calculator', '10.4:tops=1', '11:menu=quit')
        notice, retry, desktop = tops(log)
        for state, title in ((notice, 'unknown'), (retry, 'Run')):
            dialog = window(state, '#32770')
            if not dialog or dialog['title'] != title or dialog['id'] != state['foreground']:
                raise AssertionError('Unexpected keyboard focus in Run')
        if (log.lower().count(r'createprocess application="c:\windows\system32\calc.exe"') != 1
                or not (window(desktop, 'SciCalc') or {}).get('visible')
                or any(w['title'] == 'Run' and w['visible'] for w in desktop['windows'])):
            raise AssertionError('Run must open only Calculator and dismiss its dialog')
        print('PASS standalone Run, invalid command, keyboard retry and Calculator', flush=True)
        # WINVER uses the service pack's own About resource. This is a
        # separate entry point from the Explorer Help menu.
        log = run('2.5:click=22,752', '3:wait=DV2ControlHost|Start Menu',
                  '3.7:key=52', '4.7:wait=#32770|Run', '5.5:type=winver', '6:key=0d',
                  '7:wait=#32770|About Windows', '8:tops=2', '9:key=0d', '10:tops=1', '11:menu=quit')
        about, closed = tops(log)
        version = window(about, '#32770')
        if (not version or version['title'] != 'About Windows' or version['id'] != about['foreground']
                or 'title=Version 5.1 (Build 2600' not in log or 'Service Pack 3)' not in log
                or log.lower().count(r'createprocess application="c:\windows\system32\winver.exe"') != 1
                or window(closed, '#32770') or not (window(closed, 'Shell_TrayWnd') or {}).get('visible')):
            raise AssertionError('XP WINVER did not open and dismiss About Windows')
        print('PASS standalone Run > winver and XP About Windows', flush=True)
        log = run('2.5:click=22,752', '3:wait=DV2ControlHost|Start Menu',
                  f'3.7:click={start_item("My Computer", places)}',
                  '4.3:wait=CabinetWClass|My Computer', '5.3:tops=1',
                  f'6.2:dblclick=42,49{FOLDER_VIEW}', '7:wait=CabinetWClass|neoXP (C:)',
                  '8:tops=1', '9:menu=quit')
        for frame, title in zip(tops(log), ('My Computer','neoXP (C:)'), strict=True):
            if not any(w['visible'] and w['class'] == 'CabinetWClass' and w['title'] == title
                       for w in frame['windows']):
                raise AssertionError('Missing folder window for ' + title)
        print('PASS standalone My Computer and neoXP (C:)', flush=True)
        for y, name in ((172, 'My Documents'), (15, 'My Computer')):
            log = run(f'2.7:dblclick=34,{y}', f'3.7:wait=CabinetWClass|{name}', '5:tops=1', '6:menu=quit')
            folders = [w['title'] for w in tops(log)[-1]['windows'] if w['visible'] and w['class'] == 'CabinetWClass']
            if folders != [name]:
                raise AssertionError('Desktop activation did not open exactly one ' + name)
        print('PASS standalone desktop folder activation', flush=True)
        # Both context menus dispatch a fully qualified shell32 path via
        # the installed XP RunDLL32. Open each from a single shell session.
        changed, restored = machine / 'changed.bmp', machine / 'restored.bmp'
        autumn = drive / 'WINDOWS/Web/Wallpaper/Autumn.jpg'
        log = run('2.8:rclick=34,15', '3.4:key=26', '3.6:key=0d', '4.3:wait=#32770|System Properties',
                  '5:tops=2', '5.5:click=174,45@#32770|System Properties', '6.5:tops=2', '7:key=1b',
                  '8:rclick=420,200', '8.6:key=26', '8.8:key=0d', '9.8:wait=#32770|Display Properties',
                  '10.8:tops=2', '11:click=93,45@#32770|Display Properties', '12.4:tops=2',
                  '13.5:click=72,310@#32770|Display Properties', '16:button=OK',
                  '17:move=57,14', f'19:shot={changed}', '20:menu=quit')
        for field in ('Microsoft Windows XP', 'Professional', 'Version 2002', 'Service Pack 3',
                      '&Device Manager', 'Hardware &Profiles', 'Display Properties'):
            if 'title=' + field not in log:
                raise AssertionError('Missing XP Properties field ' + field)
        for module in ('sysdm.cpl', 'netid.dll', 'msvcp60.dll', 'desk.cpl', 'themeui.dll'):
            if 'dll mapped c:\\windows\\system32\\' + module + ' ' not in log.lower():
                raise AssertionError('Missing XP Control Panel module ' + module)
        if '0 bytes of RAM' in log or 'Unknown Intel P6 processor' in log:
            raise AssertionError('XP could not read the virtual hardware')
        print('PASS standalone System Properties and Display Properties from Explorer', flush=True)
        # Explorer owns the icon view. The entire desktop must refresh after
        # OK, including the part that the dialog never covered.
        check_wallpaper(changed, autumn)
        run(f'3:shot={restored}', '4:menu=quit')
        check_wallpaper(restored, autumn)
        print('PASS standalone JPEG wallpaper through Explorer, live refresh and restart', flush=True)
        if hive_digests(drive) != before or (machine / 'Runtime').exists():
            raise AssertionError('XP Explorer changed the NT hives or added a Runtime directory')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
