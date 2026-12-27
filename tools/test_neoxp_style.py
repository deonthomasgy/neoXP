#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise XP Appearance and Themes on an isolated Mac profile."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageStat

import import_xp
from test_neoxp_desktop import ROOT, check_wallpaper, run_desktop


def exercise(root, support, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    import_xp.check_xp(root / 'C')
    with tempfile.TemporaryDirectory(prefix='neoxp-style-') as folder:
        machine = Path(folder).resolve()
        for name in ('C', 'Runtime'):
            source = root / name
            if not source.is_dir() or source.is_symlink():
                raise ValueError(f'Expected an imported {name} directory')
            subprocess.run(['cp', '-cR', source, machine], check=True)
        import_xp.compatibility_registry(support, machine / 'C')

        def session(luna, action=None, *, themes=False):
            desktop, before, after = (machine / f'{key}.ppm' for key in ('bar', 'before', 'after'))
            for image in (desktop, before, after):
                image.unlink(missing_ok=True)
            steps = ['0:wait=Shell_TrayWnd', f'2:shot={desktop}']
            if action:
                dialog = '@#32770|Display Properties'
                # The native Classic caption is seven pixels shorter.
                steps += ['2.5:rclick=450,200', '3:click=493,366',
                          '3.1:wait=#32770|Display Properties',
                          f'4:click={39 if themes else 239},41{dialog}', f'5:shot={before}']
                if themes:
                    # The built-in themes precede Browse, even when a
                    # Modified Theme entry is present at the top.
                    steps += [f'5.3:click=204,{136 if luna else 129}{dialog}',
                              '5.8:key=23', '6:key=26']
                    if not luna:
                        steps.append('6.2:key=26')
                else:
                    steps += [f'5.3:click=210,{298 if luna else 291}{dialog}',
                              '5.8:key=24' if luna else '5.8:key=23']
                steps += ['6.5:key=0d', f'7.3:shot={after}', f'7.6:button={action}']
                if action != 'Cancel':
                    steps += ['8:wait=#32770|Visual Style', '9:click=146,96@#32770|Visual Style']
                    if action == 'Apply':
                        steps.append('10:button=OK')
                steps += ['11:tops=1', '11.5:menu=quit']
            else:
                steps.append('3:menu=quit')
            log = run_desktop(host, machine, steps)
            expected = 'Windows XP (Luna Blue)' if luna else 'Classic'
            if 'neoXP visual style: ' + expected not in log or 'EXCEPTION c0000005' in log:
                raise AssertionError(f'Failed to start {expected}')
            # Appearance changes only the visual style. Selecting an
            # entire Classic theme also clears the desktop picture.
            if luna or not themes:
                check_wallpaper(desktop, machine / 'C/WINDOWS/Web/Wallpaper/Bliss.bmp')
            else:
                with Image.open(desktop) as shot:
                    if max(ImageStat.Stat(shot.crop((180, 75, 440, 620))).stddev) > 1:
                        raise AssertionError('Classic theme did not clear the wallpaper')
            with Image.open(desktop) as shot:
                r, g, b = ImageStat.Stat(shot.crop((360, 749, 640, 763))).mean[:3]
                if not (b > r + 90 if luna else min(r, g, b) > 120 and max(r, g, b)-min(r, g, b) < 28):
                    raise AssertionError(f'Unexpected taskbar for {expected}')
            if not action:
                return
            if (r'dll mapped c:\windows\system32\themeui.dll ' not in log.lower() or
                    'title=Display Properties' in log or 'title=Error' in log or
                    ('Visual Style reached' in log) != (action != 'Cancel')):
                raise AssertionError(f'Display Properties did not complete {action}')
            with Image.open(before) as old, Image.open(after) as new:
                preview = (75, 200, 280, 344) if themes else (75, 110, 380, 262)
                delta = ImageChops.difference(old, new).crop(preview)
                if max(ImageStat.Stat(delta).mean) < 10:
                    raise AssertionError('Theme or appearance preview did not change')

        session(True, 'Cancel')
        session(True, 'Apply')
        session(False, 'OK')
        session(True, 'Cancel', themes=True)
        session(True, 'Apply', themes=True)
        session(False, 'OK', themes=True)
        session(True)
        print('PASS XP Appearance, Themes, wallpaper, Cancel, Apply, OK and Classic/Luna restart')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP')
    parser.add_argument('--support', type=Path, default=Path.home() / 'NeoMe/C')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.support.resolve(), args.host.resolve())
