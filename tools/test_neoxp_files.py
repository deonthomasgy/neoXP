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
from test_neoxp_desktop import FOLDER_VIEW, clone_xp_desktop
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


def listing(path, occupied, frame, dx=0, dy=0):
    # The English XP Tiles and Icons views both draw the first item here.
    # Move away from the row so neither a tooltip nor a cursor can match.
    if len(frame['lists']) != 1:
        raise AssertionError('Expected one visible Explorer file list')
    x, y = frame['lists'][0]
    with Image.open(path) as image:
        crop = image.crop((x+10+dx, y+4+dy, x+73+dx, y+60+dy))
        dark = sum(crop.convert('L').histogram()[:230])
    if (occupied and dark < 150) or (not occupied and dark > 30):
        raise AssertionError('The visible folder listing has the wrong item count')


def check_dialog(frame, *titles):
    dialogs = visible(frame, '#32770')
    if len(dialogs) != 1 or dialogs[0]['title'] not in titles:
        raise AssertionError('Missing or incorrect XP confirmation dialog')


def check_folder(frame, name, *, menus=0):
    foreground(frame, 'CabinetWClass', name, menus=menus)
    if visible(frame, '#32770') or visible(frame, 'ExploreWClass'):
        raise AssertionError('The folder left another window open')


def rename_cycle(host, machine, src):
    # XP hides .txt in the edit box. Rename and rename back across cold
    # launches, with another file present to test a genuine name collision.
    other, renamed = src.with_name('Zed.txt'), src.with_name('Renamed.txt')
    other_data = b'occupied fixture'
    other.write_bytes(other_data)

    def edit(current, name, *, cancel=False, collision=False):
        steps = ['2.1:click=520,340', f'2.4:type={current.stem}', '2.9:key=71',
                 '3.3:tops=2', f'3.6:type={name}',
                 '4.1:key=1b' if cancel else '4.1:key=0d', '5.4:tops=2']
        if collision:
            steps += ['5.8:key=0d', '6.4:key=1b', '7.5:tops=2', '8:menu=quit']
        elif not cancel:
            # The desktop should retain the actual item after a rename.
            # F2 on an empty selection used to edit My Computer instead.
            steps += ['5.9:key=71', '6.6:tops=2', '7:key=1b', '8:tops=2', '8.4:menu=quit']
        else:
            steps += ['6.1:menu=quit']
        log, (editing, *modal, done) = desktop(host, machine, *steps)
        foreground(editing)
        foreground(done)
        if not editing['focus'] or editing['focus'] in ('0', done['focus']):
            raise AssertionError('F2 did not enter and leave the label editor')
        if collision:
            check_dialog(modal[0], 'Error Renaming File or Folder')
        elif not cancel:
            edit_again = log.split('NEO98 HOST tops ')[3]
            if 'class=Edit title=' + name + '\n' not in edit_again:
                raise AssertionError('Desktop F2 lost the renamed file')
        if ('MoveFileW' in log.splitlines()) == cancel:
            raise AssertionError('Unexpected rename operation on commit or Escape')
        contents(other, other_data)

    edit(src, 'Renamed')
    contents(renamed)
    if src.exists():
        raise AssertionError('Rename retained the old path')
    edit(renamed, 'Cancelled', cancel=True)
    contents(renamed)
    if src.with_name('Cancelled.txt').exists():
        raise AssertionError('Escape committed a rename')
    edit(renamed, 'Zed', collision=True)
    contents(renamed)
    edit(renamed, 'Transfer')
    contents(src)
    if renamed.exists():
        raise AssertionError('Rename back retained the intermediate path')
    other.rename(machine / 'occupied')
    print('PASS XP F2 rename round trip, Escape, name collision and original bytes', flush=True)


def menu_anchor(frame):
    # Keyboard context menus open at the centre of the selected icon. XP
    # flips the menu up or left beside the screen edges. Use this point
    # for actual mouse drags in both desktop and folder views.
    menus = visible(frame, '#32768')
    if len(menus) != 1:
        raise AssertionError('Expected a single context menu')
    left, top, right, bottom = menus[0]['frame']
    x = right if right + (right - left) > 1024 else left
    y = bottom if bottom + (bottom - top) > 768 else top
    return x, y


