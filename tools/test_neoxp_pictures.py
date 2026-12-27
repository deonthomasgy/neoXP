#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Launch the installed XP Picture and Fax Viewer from an isolated Explorer."""
import argparse
import os
from pathlib import Path
import re
import tempfile

from PIL import Image

from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import clone_xp_desktop
from test_neoxp_desktop_commands import desktop, foreground, visible
from test_neoxp_folders import fixture


FOLDER = 'Viewer Fixture'
VIEWER = 'ShImgVw:CPreviewWnd'
ZOOM = re.compile(r'^NEO98 HOST child id=\w+ visible=1 frame=(-?\d+),(-?\d+),(-?\d+),(-?\d+) '
                  r'.*? class=ShImgVw:CZoomWnd ', re.M)


def picture(frame, piece, shot, source):
    foreground(frame, VIEWER)
    window, = visible(frame, VIEWER)
    names = (source.stem, source.name)
    if window['title'] not in [name + ' - Windows Picture and Fax Viewer' for name in names]:
        raise AssertionError('Wrong image in the XP viewer')
    rectangle, = ZOOM.findall(piece)
    left, top, right, bottom = map(int, rectangle)
    # The viewer centers these small pictures at actual size. Sample the
    # middle of all six blocks to catch a stale, mirrored or blank image.
    with Image.open(shot) as screen, Image.open(source) as expected:
        for y in (25, 75):
            for x in (25, 75, 125):
                at = ((left+right-expected.width)//2+x, (top+bottom-expected.height)//2+y)
                pixel = screen.getpixel(at)[:3]
                if max(abs(a-b) for a, b in zip(pixel, expected.getpixel((x, y)))) > 12:
                    raise AssertionError('Wrong picture pixels in ' + shot.name)


def check(host, machine, files):
    shots = [machine / f'picture-{n}.bmp' for n in range(5)]
    log, frames = desktop(host, machine,
        '2.5:dblclick=34,15', '3.1:wait=CabinetWClass|My Computer',
        '3.7:click=172,127', f'4.1:type=C:\\{FOLDER}', '4.7:key=0d', f'5.4:wait=CabinetWClass|{FOLDER}',
        '6.4:tops=3', '6.8:dblclick=272,171', '9.8:tops=3', f'10:shot={shots[0]}',
        '10.3:key=27', '11.5:tops=2', f'11.7:shot={shots[1]}',
        '12:key=27', '13.2:tops=2', f'13.4:shot={shots[2]}',
        '13.7:keydown=12', '13.8:key=73', '13.9:keyup=12', '15:tops=2',
        '15.4:click=403,180', '15.8:key=0d', '18.6:tops=3', f'18.8:shot={shots[3]}',
        '19:keydown=12', '19.1:key=73', '19.2:keyup=12', '20.6:tops=2',
        '21:dblclick=538,180', '23.8:tops=3', f'24:shot={shots[4]}',
        '24.2:keydown=12', '24.3:key=73', '24.4:keyup=12', '25.5:tops=2', '26:menu=quit')
    if ('MISSING IMPORT ' in log or 'DLL dependency load failed' in log or
            log.lower().count(r'createprocess application="c:\windows\system32\rundll32.exe"') != 3 or
            log.lower().count(r'dll mapped c:\windows\system32\shimgvw.dll ') < 3 or
            log.lower().count('\\gdiplus.dll ') < 3):
        raise AssertionError('Expected three clean launches of the XP image viewer')
    pieces = log.split('NEO98 HOST tops ')[1:]
    cabinet, = visible(frames[0], 'CabinetWClass')
    for frame in frames:
        if visible(frame, '#32770') or visible(frame, 'CabinetWClass') != [cabinet]:
            raise AssertionError('Viewer opened a dialog or replaced the original cabinet')
    for index in (0, 4, 6, 8):
        foreground(frames[index], 'CabinetWClass', FOLDER)
        if visible(frames[index], VIEWER):
            raise AssertionError('Viewer stayed open after Alt+F4')
    for index, shot, source in zip((1, 2, 3, 5, 7), shots, [*files, *files[1:]], strict=True):
        picture(frames[index], pieces[index], shot, source)


def exercise(root, host, *, tiff=False):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Expected the native neoXP executable')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-pictures-') as temp:
        machine = Path(temp).resolve()
        drive = clone_xp_desktop(root / 'C', machine)
        hives = hive_digests(drive)
        files = fixture(drive / FOLDER)
        if tiff:
            # The viewer walks neighboring files independently of Explorer's
            # open verb. Test both Right from a JPEG and direct TIFF opens.
            for n, extension in ((1, '.tif'), (2, '.tiff')):
                target = files[n].with_suffix(extension)
                with Image.open(files[n]) as source:
                    source.save(target)
                files[n].unlink()
                files[n] = target
        originals = [p.read_bytes() for p in files]
        check(host, machine, files)
        if hive_digests(drive) != hives or (machine / 'Runtime').exists() or originals != [p.read_bytes() for p in files]:
            raise AssertionError('Viewer changed the XP hives, fixture files or runtime')
        print('PASS Explorer activation, navigation, pixels and focus for',
              ', '.join(p.suffix for p in files), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
    exercise(args.root.resolve(), args.host.resolve(), tiff=True)
