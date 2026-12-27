#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise XP file drags, deletion, Undo and Recycle Bin commands in a private clone."""
import argparse
import os
from pathlib import Path, PureWindowsPath
import re
import struct
import tempfile

from PIL import Image

from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import clone_xp_desktop
from test_neoxp_desktop_commands import desktop, foreground, visible

DATA = bytes(range(251)) * 153
NAME = 'Transfer.txt'
ORIGINAL = PureWindowsPath('C:/Documents and Settings/Administrator/Desktop') / NAME


def contents(path, data=DATA):
    if not path.is_file() or path.is_symlink() or path.read_bytes() != data:
        raise AssertionError('A fixture file is missing or has the wrong bytes')


def recycling(drive, expected):
    """Check the real XP index, including the ANSI tombstones left by Restore."""
    folder = drive / 'RECYCLED'
    index = folder / 'INFO2'
    active = {}
    if index.exists():
        meta = index.read_bytes()
        if len(meta) < 20 or struct.unpack_from('<I', meta)[0] != 5:
            raise AssertionError('Expected an XP INFO2 index')
        stride = struct.unpack_from('<I', meta, 12)[0]
        if stride != 800 or (len(meta) - 20) % stride:
            raise AssertionError('Unexpected INFO2 record size')
        for pos in range(20, len(meta), stride):
            entry = meta[pos:pos + stride]
            if not entry[0]:
                continue
            path = entry[:260].split(b'\0')[0].decode('cp1252')
            wide = entry[280:].decode('utf-16-le').split('\0')[0]
            number, letter, deleted, size = struct.unpack_from('<IIQI', entry, 260)
            if (wide != path or PureWindowsPath(path) != ORIGINAL or letter != 2 or
                    not deleted or size < len(DATA) or number in active):
                raise AssertionError('Invalid recycle metadata for the fixture')
            active[number] = folder / f'Dc{number}.txt'
    files = {p for p in folder.glob('*') if re.fullmatch('(?i)dc[0-9]+.*', p.name)}
    if len(active) != expected or files != set(active.values()):
        raise AssertionError('Recycle count, deleted bytes and INFO2 disagree')
    for item in files:
        contents(item)


def listing(path, occupied):
    # The English XP Icons view draws the first item here. Wait until the
    # pointer has left the row so neither a tooltip nor a cursor can match.
    with Image.open(path) as image:
        dark = sum(image.crop((41, 145, 104, 201)).convert('L').histogram()[:230])
    if (occupied and dark < 150) or (not occupied and dark > 30):
        raise AssertionError('The visible Recycle Bin listing has the wrong item count')


def check_dialog(frame, *titles):
    dialogs = visible(frame, '#32770')
    if len(dialogs) != 1 or dialogs[0]['title'] not in titles:
        raise AssertionError('Missing or incorrect XP confirmation dialog')


def check_folder(frame, name):
    foreground(frame, 'CabinetWClass', name)
    if visible(frame, '#32770') or visible(frame, 'ExploreWClass'):
        raise AssertionError('The folder left another window open')


def drag(host, machine, target, ctrl=False, cancel=False):
    steps = ['2.2:keydown=11'] if ctrl else []
    steps += ['2.4:down=34,343', '2.7:move=55,331', '3:move=52,295', f'3.4:move=35,{target}']
    if cancel:
        steps += ['3.6:key=1b']
    steps += [f'3.8:up=35,{target}']
    if ctrl:
        steps += ['4.1:keyup=11']
    log, frames = desktop(host, machine, *steps, '5.8:tops=1', '6.3:menu=quit')
    foreground(frames[0])
    if not cancel and ('CopyFileExW' if ctrl else 'MoveFileW') not in log.splitlines():
        raise AssertionError('The shell drop did not invoke its copy or move engine')


def delete(host, machine, *, cancel=False, undo=False):
    steps = ['2.5:click=36,343', '3:key=2e', '4:tops=2', '4.5:key=1b' if cancel else '4.5:key=0d',
             '6:tops=1']
    if undo:
        steps += ['6.3:keydown=11', '6.5:key=5a', '6.8:keyup=11', '8.3:tops=1', '9:menu=quit']
    else:
        steps += ['6.5:menu=quit']
    log, (dialog, *done) = desktop(host, machine, *steps)
    check_dialog(dialog, 'Confirm File Delete')
    for frame in done:
        foreground(frame)
    if not cancel:
        for call in ('CoMarshalInterThreadInterfaceInStream', 'CoGetInterfaceAndReleaseStream',
                     'NtSetInformationFile', 'MoveFileW'):
            if call not in log.splitlines():
                raise AssertionError('The XP delete path missed ' + call)


def restore(host, machine, collision=False):
    before, after, refresh = (machine / f'{state}.bmp' for state in ('before', 'after', 'refresh'))
    steps = ['2.5:dblclick=34,177', '3.6:wait=CabinetWClass|Recycle Bin', '4.2:tops=2',
             f'4.4:shot={before}', '4.8:rclick=65,158', '5.8:tops=2',
             '6.1:click=93,162', '6.5:move=490,450']
    if collision:
        steps += ['7.2:tops=2', '7.6:key=1b']
    steps += ['9:tops=2', f'9.2:shot={after}', '9.5:key=74', f'10.7:shot={refresh}',
              '11:close=Recycle Bin', '12.5:tops=1', '13:menu=quit']
    _, (folder, menu, *later, restored, done) = desktop(host, machine, *steps)
    check_folder(folder, 'Recycle Bin')
    if len(visible(menu, '#32768')) != 1:
        raise AssertionError('Recycle Bin item menu did not appear')
    if collision:
        check_dialog(later[0], 'Confirm File Replace')
    check_folder(restored, 'Recycle Bin')
    foreground(done)
    listing(before, True)
    listing(after, collision)
    listing(refresh, collision)