def desktop_points(host, machine):
    names = ('Transfer', 'Receive', 'Recycle')
    steps = ['2.1:click=520,340']
    for index, name in enumerate(names):
        t = 2 + 2 * index
        steps += [f'{t}.5:type={name}', f'{t}.9:key=5d', f'{t + 1}.6:tops=1',
                  f'{t + 1}.9:key=1b']
    _, frames = desktop(host, machine, *steps, '8.3:tops=1', '8.7:menu=quit')
    foreground(frames[-1])
    points = {name: menu_anchor(frame) for name, frame in zip(names, frames[:-1], strict=True)}
    if len(set(points.values())) != len(names):
        raise AssertionError('Type selection did not identify three distinct icons')
    return points


def drag(host, machine, points, name, ctrl=False, cancel=False):
    x, y = points['Transfer']
    tx, ty = points[name]
    steps = ['2.2:keydown=11'] if ctrl else []
    steps += [f'2.4:down={x},{y}', f'2.7:move={x+20},{y-10}',
              f'3:move={(x+tx)//2},{(y+ty)//2}', f'3.4:move={tx},{ty}']
    if cancel:
        steps += ['3.6:key=1b']
    steps += [f'3.8:up={tx},{ty}']
    if ctrl:
        steps += ['4.1:keyup=11']
    log, frames = desktop(host, machine, *steps, '5.8:tops=1', '6.3:menu=quit')
    foreground(frames[0])
    if not cancel and ('CopyFileExW' if ctrl else 'MoveFileW') not in log.splitlines():
        raise AssertionError('The shell drop did not invoke its copy or move engine')


