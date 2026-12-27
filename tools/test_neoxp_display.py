#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise XP's installed Display Properties directly on a private APFS clone."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageStat

from test_neoxp_apps import ROOT, hive_digests, run


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    source = root / 'C'
    if source.is_symlink() or not (source / '.neoxp-standalone').is_file():
        raise ValueError('Expected a standalone XP drive')
    with tempfile.TemporaryDirectory(prefix='neoxp-xp-display-') as folder:
        machine = Path(folder).resolve()
        subprocess.run(['cp', '-cR', source, machine], check=True)
        before = hive_digests(machine / 'C')
        app = r'C:\WINDOWS\system32\rundll32.exe'
        command = rf'"{app}" shell32.dll,Control_RunDLL C:\WINDOWS\system32\desk.cpl,,0'
        dialog = '@#32770|Display Properties'

        def launch(*steps):
            log = run(host, machine, app,
                      ['0:wait=#32770|Display Properties', *steps, '19:menu=quit'],
                      expect_exit=True, command_line=command)
            if 'EXCEPTION c0000005' in log or 'dll mapped c:\\windows\\system\\' in log.lower():
                raise AssertionError('Unexpected compatibility module or guest exception')
            for name in ('desk.cpl', 'shell32.dll', 'comctl32.dll', 'themeui.dll'):
                if 'dll mapped c:\\windows\\system32\\' + name + ' ' not in log.lower():
                    raise AssertionError(f'Display Properties did not load XP {name}')
            return log

        def preview(name, expected):
            with Image.open(machine / (name + '.ppm')) as shot:
                if shot.size != expected:
                    raise AssertionError(f'Unexpected display size {shot.size}')
                screen = shot.crop((125, 91, 277, 203))
                # Both the preview and the desktop should show the actual
                # picture, upright. Selecting a picture leaves the desktop
                # unchanged until OK. Compare outside the applet window.
                pictures = machine / 'C/WINDOWS/Web/Wallpaper'
                preview_name = 'Bliss.bmp' if name in ('initial', 'cancel') else 'Autumn.jpg'
                desktop_name = 'Autumn.jpg' if name in ('saved', 'restarted') else 'Bliss.bmp'
                with Image.open(pictures / preview_name) as original:
                    if delta(screen, original.convert('RGB').resize(screen.size)) > 24:
                        raise AssertionError(f'Incorrect wallpaper preview in {name}')
                area = (460, 90, 990, 704)
                with Image.open(pictures / desktop_name) as original:
                    target = original.convert('RGB').resize(shot.size).crop(area)
                    if delta(shot.crop(area), target) > 15:
                        raise AssertionError(f'Incorrect desktop wallpaper in {name}')
                return screen

        def delta(a, b):
            return max(ImageStat.Stat(ImageChops.difference(a, b)).mean)

        # Exercise every tab, including the XP shell's Desktop page. Keep
        # the pointer outside the preview image when comparing screenshots.
        desktop = f'1:click=86,45{dialog}'
        select = f'3:click=72,310{dialog}'
        log = launch(desktop, f'2.5:shot={machine}/initial.ppm', select,
                     f'5.5:shot={machine}/changed.ppm', '6:button=Cancel')
        if ('\\system32\\shimgvw.dll ' not in log.lower() or
                '\\winsxs\\x86_microsoft.windows.gdiplus_' not in log.lower()):
            raise AssertionError('XP image processing libraries did not load')
        initial = preview('initial', (1024, 768))
        changed = preview('changed', (1024, 768))
        if delta(initial, changed) < 15:
            raise AssertionError('Wallpaper selection did not update the preview')

        launch(desktop, f'2.5:shot={machine}/cancel.ppm', select, '4.5:button=OK')
        if delta(initial, preview('cancel', (1024, 768))) > 2:
            raise AssertionError('Cancel persisted a wallpaper change')
        log = launch(desktop, f'2.5:shot={machine}/saved.ppm', f'3:click=151,45{dialog}',
                     f'4.5:click=222,45{dialog}', f'6:click=281,45{dialog}', '7:tops=2',
                     f'7.5:click=133,329{dialog}', '9:button=Apply',
                     '10:wait=#32770|Monitor Settings', '11:button=Yes', '13:button=OK')
        if (delta(changed, preview('saved', (1024, 768))) > 2 or
                'Monitor Settings reached' not in log or 'input button=Yes' not in log):
            raise AssertionError('Wallpaper persistence or resolution confirmation failed')
        launch(desktop, f'2.5:shot={machine}/restarted.ppm', '3:button=Cancel')
        if delta(changed, preview('restarted', (1152, 864))) > 2:
            raise AssertionError('Wallpaper changed across a display resize')
        if hive_digests(machine / 'C') != before:
            raise AssertionError('Display Properties changed the source NT hives')
        print('PASS XP-only Display Properties, JPEG preview and wallpaper, Cancel, Apply, confirmation and restart')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
