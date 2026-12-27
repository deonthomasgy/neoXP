#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Open XP's Add or Remove Programs applet in a disposable offline clone."""
import argparse
import os
from pathlib import Path
import re
import struct
import tempfile

from PIL import Image

from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import clone_xp_desktop, open_desktop_item
from test_neoxp_desktop_commands import desktop, foreground, visible

TITLE = 'Add or Remove Programs'
TARGET = 'NativeHWNDHost|' + TITLE


def program_list(machine):
    # Seed only the new machine's replay journal. These two display-only
    # registrations have no executable, uninstall command or URLs.
    with (machine / 'C.registry').open('xb') as out:
        out.write(b'NEO98REG1')
        for label, size in ((b'Fixture Alpha', 3021), (b'Fixture Beta', 10543)):
            key = rb'HKEY_LOCAL_MACHINE\Software\Microsoft\Windows\CurrentVersion\Uninstall' + b'\\' + label
            out.write(struct.pack('<BH', 1, len(key)) + key)
            for field, value in ((b'DisplayName', label + b'\0'), (b'Publisher', b'Sample\0'),
                                 (b'DisplayVersion', b'1.0\0'), (b'EstimatedSize', size),
                                 (b'NoRemove', 1), (b'NoModify', 1), (b'NoRepair', 1),
                                 (b'UninstallString', b'\0')):
                kind, data = (4, struct.pack('<I', value)) if isinstance(value, int) else (1, value)
                out.write(struct.pack('<BH', 3, len(key)) + key + struct.pack('<H', len(field)) + field
                          + struct.pack('<II', kind, len(data)) + data)


def applet(log, frame):
    foreground(frame, 'NativeHWNDHost', TITLE)
    if visible(frame, '#32770') or 'DLL dependency load failed' in log:
        raise AssertionError('Unexpected dialog or dependency error while opening APPWIZ')
    for module in ('appwiz.cpl', 'duser.dll', 'msi.dll'):
        if 'dll mapped c:\\windows\\system32\\' + module + ' ' not in log.lower():
            raise AssertionError('Missing installed XP component ' + module)
    if not {'GetRoleTextW', 'VerifyVersionInfoW', 'RegEnumKeyExW'}.issubset(log.splitlines()):
        raise AssertionError('Missing XP DirectUI or program enumeration calls')


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Expected the native neoXP executable')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-appwiz-') as work:
        machine = Path(work).resolve()
        drive = clone_xp_desktop(root / 'C', machine)
        before = hive_digests(drive)
        program_list(machine)
        shot = machine / 'list.bmp'
        log, (folder, opened, returned, done) = desktop(host, machine,
            *open_desktop_item(2.3, 'My Computer'), '5:tops=2',
            '5.6:click=78,185@CabinetWClass|My Computer', f'6.3:wait={TARGET}', '8.8:tops=3',
            f'9.2:shot={shot}', f'10:close={TITLE}', '11.5:tops=2', '12:close=My Computer',
            '13.3:tops=2', '13.8:menu=quit')
        foreground(folder, 'CabinetWClass', 'My Computer')
        applet(log, opened)
        foreground(returned, 'CabinetWClass', 'My Computer')
        foreground(done)
        if folder['foreground'] != returned['foreground'] or visible(returned, 'NativeHWNDHost'):
            raise AssertionError('Closing APPWIZ did not return to its own cabinet')
        # The installed list is a single DirectUI canvas. Check the text
        # area in the expanded first row and the next row, away from icons.
        x, y = visible(opened, 'NativeHWNDHost')[0]['frame'][:2]
        with Image.open(shot) as screen:
            for top in (y + 78, y + 129):
                area = screen.crop((x + 120, top, x + 290, top + 19))
                if max(n for n, _ in area.getcolors(170 * 19)) > 170 * 19 - 40:
                    raise AssertionError('APPWIZ left a program label blank')
        print('PASS My Computer > Add or Remove Programs, installed list and cabinet focus', flush=True)

        sort = f'click=848,58@{TARGET}'
        log, frames = desktop(host, machine,
            '2.5:click=22,752', '3.5:key=52', '4.5:wait=#32770|Run',
            '5.2:type=appwiz.cpl', '5.8:key=0d', f'6.7:wait={TARGET}', '9.2:tops=3',
            f'10:{sort}', '10.8:key=28', '11.2:key=0d', '12.5:tops=3',
            f'13:{sort}', '13.8:key=24', '14.2:key=0d', '15.6:tops=3',
            f'16:close={TITLE}', '17.5:tops=2', '18:menu=quit')
        children = log.split('NEO98 HOST tops ')[1:]
        for i, expected in enumerate(('Name', 'Size', 'Name')):
            applet(log, frames[i])
            if frames[i]['foreground'] != frames[0]['foreground'] or not re.search(
                    rf'^NEO98 HOST child id=\w+ visible=1 .* class=ComboBox title={expected}$',
                    children[i], re.M):
                raise AssertionError('The program list did not switch to ' + expected)
        foreground(frames[3])
        if (visible(frames[3], 'NativeHWNDHost') or hive_digests(drive) != before
                or (machine / 'Runtime').exists()):
            raise AssertionError('The applet did not close cleanly or changed the source hives')
        print('PASS Run > appwiz.cpl, sort by Size, restore Name and close', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
