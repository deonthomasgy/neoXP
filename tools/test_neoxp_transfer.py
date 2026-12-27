#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Use XP's own file clipboard between the desktop and an Explorer folder."""
import argparse
import os
from pathlib import Path
import re
import tempfile

from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import clone_xp_desktop
from test_neoxp_desktop_commands import desktop, visible


def canceled_move(host, machine, src, dst, data):
    # The XP worker reports a move even after its collision prompt was
    # canceled. A retry must still offer the same two originals.
    other = b'Existing destination fixture'
    dst.write_bytes(other)
    dump = machine / 'retry.txt'
    newer, saved = machine / 'newer.txt', machine / 'saved.txt'
    newer.write_bytes(b'new pasteboard selection')
    _, frames = desktop(host, machine,
        '2.1:click=520,340', '2.4:type=Transfer', '2.8:keydown=11',
        '3:key=58', '3.2:keyup=11', '4.5:type=My D', '4.9:key=0d',
        '5.3:wait=CabinetWClass|My Documents', '6:keydown=11', '6.2:key=56',
        '6.4:keyup=11', '8:tops=2', '8.2:key=1b', f'9:pbdump={dump}',
        '9.4:keydown=11', '9.6:key=56', '9.8:keyup=11', '11:tops=2',
        f'11.2:pbtext={newer}', '11.8:key=1b', '12.7:tops=1',
        f'13:pbdump={saved}', '13.5:menu=quit')
    prompts = [[w['title'] for w in visible(f, '#32770')] for f in frames]
    if prompts != [['Confirm File Replace'], ['Confirm File Replace'], []]:
        raise AssertionError('A canceled cut could not be retried')
    if (dst.read_bytes() != other or src.read_bytes() != data or
            dump.read_text().splitlines() != ['file ' + str(src)]):
        raise AssertionError('Cancel changed a source, destination or the cut selection')
    if saved.read_text().splitlines() != ['text ' + newer.read_bytes().hex()]:
        raise AssertionError('Late paste feedback overwrote a newer private pasteboard')
    dst.rename(machine / 'conflict')
    print('PASS XP canceled Cut and Paste, collision, retry and private pasteboard', flush=True)


def exercise(root, host, *, multiple=False):
    source = root / 'C'
    if host.name != 'neoXP' or source.is_symlink() or not (source / '.neoxp-standalone').is_file():
        raise ValueError('Expected a native neoXP host and a standalone XP drive')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-transfer-') as work:
        machine = Path(work).resolve()
        drive = clone_xp_desktop(source, machine)
        before = hive_digests(drive)
        user = drive / 'Documents and Settings/Administrator'
        desk, docs = user / 'Desktop', user / 'My Documents'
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
        selected = [src]
        if multiple:
            # Start this case with its own fresh desktop journal. XP keeps
            # the single-selection session's icon positions after its move.
            second, other = desk / 'Two.txt', docs / 'Two.txt'
            if other.exists() or other.is_symlink():
                other.rename(machine / 'parked-second')
            extra = b'Second selected file' * 53
            second.write_bytes(extra)
            selected.append(second)
        cases = [('Cut both','58',2)] if multiple else [('Copy','43',5), ('Cut','58',2)]
        for verb, key, effect in cases:
            dump = machine / f'{verb}.txt'
            after = machine / f'{verb}-after.txt'
            # XP's desktop is a vertical list. Type-select the fixture,
            # then extend to its only sibling file with Shift+Down.
            select = ['2.8:keydown=10', '3:key=28', '3.1:keyup=10'] if multiple else []
            retry = ['9:keydown=11', '9.2:key=56', '9.4:keyup=11'] if effect==2 else []
            log, frames = desktop(host, machine,
                '2.1:click=520,340', '2.4:type=Transfer', *select,
                '3.3:keydown=11', f'3.5:key={key}', '3.7:keyup=11', f'4.2:pbdump={dump}',
                '4.5:type=My D', '4.9:key=0d', '5.3:wait=CabinetWClass|My Documents',
                '6:keydown=11', '6.2:key=56', '6.4:keyup=11',
                '8:tops=1', f'8.2:pbdump={after}', '8.4:key=74', *retry,
                '10.8:tops=1', '11.3:menu=quit')
            if not re.search(r'HOST CLIPBOARD guest generation=\d+ text=0 files=[1-9]\d* effect=' +
                             str(effect) + r'\b', log):
                raise AssertionError(f'{verb} did not publish the correct file drop effect')
            expected_urls = sorted('file ' + str(path) for path in selected)
            if not dump.is_file() or sorted(dump.read_text().splitlines()) != expected_urls:
                raise AssertionError(f'{verb} did not publish the fixture to the private pasteboard')
            expected = ['file ' + str(src)] if verb=='Copy' else []
            if not after.is_file() or after.read_text().splitlines() != expected:
                raise AssertionError(f'{verb} left the wrong pasteboard selection after Paste')
            for call in ('OleSetClipboard','OleGetClipboard','ClipGetData','ClipSetData',
                         'CopyFileExW' if verb=='Copy' else 'MoveFileW'):
                if call not in log.splitlines():
                    raise AssertionError(f'{verb} did not reach {call}')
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
                canceled_move(host, machine, src, dst, data)
            elif any(path.exists() for path in selected):
                raise AssertionError('Cut left an original behind')
            elif len(selected)==2 and (not other.is_file() or other.read_bytes()!=extra):
                raise AssertionError('Cut changed the second selected file')
            print(f'PASS XP desktop {verb} and Paste into My Documents, bytes, refresh and private pasteboard',
                  flush=True)
        # Feed a private Mac file URL for the copied fixture back into XP.
        paths = machine / 'private-files.txt'
        paths.write_text(str(dst) + '\n')
        log, (opened,) = desktop(host, machine,
            f'2.5:pbfiles={paths}', '2.9:click=520,340',
            '3.3:type=Receive', '3.7:key=0d',
            '4:wait=CabinetWClass|Receive', '4.8:keydown=11', '5:key=56', '5.2:keyup=11',
            '6.8:tops=1', '7.6:menu=quit')
        target = desk / 'Receive' / name
        if ('HOST CLIPBOARD render format=15' not in log or not target.is_file()
                or target.read_bytes() != data or dst.read_bytes() != data
                or [w['title'] for w in opened['windows'] if w['visible']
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
    exercise(args.root.resolve(), args.host.resolve(), multiple=True)
