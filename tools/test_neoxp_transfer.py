#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Use XP's own file clipboard between the desktop and an Explorer folder."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from host_window_lists import tops
from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import run_desktop
from test_neoxp_launch import EXPLORER


def exercise(root, host):
    source = root / 'C'
    if host.name != 'neoXP' or source.is_symlink() or not (source / '.neoxp-standalone').is_file():
        raise ValueError('Expected a native neoXP host and a standalone XP drive')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-transfer-') as work:
        machine = Path(work).resolve()
        subprocess.run(['cp', '-cR', source, machine], check=True)
        drive = machine / 'C'
        before = hive_digests(drive)
        user = drive / 'Documents and Settings/Administrator'
        desk, docs = user / 'Desktop', user / 'My Documents'
        # Park existing desktop items outside the *cloned* drive to give
        # the English SP3 shell reproducible icon positions.
        for n, folder in enumerate((desk, user.parent / 'All Users/Desktop')):
            if folder.is_symlink() or not folder.resolve().is_relative_to(drive):
                raise ValueError('The test requires local desktop folders')
            if folder.exists():
                folder.rename(machine / f'parked-{n}')
            folder.mkdir(parents=True)
        if docs.is_symlink() or not docs.resolve().is_relative_to(drive):
            raise ValueError('The test requires a local My Documents folder')
        docs.mkdir(parents=True, exist_ok=True)
        (desk / 'Receive').mkdir()
        name = 'Transfer.txt'
        src, dst = desk / name, docs / name
        if dst.exists() or dst.is_symlink():
            dst.rename(machine / 'parked-document')
        data = bytes(range(251))*153
        src.write_bytes(data)
        for verb, key, effect in (('Copy','43',5), ('Cut','58',2)):
            dump = machine / f'{verb}.txt'
            log = run_desktop(host, machine, [
                '0:wait=Shell_TrayWnd', '2.4:click=36,343', '2.8:keydown=11',
                f'3:key={key}', '3.2:keyup=11', f'4:pbdump={dump}',
                '4.5:dblclick=35,94', '5.3:wait=CabinetWClass|My Documents',
                '6:keydown=11', '6.2:key=56', '6.4:keyup=11',
                '8:tops=1', '8.4:key=74', '9.4:tops=1', '10:menu=quit',
            ], ('--desktop', '1024x768', '--exe', EXPLORER))
            if not re.search(r'HOST CLIPBOARD guest generation=\d+ text=0 files=[1-9]\d* effect=' +
                             str(effect) + r'\b', log):
                raise AssertionError(f'{verb} did not publish the correct file drop effect')
            if not dump.is_file() or dump.read_text().splitlines() != ['file ' + str(src)]:
                raise AssertionError(f'{verb} did not publish the fixture to the private pasteboard')
            for call in ('OleSetClipboard','OleGetClipboard','ClipGetData',
                         'CopyFileExW' if verb=='Copy' else 'MoveFileW'):
                if call not in log.splitlines():
                    raise AssertionError(f'{verb} did not reach {call}')
            frames = tops(log)
            if len(frames) != 2:
                raise AssertionError(f'{verb} did not reach both checkpoints')
            for frame in frames:
                windows = [w for w in frame['windows'] if w['visible']]
                if ([w['title'] for w in windows if w['class']=='CabinetWClass'] != ['My Documents']
                        or any(w['class']=='#32770' for w in windows)):
                    raise AssertionError(f'{verb} left a stale window or error dialog')
            if not dst.is_file() or dst.read_bytes() != data:
                raise AssertionError(f'{verb} changed the file contents')
            if verb == 'Copy':
                if src.read_bytes() != data:
                    raise AssertionError('Copy removed or changed the original')
                dst.rename(machine / 'copied')
            elif src.exists():
                raise AssertionError('Cut left the original behind')
            print(f'PASS XP desktop {verb} and Paste into My Documents, bytes, refresh and private pasteboard',
                  flush=True)
        # Feed a private Mac file URL for the copied fixture back into XP.
        # Only the Receive folder remains in the third desktop row.
        paths = machine / 'private-files.txt'
        paths.write_text(str(dst) + '\n')
        log = run_desktop(host, machine, [
            '0:wait=Shell_TrayWnd', f'2.5:pbfiles={paths}', '3.3:dblclick=34,257',
            '4:wait=CabinetWClass|Receive', '4.8:keydown=11', '5:key=56', '5.2:keyup=11',
            '6.8:tops=1', '7.6:menu=quit',
        ], ('--desktop', '1024x768', '--exe', EXPLORER))
        target = desk / 'Receive' / name
        if ('HOST CLIPBOARD render format=15' not in log or not target.is_file()
                or target.read_bytes() != data or dst.read_bytes() != data
                or [w['title'] for w in tops(log)[-1]['windows'] if w['visible']
                    and w['class'] in ('CabinetWClass','#32770')] != ['Receive']):
            raise AssertionError('The Mac file offer did not paste into the desktop folder')
        print('PASS private Mac file offer to XP desktop folder, original and copy intact', flush=True)
        if before != hive_digests(drive) or (machine / 'Runtime').exists():
            raise AssertionError('File transfer altered the hives or installed the legacy runtime')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