def empty(host, machine, cancel):
    _, (menu, dialog, done) = desktop(host, machine, '2.5:rclick=34,177', '3.5:tops=1',
        '4.2:click=76,221', '5.6:tops=2', '6.1:key=1b' if cancel else '6.1:key=0d',
        '7.6:tops=2', '8:menu=quit')
    if len(visible(menu, '#32768')) != 1:
        raise AssertionError('Missing Recycle Bin menu')
    check_dialog(dialog, 'Confirm Multiple File Delete', 'Confirm File Delete')
    foreground(done)


def exercise(root, host):
    source = root / 'C'
    if host.name != 'neoXP' or source.is_symlink() or not (source / '.neoxp-standalone').is_file():
        raise ValueError('Expected a native neoXP executable and a standalone XP drive')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-files-') as work:
        machine = Path(work).resolve()
        drive = clone_xp_desktop(source, machine)
        before = hive_digests(drive)
        user = drive / 'Documents and Settings/Administrator'
        desk = user / 'Desktop'
        # Park any preexisting recycle data *outside* the cloned drive
        # before exercising Empty. No preexisting item participates.
        for n, folder in enumerate((user / 'My Documents',
                                    drive / 'RECYCLED', drive / 'RECYCLER', drive / '$Recycle.bin')):
            if folder.is_symlink() or not folder.resolve().is_relative_to(drive):
                raise ValueError('The test requires local fixture directories')
            if folder.exists():
                folder.rename(machine / f'parked-{n}')
            if n == 0:
                folder.mkdir(parents=True)
        (desk / 'Receive').mkdir()
        src, dst = desk / NAME, desk / 'Receive' / NAME
        src.write_bytes(DATA)
        drag(host, machine, 257, cancel=True)
        contents(src)
        if dst.exists():
            raise AssertionError('Escape committed a drag')
        drag(host, machine, 257, ctrl=True)
        contents(src)
        contents(dst)
        dst.rename(machine / 'copied')
        drag(host, machine, 257)
        contents(dst)
        if src.exists():
            raise AssertionError('Move left the original on the desktop')
        print('PASS XP folder drag, Escape, Ctrl-copy, move and exact bytes', flush=True)
        dst.rename(src)
        delete(host, machine, cancel=True)
        contents(src)
        recycling(drive, 0)
        delete(host, machine, undo=True)
        contents(src)
        # XP's Undo moves the bytes immediately. Its next enumeration
        # tombstones the corresponding record in the on-disk INFO2 file.
        if any((drive / 'RECYCLED').glob('Dc*.txt')):
            raise AssertionError('Undo left a second copy in the Recycle Bin')
        after_undo = machine / 'undo.bmp'
        _, (opened, closed) = desktop(host, machine, '2.4:dblclick=34,177', '4.3:tops=1',
            f'4.6:shot={after_undo}', '5:close=Recycle Bin', '6.4:tops=1', '7:menu=quit')
        check_folder(opened, 'Recycle Bin')
        foreground(closed)
        listing(after_undo, False)
        recycling(drive, 0)
        print('PASS XP canceled Delete and Ctrl+Z preserve originals', flush=True)
        delete(host, machine)
        recycling(drive, 1)
        if src.exists():
            raise AssertionError('Recycled file still exists at its original path')
        replacement = b'Fixture saved after deletion'
        src.write_bytes(replacement)
        restore(host, machine, collision=True)
        contents(src, replacement)
        recycling(drive, 1)
        src.rename(machine / 'replacement')
        restore(host, machine)
        contents(src)
        recycling(drive, 0)
        print('PASS XP INFO2, cold restart, conflicting Restore, cancellation and original path', flush=True)
        drag(host, machine, 177)
        if src.exists():
            raise AssertionError('Recycle Bin drop did not remove the source')
        recycling(drive, 1)
        empty(host, machine, True)
        recycling(drive, 1)
        empty(host, machine, False)
        recycling(drive, 0)
        if src.exists() or (drive / 'RECYCLED/INFO2').stat().st_size != 20:
            raise AssertionError('Empty Recycle Bin did not compact its index')
        shot = machine / 'empty.bmp'
        _, (folder, network, done) = desktop(host, machine, '2.4:dblclick=34,177', '4.3:tops=1',
            f'4.5:shot={shot}', '5:close=Recycle Bin', '6.5:dblclick=34,16', '8:tops=1',
            '8.5:close=My Network Places', '10:tops=1', '10.5:menu=quit')
        check_folder(folder, 'Recycle Bin')
        check_folder(network, 'My Network Places')
        foreground(done)
        listing(shot, False)
        recycling(drive, 0)
        if before != hive_digests(drive) or (machine / 'Runtime').exists():
            raise AssertionError('File operations changed the hives or installed the legacy runtime')
        print('PASS XP drop into Recycle Bin, canceled and confirmed Empty, cold launch and folders', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
