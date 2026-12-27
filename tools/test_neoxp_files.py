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


def recycling(drive, expected, *, directory=False):
    """Check the real XP index, including the ANSI tombstones left by Restore."""
    folder = drive / 'RECYCLED'
    index = folder / 'INFO2'
    active = {}
    original = ORIGINAL.with_name('Receive') if directory else ORIGINAL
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
            if (wide != path or PureWindowsPath(path) != original or letter != 2 or
                    not deleted or (not directory and size < len(DATA)) or number in active):
                raise AssertionError('Invalid recycle metadata for the fixture')
            active[number] = folder / f'Dc{number}{original.suffix}'
    files = {p for p in folder.glob('*') if re.fullmatch('(?i)dc[0-9]+.*', p.name)}
    if len(active) != expected or files != set(active.values()):
        raise AssertionError('Recycle count, deleted bytes and INFO2 disagree')
    for item in files:
        contents(item / NAME if directory else item)


def listing(path, occupied, dx=0, dy=0):
    # The English XP Icons view draws the first item here. Wait until the
    # pointer has left the row so neither a tooltip nor a cursor can match.
    with Image.open(path) as image:
        dark = sum(image.crop((41 + dx, 145 + dy, 104 + dx, 201 + dy)).convert('L').histogram()[:230])
    if (occupied and dark < 150) or (not occupied and dark > 30):
        raise AssertionError('The visible folder listing has the wrong item count')


def check_dialog(frame, *titles):
    dialogs = visible(frame, '#32770')
    if len(dialogs) != 1 or dialogs[0]['title'] not in titles:
        raise AssertionError('Missing or incorrect XP confirmation dialog')


def check_folder(frame, name):
    foreground(frame, 'CabinetWClass', name)
    if visible(frame, '#32770') or visible(frame, 'ExploreWClass'):
        raise AssertionError('The folder left another window open')


def rename_cycle(host, machine, src):
    # XP hides .txt in the edit box. Rename and rename back across cold
    # launches, with another file present to test a genuine name collision.
    other, renamed = src.with_name('Zed.txt'), src.with_name('Renamed.txt')
    other_data = b'occupied fixture'
    other.write_bytes(other_data)

    def edit(name, *, cancel=False, collision=False):
        steps = ['2.4:click=34,343', '2.9:key=71', '3.3:tops=2', f'3.6:type={name}',
                 '4.1:key=1b' if cancel else '4.1:key=0d', '5.4:tops=2']
        if collision:
            steps += ['5.8:key=0d', '6.4:key=1b', '7.5:tops=2', '8:menu=quit']
        else:
            steps += ['6.1:menu=quit']
        log, (editing, *modal, done) = desktop(host, machine, *steps)
        foreground(editing)
        foreground(done)
        if not editing['focus'] or editing['focus'] in ('0', done['focus']):
            raise AssertionError('F2 did not enter and leave the label editor')
        if collision:
            check_dialog(modal[0], 'Error Renaming File or Folder')
        if ('MoveFileW' in log.splitlines()) == cancel:
            raise AssertionError('Unexpected rename operation on commit or Escape')
        contents(other, other_data)

    edit('Renamed')
    contents(renamed)
    if src.exists():
        raise AssertionError('Rename retained the old path')
    edit('Cancelled', cancel=True)
    contents(renamed)
    if src.with_name('Cancelled.txt').exists():
        raise AssertionError('Escape committed a rename')
    edit('Zed', collision=True)
    contents(renamed)
    edit('Transfer')
    contents(src)
    if renamed.exists():
        raise AssertionError('Rename back retained the intermediate path')
    other.rename(machine / 'occupied')
    print('PASS XP F2 rename round trip, Escape, name collision and original bytes', flush=True)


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


def across_windows(host, machine, into_folder):
    # Move My Documents right to expose the source icon. Its active view
    # runs on a different shell thread. Check the listing without F5.
    before, after = machine / 'before.bmp', machine / 'after.bmp'
    if into_folder:
        drag_steps = ('7:down=34,343', '7.3:move=57,335', '7.7:move=173,336',
                      '8.2:move=394,323', '8.5:up=394,323')
    else:
        drag_steps = ('7:down=269,161', '7.3:move=294,172', '7.7:move=232,231',
                      '8.2:move=122,347', '8.5:up=122,347')
    log, (opened, moved, dropped, done) = desktop(host, machine,
        '2.5:dblclick=34,94', '3.4:wait=CabinetWClass|My Documents', '4:tops=2',
        '4.4:down=436,41', '4.7:move=560,44', '5:move=640,44', '5.3:up=640,44',
        '6.3:tops=2', f'6.7:shot={before}', *drag_steps, '9:move=620,500',
        '10.4:tops=2', f'10.8:shot={after}', '11.2:close=My Documents',
        '12.5:tops=1', '13:menu=quit')
    for frame in (opened, moved):
        check_folder(frame, 'My Documents')
    if ([w['title'] for w in visible(dropped, 'CabinetWClass')] != ['My Documents'] or
            visible(dropped, '#32770') or visible(dropped, '#32768')):
        raise AssertionError('Cross-window drag left a stale menu or dialog')
    foreground(done)
    for call in ('RegisterDragDrop', 'RevokeDragDrop', 'MoveFileW'):
        if call not in log.splitlines():
            raise AssertionError('Cross-window drag missed ' + call)
    left, top = visible(moved, 'CabinetWClass')[0]['frame'][:2]
    listing(before, not into_folder, left - 27, top - 29)
    listing(after, into_folder, left - 27, top - 29)