def across_windows(host, machine, points, into_folder):
    # Move My Documents right to expose the source icon. Its active view
    # runs on a different shell thread. Check the listing without F5.
    before, after = machine / 'before.bmp', machine / 'after.bmp'
    if into_folder:
        x, y = points['Transfer']
        drag_steps = (f'7:down={x},{y}', f'7.3:move={x+20},{y-10}', '7.7:move=173,336',
                      f'8.2:move=159,179{FOLDER_VIEW}', f'8.5:up=159,179{FOLDER_VIEW}')
    else:
        drag_steps = (f'7:down=34,17{FOLDER_VIEW}', f'7.3:move=59,28{FOLDER_VIEW}', '7.7:move=232,231',
                      '8.2:move=122,347', '8.5:up=122,347')
    log, (opened, moved, dropped, done) = desktop(host, machine,
        '2.1:click=520,340', '2.4:type=My D', '2.8:key=0d',
        '3.4:wait=CabinetWClass|My Documents', '4:tops=2',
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
    listing(before, not into_folder, moved)
    listing(after, into_folder, dropped)


def marquee(host, machine, doc, folder):
    # Copy the selected file, then start in the blank space below the
    # first row and drag up over the folder. Compare two private file
    # offers so an unchanged selection cannot pass as a successful drag.
    previous, current = machine / 'file.txt', machine / 'folder.txt'
    log, (opened, selected, copied, done) = desktop(host, machine,
        '2.1:click=520,340', '2.4:type=My D', '2.8:key=0d',
        '3.4:wait=CabinetWClass|My Documents', '4.3:type=Transfer',
        '4.7:keydown=11', '4.9:key=43', '5.1:keyup=11', f'5.7:pbdump={previous}',
        '5.9:tops=2', f'6.2:down=69,78{FOLDER_VIEW}', f'6.5:move=60,63{FOLDER_VIEW}', f'6.9:move=43,35{FOLDER_VIEW}',
        f'7.3:move=11,10{FOLDER_VIEW}', f'7.7:up=11,10{FOLDER_VIEW}', '8.2:move=600,480', '8.6:tops=2',
        '8.9:keydown=11', '9.1:key=43', '9.3:keyup=11', f'10.1:pbdump={current}',
        '10.4:tops=2', '10.7:close=My Documents', '11.8:tops=1', '12.3:menu=quit')
    focus = opened['focus']
    for frame in (opened, selected, copied):
        check_folder(frame, 'My Documents')
        if frame['focus'] != focus:
            raise AssertionError('Marquee selection moved focus out of the file list')
    if not re.search(rf'^NEO98 HOST child id={focus} visible=1 .* class=SysListView32\b', log, re.M | re.I):
        raise AssertionError('My Documents did not focus its visible list view')
    foreground(done)
    for dump, expected in ((previous, doc), (current, folder)):
        if not dump.is_file() or dump.read_text().splitlines() != ['file ' + str(expected)]:
            raise AssertionError('Marquee selection did not replace the selected file with just the folder')
    contents(doc)
    if not folder.is_dir() or any(folder.iterdir()):
        raise AssertionError('A selection rectangle changed the destination folder')
    print('PASS XP marquee selection, list focus and exact private file offers', flush=True)


def folder_menus(host, machine, doc, target):
    offer = machine / 'menu-offer.txt'
    before, after, created = (machine / f'menu-{n}.bmp' for n in ('before', 'after', 'created'))
    log, frames = desktop(host, machine,
        '2.1:click=520,340', '2.4:type=My D', '2.8:key=0d',
        '3.4:wait=CabinetWClass|My Documents', '4.2:type=Transfer',
        # Apps > Copy on the selected file.
        '4.7:key=5d', '5.6:tops=2', '5.9:key=28', '6.1:key=28', '6.3:key=28',
        '6.6:key=0d', '7.4:tops=2', f'7.7:pbdump={offer}',
        # Shift+F10 > Open on the selected folder.
        '8.1:type=Receive', '8.5:keydown=10', '8.7:key=79', '8.9:keyup=10',
        '9.6:tops=2', '9.9:key=28', '10.2:key=0d', '11.9:tops=2', f'12.1:shot={before}',
        # Apps > Paste on the empty folder background.
        '12.5:click=510,432', '12.9:key=5d', '13.7:tops=2', '14.1:key=28',
        '14.3:key=28', '14.5:key=28', '14.7:key=28', '14.9:key=28', '15.2:key=0d',
        '16.6:tops=2', f'16.8:shot={after}',
        # Shift+F10 > New > Folder on the background after a paste.
        '17.2:click=510,432', '17.5:keydown=10', '17.7:key=79', '17.9:keyup=10',
        '18.6:tops=2', '18.9:key=26', '19.1:key=26', '19.4:key=27', '20.1:tops=2',
        '20.5:key=0d', '21.6:tops=2', '22.1:key=1b', '22.5:move=610,410',
        '23:tops=2', f'23.3:shot={created}', '23.6:close=Receive', '24.7:tops=1', '25.2:menu=quit')
    file_menu, copied, folder_menu, opened, paste, pasted, background, new, editing, saved, done = frames
    for menu in (file_menu, folder_menu):
        check_folder(menu, 'My Documents', menus=1)
    check_folder(copied, 'My Documents')
    for menu in (paste, background):
        check_folder(menu, 'Receive', menus=1)
    check_folder(new, 'Receive', menus=2)
    for frame in (opened, pasted, editing, saved):
        check_folder(frame, 'Receive')
    foreground(done)
    for call in ('OleSetClipboard', 'OleGetClipboard', 'ClipGetData', 'ClipSetData',
                 'CopyFileExW', 'CreateDirectoryW'):
        if call not in log.splitlines():
            raise AssertionError('Keyboard context menus missed ' + call)
    if not offer.is_file() or offer.read_text().splitlines() != ['file ' + str(doc)]:
        raise AssertionError('Copy sent the wrong folder selection to the private pasteboard')
    contents(doc)
    contents(target)
    child = target.parent / 'New Folder'
    if child.is_symlink() or not child.is_dir() or any(child.iterdir()):
        raise AssertionError('The New command did not create an empty folder')
    source, destination = menu_anchor(file_menu), menu_anchor(folder_menu)
    if source == destination:
        raise AssertionError('The folder and file context menus used the same item')
    listing(before, False, opened)
    listing(after, True, pasted)
    listing(created, True, saved, source[0] - destination[0], source[1] - destination[1])
    # Return the destination to its empty state for the drag test.
    target.rename(machine / 'menu-copy')
    child.rename(machine / 'menu-folder')
    print('PASS XP Apps and Shift+F10 on selected items and folder background, Copy, Open, Paste and New', flush=True)
    return source, destination


def within_folder(host, machine, doc):
    target = doc.parent / 'Receive' / NAME
    target.parent.mkdir()
    doc.write_bytes(DATA)
    marquee(host, machine, doc, target.parent)
    (x, y), (tx, ty) = folder_menus(host, machine, doc, target)
    before, after = machine / 'before.bmp', machine / 'after.bmp'
    _, (opened, moved, done) = desktop(host, machine,
        '2.1:click=520,340', '2.4:type=My D', '2.8:key=0d',
        '3.4:wait=CabinetWClass|My Documents', '4.3:tops=2', f'4.6:shot={before}',
        f'5:down={x},{y}', f'5.3:move={x-25},{y-1}',
        f'5.7:move={(x+tx)//2},{(y+ty)//2}', f'6.1:move={tx},{ty}',
        f'6.5:up={tx},{ty}', '7:move=600,480', '8.5:tops=2', f'8.7:shot={after}',
        '9.3:close=My Documents', '10.5:tops=1', '11:menu=quit')
    for frame in (opened, moved):
        check_folder(frame, 'My Documents')
    foreground(done)
    listing(before, True, opened, x - tx, y - ty)
    listing(after, False, moved, x - tx, y - ty)
    contents(target)
    if doc.exists():
        raise AssertionError('Moving into a child folder left the original behind')


def permanent_delete(host, machine, src):
    for cancel in (True, False):
        log, (dialog, done) = desktop(host, machine,
            '2.1:click=520,340', '2.4:type=Transfer',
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
    name = 'Receive' if directory else 'Transfer'
    steps = ['2.1:click=520,340', f'2.4:type={name}', '3:key=2e', '4:tops=2',
             '4.5:key=1b' if cancel else '4.5:key=0d', '6:tops=1']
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
    steps = ['2.1:click=520,340', '2.4:type=Recycle', '2.8:key=0d',
             '3.6:wait=CabinetWClass|Recycle Bin', '4.2:tops=2',
             f'4.4:shot={before}', f'4.8:rclick=34,17{FOLDER_VIEW}', '5.8:tops=2',
             f'6.1:click=62,21{FOLDER_VIEW}', '6.5:move=490,450']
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
    listing(before, True, folder)
    listing(after, collision, restored)
    listing(refresh, collision, restored)


def empty(host, machine, cancel):
    # The third enabled item is Empty Recycle Bin. Navigate with the
    # keyboard because XP opens this menu upwards near the taskbar.
    _, (menu, dialog, done) = desktop(host, machine,
        '2.1:click=520,340', '2.4:type=Recycle', '2.8:key=5d', '3.5:tops=1',
        '3.7:key=28', '3.9:key=28', '4.1:key=28', '4.4:key=0d',
        '5.6:tops=2', '6.1:key=1b' if cancel else '6.1:key=0d',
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
        points = desktop_points(host, machine)
        drag(host, machine, points, 'Receive', cancel=True)
        contents(src)
        if dst.exists():
            raise AssertionError('Escape committed a drag')
        drag(host, machine, points, 'Receive', ctrl=True)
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
        drag(host, machine, points, 'Receive')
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
        _, (opened, closed) = desktop(host, machine,
            '2.1:click=520,340', '2.4:type=Recycle', '2.8:key=0d', '4.3:tops=2',
            f'4.6:shot={after_undo}', '5:close=Recycle Bin', '6.4:tops=1', '7:menu=quit')
        check_folder(opened, 'Recycle Bin')
        foreground(closed)
        listing(after_undo, False, opened)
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
        drag(host, machine, points, 'Recycle')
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
        _, (folder, network, done) = desktop(host, machine,
            '2.1:click=520,340', '2.4:type=Recycle', '2.8:key=0d', '4.3:tops=2',
            f'4.5:shot={shot}', '5:close=Recycle Bin', '6.1:click=520,340',
            '6.4:type=My N', '6.8:key=0d', '8:tops=1',
            '8.5:close=My Network Places', '10:tops=1', '10.5:menu=quit')
        check_folder(folder, 'Recycle Bin')
        check_folder(network, 'My Network Places')
        foreground(done)
        listing(shot, False, folder)
        recycling(drive, 0)
        print('PASS XP drop into Recycle Bin, canceled and confirmed Empty, cold launch and folders', flush=True)
        (machine / 'copied').rename(src)
        permanent_delete(host, machine, src)
        print('PASS XP canceled and confirmed Shift+Delete leave the bin empty', flush=True)
        src.write_bytes(DATA)
        doc = user / 'My Documents' / NAME
        across_windows(host, machine, points, True)
        contents(doc)
        if src.exists():
            raise AssertionError('Drop into open My Documents left its desktop source')
        across_windows(host, machine, points, False)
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
