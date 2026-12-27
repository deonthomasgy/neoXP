#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Start Explorer from a fresh XP-only APFS clone and activate its pins."""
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
            for name in ('shell32', 'shlwapi', 'comctl32', 'browseui', 'shdocvw'):
                if f'dll mapped c:\\windows\\system32\\{name}.dll ' not in log.lower():
                    raise AssertionError(f'XP Explorer did not load {name}')
            return log

        log = run(f'2.5:shot={desk}', '3:click=22,752', '3.2:wait=DV2ControlHost|Start Menu',
                  '4:tops=2', f'4.3:shot={menu}', '5:menu=quit')
        check_wallpaper(desk, drive / 'WINDOWS/Web/Wallpaper/Bliss.bmp')
        pins, _, _, _ = panel_layout(log, menu)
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
        if hive_digests(drive) != before or (machine / 'Runtime').exists():
            raise AssertionError('XP Explorer changed the NT hives or added a Runtime directory')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