def within_folder(host, machine, doc):
    target = doc.parent / 'Receive' / NAME
    target.parent.mkdir()
    doc.write_bytes(DATA)
    before, after = machine / 'before.bmp', machine / 'after.bmp'
    _, (opened, moved, done) = desktop(host, machine, '2.5:dblclick=34,94',
        '3.4:wait=CabinetWClass|My Documents', '4.3:tops=1', f'4.6:shot={before}',
        '5:down=142,158', '5.3:move=117,157', '5.7:move=88,159', '6.1:move=65,158',
        '6.5:up=65,158', '7:move=600,480', '8.5:tops=1', f'8.7:shot={after}',
        '9.3:close=My Documents', '10.5:tops=1', '11:menu=quit')
    for frame in (opened, moved):
        check_folder(frame, 'My Documents')
    foreground(done)
    listing(before, True, dx=75)
    listing(after, False, dx=75)
    contents(target)
    if doc.exists():
        raise AssertionError('Moving into a child folder left the original behind')


def permanent_delete(host, machine, src):
    for cancel in (True, False):
        log, (dialog, done) = desktop(host, machine, '2.5:click=36,343',
            '2.8:keydown=10', '3:key=2e', '3.2:keyup=10', '4.1:tops=2',
            '4.5:key=1b' if cancel else '4.5:key=0d', '6:tops=2', '6.5:menu=quit')
        check_dialog(dialog, 'Confirm File Delete')
        foreground(done)
        recycling(machine / 'C', 0)
        if cancel:
            contents(src)
        elif src.exists() or 'DeleteFileW' not in log.splitlines():
            raise AssertionError('Shift+Delete did not remove only the fixture')


def delete(host, machine, *, cancel=False, undo=False, directory=False):
    y = 257 if directory else 343
    steps = [f'2.5:click=36,{y}', '3:key=2e', '4:tops=2', '4.5:key=1b' if cancel else '4.5:key=0d',
             '6:tops=1']
    if undo:
        steps += ['6.3:keydown=11', '6.5:key=5a', '6.8:keyup=11', '8.3:tops=1', '9:menu=quit']
    else:
        steps += ['6.5:menu=quit']
    log, (dialog, *done) = desktop(host, machine, *steps)
    check_dialog(dialog, 'Confirm Folder Delete' if directory else 'Confirm File Delete')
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
        rename_cycle(host, machine, src)
        drag(host, machine, 257, cancel=True)
        contents(src)
        if dst.exists():
            raise AssertionError('Escape committed a drag')
        drag(host, machine, 257, ctrl=True)
        contents(src)
        contents(dst)
        delete(host, machine, directory=True)
        recycling(drive, 1, directory=True)
        contents(src)
        if dst.parent.exists():
            raise AssertionError('Deleting a nonempty folder left it at the source')
        restore(host, machine)
        contents(src)
        contents(dst)
        recycling(drive, 0)
        print('PASS XP nonempty folder recycle, restored child path and bytes', flush=True)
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
        print('PASS XP drop into Recycle Bin, canceled and confirmed Empty, cold launch and folders', flush=True)
        (machine / 'copied').rename(src)
        permanent_delete(host, machine, src)
        print('PASS XP canceled and confirmed Shift+Delete leave the bin empty', flush=True)
        src.write_bytes(DATA)
        doc = user / 'My Documents' / NAME
        across_windows(host, machine, True)
        contents(doc)
        if src.exists():
            raise AssertionError('Drop into open My Documents left its desktop source')
        across_windows(host, machine, False)
        contents(src)
        if doc.exists():
            raise AssertionError('Drop onto the desktop left its My Documents source')
        within_folder(host, machine, doc)
        contents(src)
        if before != hive_digests(drive) or (machine / 'Runtime').exists():
            raise AssertionError('File operations changed the hives or installed the legacy runtime')
        print('PASS XP two-way desktop and My Documents drag, subfolder drop, bytes and listings', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
