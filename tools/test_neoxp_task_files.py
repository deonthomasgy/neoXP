#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise XP's File and Folder Tasks with a disposable text file."""
import argparse
import os
from pathlib import Path
import tempfile

from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import clone_xp_desktop
from test_neoxp_desktop_commands import desktop, foreground, visible
from test_neoxp_files import check_folder, contents, listing
from test_neoxp_tasks import OPEN, CHILD


FOLDER = 'Task Fixture'
DATA = b'XP task fixture\r\n'


def session(host, machine, *steps):
    log, frames = desktop(host, machine, *OPEN,
        '3.7:click=172,127', f'4.1:type=C:\\{FOLDER}', '4.7:key=0d',
        f'5.4:wait=CabinetWClass|{FOLDER}', '6.3:click=272,171', '7:tops=3', *steps)
    if 'MISSING IMPORT ' in log or 'DLL dependency load failed' in log:
        raise AssertionError('File tasks encountered a missing XP dependency')
    for frame, piece in zip(frames, log.split('NEO98 HOST tops ')[1:], strict=True):
        frame['controls'] = [(name, text) for *_, name, text in CHILD.findall(piece)]
        windows = visible(frame, 'CabinetWClass')
        if len(windows) != 1 or windows[0]['id'] != frames[0]['foreground']:
            raise AssertionError('File tasks replaced the original folder window')
    for frame in (frames[0], frames[-1]):
        check_folder(frame, FOLDER)
    if not any(name == 'DirectUIHWND' for name, _ in frames[0]['controls']):
        raise AssertionError('Expected XP common tasks')
    return log.splitlines(), frames[1:]


def rename_delete(host, machine, source):
    renamed = source.with_name('Renamed.txt')
    # Sort past another item. The Delete link must follow the renamed
    # file without an extra click, even when its old row is occupied.
    neighbor = source.with_name('Orange.txt')
    neighbor.write_bytes(b'Preserve this file')
    log, (edit, saved, confirm, kept) = session(host, machine,
        '7.6:click=114,194', '8.6:tops=3', '9:type=Renamed', '9.5:key=0d', '10.8:tops=3',
        '11.3:click=113,294', '12.6:tops=3', '13:key=1b', '14.3:tops=3', '15:menu=quit')
    check_folder(saved, FOLDER)
    if (('Edit', 'Note') not in edit['controls'] or 'MoveFileW' not in log or source.exists()
            or ('Edit', 'Renamed') in saved['controls']):
        raise AssertionError('Rename failed to edit and commit the visible name')
    foreground(confirm, '#32770', 'Confirm File Delete')
    if not any(name == 'Static' and "'Renamed'" in text for name, text in confirm['controls']):
        raise AssertionError('The Delete link did not target the renamed file')
    contents(renamed, DATA)
    contents(neighbor, b'Preserve this file')
    neighbor.rename(machine / neighbor.name)
    bin_path = machine / 'C/RECYCLED'
    if list(bin_path.glob('Dc*.txt')):
        raise AssertionError('Cancel recycled the fixture')
    log, (confirm, done) = session(host, machine,
        '7.5:click=113,294', '8.9:tops=3', '9.2:key=0d', '11:tops=3',
        f'11.2:shot={machine}/deleted.bmp', '11.6:menu=quit')
    foreground(confirm, '#32770', 'Confirm File Delete')
    listing(machine / 'deleted.bmp', False, done)
    recycled, = bin_path.glob('Dc*.txt')
    contents(recycled, DATA)
    original = f'C:\\{FOLDER}\\{renamed.name}\0'.encode('utf-16le')
    if (renamed.exists() or 'NtSetInformationFile' not in log or
            original not in (bin_path / 'INFO2').read_bytes()):
        raise AssertionError('Delete did not recycle the renamed file')
    print('PASS task pane Rename, canceled Delete, confirmed Delete and recycle bytes', flush=True)


