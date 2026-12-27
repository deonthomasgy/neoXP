#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Change the resolution in Display Properties on an isolated macOS profile.

Run with build/analysis-venv/bin/python. All input goes to dummy SDL displays.
Exercise all pages of XP Display Properties, including Apply and confirmation.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageStat

import import_xp
from test_neoxp_desktop import ROOT, run_desktop


def check_frame(path, size):
    with Image.open(path) as shot:
        if shot.size != size:
            raise AssertionError(f'{path.name} has size {shot.size}, expected {size}')
        # Ignore the icons, clock and taskbar. A blank or stale dialog must
        # not be mistaken for Explorer having repainted the desktop.
        center = shot.crop((180, 90, size[0] - 60, size[1] - 70))
        if max(ImageStat.Stat(center).stddev) < 20:
            raise AssertionError('The desktop did not repaint')
        return center


def exercise(root, support, host, classic):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    import_xp.check_xp(root / 'C')
    with tempfile.TemporaryDirectory(prefix='neoxp-resolution-') as folder:
        machine = Path(folder).resolve()
        for name in ('C', 'Runtime'):
            source = root / name
            if not source.is_dir() or source.is_symlink():
                raise ValueError(f'Expected an imported {name} directory')
            subprocess.run(['cp', '-cR', source, machine], check=True)
        import_xp.compatibility_registry(support, machine / 'C')

        def run(steps, args=()):
            return run_desktop(host, machine, ['0:wait=Shell_TrayWnd', *steps], args, classic=classic)

        initial, resized, restart, override = [machine / (name + '.ppm') for name in
                                               ('initial', 'resized', 'restart', 'override')]
        dialog = '@#32770|Display Properties'
        log = run([
            '1.5:menu=describe', '2:menu=settings', f'3:shot={initial}',
            '3.5:rclick=450,200', '4:click=493,366', '4.1:wait=#32770|Display Properties',
            f'5:click=36,41{dialog}', f'6:click=304,41{dialog}',
            f'7:click=133,329{dialog}', '9:button=Apply', '10:wait=#32770|Monitor Settings',
            '11:idle=750', '12:button=Yes',
            f'13.5:click=174,41{dialog}', '13.5:idle=650', f'14.5:click=242,41{dialog}',
            '14.5:idle=650', '15.5:button=OK', '16:idle=1000',
            '17:move=60,50', '18:tops=1', f'19:shot={resized}', '20:menu=quit',
        ])
        for item in ('neoXP > About neoXP', 'neoXP > Settings', 'neoXP > Quit neoXP',
                     'Pause when neoXP loses focus', 'View > Seamless'):
            if 'HOST menu-item ' not in log or item not in log:
                raise AssertionError(f'Missing menu item {item}')
        if any(label in log for label in ('About Neo98', 'Game machines >', 'Microphone in Windows')):
            raise AssertionError('Unexpected machine controls in the XP menu')
        if f'preferences Machine folder: {machine}' not in log:
            raise AssertionError('Settings did not show the active XP profile')
        if ('Monitor Settings reached' not in log or 'EXCEPTION c0000005' in log or
                r'dll mapped c:\windows\system32\desk.cpl ' not in log.lower() or
                r'dll mapped c:\windows\system32\themeui.dll ' not in log.lower()):
            raise AssertionError('Display Properties did not apply the requested changes')
        check_frame(initial, (1024, 768))
        changed = check_frame(resized, (1152, 864))
        run([f'4:shot={restart}', '5:menu=quit'])
        restored = check_frame(restart, (1152, 864))
        if max(ImageStat.Stat(ImageChops.difference(changed, restored)).mean) > 5:
            raise AssertionError('The resized desktop differs from the one after relaunch')
        run([f'4:shot={override}', '5:menu=quit'], ('--desktop', '1280x1024'))
        check_frame(override, (1280, 1024))
        # Even a manually configured window size must allow --seamless.
        settings = machine / 'settings/settings.ini'
        settings.parent.mkdir(exist_ok=True)
        settings.write_text('desktop = 1280x1024\n')
        log = run(['3:menu=describe', '4:menu=quit'], ('--seamless',))
        if 'HOST seamless overlay=' not in log or 'desktop 1280x1024 offered' in log:
            raise AssertionError('The saved window size overrode --seamless')
        print('PASS XP menus, display mode, settings notification, redraw, restart and overrides')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP')
    parser.add_argument('--support', type=Path, default=Path.home() / 'NeoMe/C')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    parser.add_argument('--classic', action='store_true')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.support.resolve(), args.host.resolve(), args.classic)
