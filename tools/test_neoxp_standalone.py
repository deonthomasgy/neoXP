#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise Explorer, folders, Properties and application launches on a fresh XP-only APFS clone."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from host_window_lists import tops, window
from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import check_wallpaper, run_desktop
from test_neoxp_explorer import panel_layout
from test_neoxp_launch import EXPLORER


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    source = root / 'C'
    if source.is_symlink() or not (source / '.neoxp-standalone').is_file():
        raise ValueError('Expected the standalone XP drive')
    with tempfile.TemporaryDirectory(prefix='neoxp-explorer-only-') as temp:
        machine = Path(temp).resolve()
        subprocess.run(['cp', '-cR', source, machine], check=True)
        drive = machine / 'C'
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
            for name in ('shell32', 'shlwapi', 'comctl32', 'browseui', 'shdocvw', 'msvcrt'):
                if f'dll mapped c:\\windows\\system32\\{name}.dll ' not in log.lower():
                    raise AssertionError(f'XP Explorer did not load {name}')
            return log

        log = run(f'2.5:shot={desk}', '3:click=22,752', '3.2:wait=DV2ControlHost|Start Menu',
                  '4:tops=2', f'4.3:shot={menu}', '5:menu=quit')
        check_wallpaper(desk, drive / 'WINDOWS/Web/Wallpaper/Bliss.bmp')
        pins, places, _, _ = panel_layout(log, menu)
        print('PASS XP-only Explorer, XP shell libraries, wallpaper, two columns and 14 Start icons', flush=True)
        for row, klass, title in ((0, 'SciCalc', 'Calculator'), (1, 'Minesweeper', 'Minesweeper'),
                                  (3, 'Notepad', 'Untitled - Notepad')):
            log = run('2.5:click=22,752', '3:wait=DV2ControlHost|Start Menu',
                      f'3.6:click={pins[0]+55},{pins[1]+row*33+16}', f'4:wait={klass}|{title}',
                      '5:tops=1', '6:menu=quit')
            frame = tops(log)[-1]
            if not (window(frame, klass) or {}).get('visible') or (window(frame, 'DV2ControlHost') or {}).get('visible'):
                raise AssertionError(f'XP Start did not open {title} and dismiss the menu')
            print(f'PASS standalone Start > {title}', flush=True)
        # Explorer hosts the actual Run dialog. A rejected command returns
        # focus to its edit control, and Enter must launch exactly once.
        log = run('2.5:click=22,752', '3:wait=DV2ControlHost|Start Menu',
                  f'3.7:click={places[0]+40},{places[1]+9*25+12}', '4.7:wait=#32770|Run',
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
        log = run('2.5:click=22,752', '3:wait=DV2ControlHost|Start Menu',
                  f'3.7:click={places[0]+40},{places[1]+4*25+12}',
                  '4.3:wait=CabinetWClass|My Computer', '5.3:tops=1',
                  '6.2:dblclick=70,149', '7:wait=CabinetWClass|Local Disk (C:)',
                  '8:tops=1', '9:menu=quit')
        for frame, title in zip(tops(log), ('My Computer','Local Disk (C:)'), strict=True):
            if not any(w['visible'] and w['class'] == 'CabinetWClass' and w['title'] == title
                       for w in frame['windows']):
                raise AssertionError('Missing folder window for ' + title)
        print('PASS standalone My Computer and Local Disk (C:)', flush=True)
        for y, name in ((94,'My Documents'), (257,'My Computer')):
            log = run(f'2.7:dblclick=34,{y}', f'3.7:wait=CabinetWClass|{name}', '5:tops=1', '6:menu=quit')
            folders = [w['title'] for w in tops(log)[-1]['windows'] if w['visible'] and w['class'] == 'CabinetWClass']
            if folders != [name]:
                raise AssertionError('Desktop activation did not open exactly one ' + name)
        print('PASS standalone desktop folder activation', flush=True)
        # Both context menus dispatch a fully qualified shell32 path via
        # the installed XP RunDLL32. Open each from a single shell session.
        log = run('2.8:rclick=34,257', '3.6:click=78,370', '4.3:wait=#32770|System Properties',
                  '5:tops=2', '5.5:click=174,45@#32770|System Properties', '6.5:tops=2', '7:key=1b',
                  '8:rclick=420,200', '8.8:click=476,211', '9.8:wait=#32770|Display Properties',
                  '10.8:tops=2', '11:click=93,45@#32770|Display Properties', '12.4:tops=2',
                  '13.5:key=1b', '14.5:menu=quit')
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
        if hive_digests(drive) != before or (machine / 'Runtime').exists():
            raise AssertionError('XP Explorer changed the NT hives or added a Runtime directory')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