def rename_two_windows(host, machine, source):
    # A second view of the same directory has its own shell thread. Once
    # the editor closes, check both names in the first view without F5.
    neighbor = source.with_name('Orange.txt')
    neighbor.write_bytes(b'Preserve this file')
    address = f'C:\\{FOLDER}'
    log, frames = desktop(host, machine, *OPEN,
        '3.7:click=172,127', f'4.1:type={address}', '4.7:key=0d',
        f'5.4:wait=CabinetWClass|{FOLDER}', '6.3:click=272,171', '7:tops=3',
        '7.3:dblclick=34,15', '8.7:wait=CabinetWClass|My Computer',
        '9:click=145,98@CabinetWClass|My Computer', f'9.5:type={address}', '10:key=0d',
        '11.8:tops=3', f'12.2:click=246,141@CabinetWClass|{FOLDER}', '13:key=71',
        '14:tops=3', '14.3:type=Renamed', '14.8:key=0d', '16.6:tops=3',
        '17:keydown=12', '17.1:key=73', '17.2:keyup=12', '18.3:tops=3',
        '19:click=22,17@/CabinetWClass/SHELLDLL_DefView/SysListView32',
        '19.8:key=71', '20.6:tops=3', '21:key=1b', '21.6:key=52',
        '22.5:key=71', '23.1:tops=3', '23.4:key=1b', '24.1:menu=quit')
    first, second, edit, saved, returned, orange, renamed = frames
    for frame, piece in zip(frames, log.split('NEO98 HOST tops ')[1:], strict=True):
        frame['edits'] = [text for *_, name, text in CHILD.findall(piece) if name == 'Edit']
    for frame in (first, returned, orange, renamed):
        check_folder(frame, FOLDER)
        if frame['foreground'] != first['foreground']:
            raise AssertionError('Closing the editor replaced the first window')
    for frame in (second, edit, saved):
        windows = visible(frame, 'CabinetWClass')
        if (len(windows) != 2 or any(w['title'] != FOLDER for w in windows)
                or frame['foreground'] != second['foreground']
                or first['foreground'] == second['foreground']):
            raise AssertionError('Expected the second copy of the folder in front')
    for frame, name in ((edit, 'Note'), (orange, 'Orange'), (renamed, 'Renamed')):
        if name not in frame['edits']:
            raise AssertionError('Expected the file name ' + name + ' in the editor')
    if source.exists() or 'MoveFileW' not in log.splitlines():
        raise AssertionError('The second window did not commit the rename')
    contents(neighbor, b'Preserve this file')
    contents(source.with_name('Renamed.txt'), DATA)
    print('PASS rename in a second folder window and sorted names in the first without F5', flush=True)


def transfer(host, machine, source, move):
    verb = 'Move' if move else 'Copy'
    target = machine / 'C/Task Target'
    target.mkdir()
    shot = machine / 'listing.bmp'
    # Select C: in XP's folder picker, expand it, then select the new
    # destination by name. The initial drive root can contain other items.
    log, (chooser, selected, done) = session(host, machine,
        f'7.4:click=113,{214 if move else 234}', '9:tops=3',
        '9.4:click=445,357', '9.9:key=27', '11:type=Task Target', '12.5:tops=3',
        '13:click=535,503', '14.6:move=901,518', '15:tops=3', f'15.3:shot={shot}', '16:menu=quit')
    for frame in (chooser, selected):
        foreground(frame, '#32770', verb + ' Items')
        if (('Button', verb) not in frame['controls'] or
                not any(name == 'SysTreeView32' for name, _ in frame['controls'])):
            raise AssertionError('Missing folder tree or action button in ' + verb + ' Items')
    if ('MoveFileW' if move else 'CopyFileExW') not in log or source.exists() == move:
        raise AssertionError('Unexpected file operation for ' + verb)
    listing(shot, not move, done)
    if not move:
        contents(source, DATA)
    contents(target / source.name, DATA)
    print('PASS task pane', verb, 'Items chooser, file listing and exact bytes', flush=True)


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Expected the native neoXP executable')
    for operation in ('rename', 'two windows', 'copy', 'move'):
        with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-file-tasks-') as temp:
            machine = Path(temp).resolve()
            drive = clone_xp_desktop(root / 'C', machine)
            hives = hive_digests(drive)
            for name in ('RECYCLED', 'RECYCLER', '$Recycle.bin'):
                existing = drive / name
                if existing.is_symlink():
                    raise ValueError('Expected a local recycle folder')
                if existing.exists():
                    existing.rename(machine / name)
            source = drive / FOLDER / 'Note.txt'
            source.parent.mkdir()
            source.write_bytes(DATA)
            if operation == 'rename':
                rename_delete(host, machine, source)
            elif operation == 'two windows':
                rename_two_windows(host, machine, source)
            else:
                transfer(host, machine, source, operation == 'move')
            if (machine / 'Runtime').exists() or hive_digests(drive) != hives:
                raise AssertionError('File tasks modified XP hives or created legacy runtime data')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
