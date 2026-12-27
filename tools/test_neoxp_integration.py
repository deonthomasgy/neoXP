#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Repeat full Explorer sessions and cold restarts on a private native XP drive.

On macOS, use build/analysis-venv/bin/python tools/test_neoxp_integration.py.
Only the APFS copy receives input. The optional --require-host-disc checks an
already mounted, unrelated optical disc without mounting or ejecting anything.
"""
import argparse
from collections import Counter
import os
from pathlib import Path
import re
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageStat

from host_window_lists import tops
from test_neoxp_apps import ROOT, NOTEPAD, hive_digests
from test_neoxp_desktop import COMCTL_V6, clone_xp_desktop, open_desktop_item
from test_neoxp_launch import CALC, finder

DESKTOP = ('Progman', None)
TRAY = ('Shell_TrayWnd', None)
COMPUTER = ('CabinetWClass', 'My Computer')
DOCS = ('CabinetWClass', 'My Documents')
ABOUT = ('#32770', 'About Windows')
POPUP = ('#32768', None)
FILE = 'Session Transfer.txt'
DATA = b'Private XP fixture\r\n'
ERROR = re.compile(r'EXCEPTION [0-9a-f]{8}|Unimplemented (?:API|export)|FAULT BOX|CRASHREPORT|'
                   r'NEO98 HOST (?:failed|deadline)|DLL dependency load failed|MISSING IMPORT |'
                   r'CreateThread failed|Heap (?:metadata|arena) exhausted|'
                   r'DLL mapped C:\\WINDOWS\\SYSTEM\\|WIN16 hosted library|'
                   r'\\WINDOWS\\NEO98HW.EXE|\\COMMAND\\START.EXE|class=AutoRunMain|'
                   r'NEO98 HOST input .*?(?:timed out|: no window |hwnd=0$)', re.I | re.M)


class Session:
    def __init__(self, machine, size):
        self.size = size
        self.steps = ['0:wait=Shell_TrayWnd']
        self.time = 0
        self.frames = []
        self.samples = []
        self.step(2.5, f'shot={machine}/boot.bmp')
        self.check(.2)

    def step(self, delay, action):
        self.time += delay
        self.steps.append(f'{self.time:.2f}:{action}')

    def check(self, delay, active=DESKTOP, *others):
        self.step(delay, 'tops=3')
        self.frames.append((active, *others))

    def open_folder(self, title):
        self.steps.extend(open_desktop_item(self.time+.4, title))
        self.time += 2.2

    def document(self, machine, fresh):
        # Deliver one private file to an empty Documents folder. On restart,
        # open the copy directly, without offering it to the clipboard again.
        if fresh:
            self.step(.2, f'pbfiles={machine}/files.txt')
        self.open_folder('My Documents')
        self.check(.8, DOCS)
        if fresh:
            self.step(.3, 'keydown=11')
            self.step(.2, 'key=56')
            self.step(.2, 'keyup=11')
            self.check(1.8, DOCS)
        self.step(.3, 'key=74')
        self.check(1.1, DOCS)
        self.step(.3, 'key=24')
        self.step(.2, 'type=Session Transfer')
        self.step(.7, 'key=0d')
        self.step(.6, f'wait=Notepad|{FILE} - Notepad')
        self.check(.8, ('Notepad', FILE + ' - Notepad'), DOCS)
        self.step(.3, f'close={FILE} - Notepad')
        self.check(1, DOCS)
        self.step(.3, 'close=My Documents')
        self.check(1)

    def wallpaper(self, machine, fresh):
        self.step(.4, 'rclick=420,200')
        self.check(.6, DESKTOP, POPUP)
        self.step(.2, 'key=26')
        self.step(.2, 'key=0d')
        self.step(.4, 'wait=#32770|Display Properties')
        self.check(1, ('#32770', 'Display Properties'))
        self.step(.4, 'click=93,45@#32770|Display Properties')
        self.step(1.7, 'click=72,310@#32770|Display Properties')
        if not fresh:
            # With XP's v6 list view, a click just below Autumn can still
            # select Autumn. Choose Bliss by name before testing Cancel.
            self.step(.3, 'key=24')
            self.step(.5, 'type=Bliss')
        self.preview = machine / 'preview.bmp'
        self.picture = machine / 'C/WINDOWS/Web/Wallpaper' / ('Autumn.jpg' if fresh else 'Bliss.bmp')
        self.step(1.5, f'shot={self.preview}')
        self.step(.5, 'button=OK' if fresh else 'button=Cancel')
        self.check(2.3)
        self.step(.2, f'shot={machine}/done.bmp')

    def cycle(self):
        # New cabinets cascade. Anchor clicks to the current XP window, not
        # the absolute position the first cabinet occupied at startup.
        self.open_folder('My Computer')
        self.check(.7, COMPUTER)
        self.step(.2, 'click=236,42@CabinetWClass|My Computer')
        self.check(.5, COMPUTER, POPUP)
        self.step(.2, 'click=50,54@#32768')
        self.step(.3, 'wait=#32770|About Windows')
        self.check(.5, ABOUT, COMPUTER)
        self.step(.3, 'button=OK')
        self.check(.6, COMPUTER)
        # Group headers in XP's Tiles view move the drive independently
        # of its cabinet. Activate the volume by its actual name.
        self.step(.3, 'key=24')
        self.step(.2, 'type=neoXP')
        self.step(.7, 'key=0d')
        self.check(1.2, ('CabinetWClass', 'neoXP (C:)'))
        self.step(.3, 'keydown=12')
        self.step(.1, 'key=25')
        self.step(.1, 'keyup=12')
        self.check(1, COMPUTER)
        self.step(.3, 'close=My Computer')
        self.check(.9)
        self.step(.3, 'rclick=420,200')
        self.check(.6, DESKTOP, POPUP)
        self.step(.2, 'key=1b')
        self.check(.6)
        self.step(.3, f'click=22,{self.size[1]-16}')
        self.step(.3, 'wait=DV2ControlHost|Start Menu')
        self.check(.5, ('DV2ControlHost', 'Start Menu'))
        self.step(.2, 'key=52')
        self.step(.3, 'wait=#32770|Run')
        # Leave Start before its normal hover tooltip appears over the
        # next application. A stale popup must still fail the checks.
        self.step(.2, 'move=620,500')
        self.check(.3, ('#32770', 'Run'))
        self.step(.2, 'type=calc')
        self.step(.4, 'key=0d')
        self.step(.4, 'wait=SciCalc|Calculator')
        self.check(.7, ('SciCalc', 'Calculator'))
        self.step(.3, 'close=Calculator')
        self.samples.append(len(self.frames))
        self.check(1.1)

    def verify(self, log, require_disc):
        if COMCTL_V6.lower() not in log.lower():
            raise AssertionError('Explorer did not load the installed XP SP3 common controls')
        frames = tops(log)
        focus = re.findall(r'^NEO98 HOST tops .*?focus=(\w+)', log, re.M)
        counts = [{k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', line)}
                  for line in log.splitlines() if line.startswith('NEO98 HOST resources ')]
        if not len(frames) == len(self.frames) == len(focus) == len(counts):
            raise AssertionError(f'Reached {len(frames)} of {len(self.frames)} window checks')
        if any(c['failed_children'] for c in counts):
            raise AssertionError('A child failed before returning to the desktop')
        if require_disc and not all(c['host_discs'] for c in counts):
            raise AssertionError('The host did not report a mounted optical disc throughout the session')
        shell, cabinet = None, None
        for i, (frame, expected, key, sample) in enumerate(zip(frames, self.frames, focus, counts)):
            visible = [w for w in frame['windows'] if w['visible']]
            classes = [w['class'] for w in visible]
            allowed = (DESKTOP, TRAY, *(w for w in expected if w != DESKTOP))
            if Counter(classes) != Counter(klass for klass, _ in allowed):
                raise AssertionError(f'Extra or missing window at check {i+1} ({expected[0][0]})')
            windows = {w['class']: w for w in visible}
            current = windows['Progman']['id'], windows['Shell_TrayWnd']['id']
            # The host reports a bit for each drive letter with an attached volume.
            if shell not in (None, current) or sample['mounted'] != 1 << 2:
                raise AssertionError(f'Shell was recreated or attached another drive at check {i+1}')
            shell = current
            for klass, title in expected:
                if title and windows[klass]['title'] != title:
                    raise AssertionError(f'Expected {title} at check {i+1}')
            if expected[0] == ('#32770', 'Display Properties'):
                wallpaper(self.preview, self.picture, self.size, dialog=windows['#32770']['frame'])
            if frame['foreground'] != windows[expected[0][0]]['id'] or key == '0':
                raise AssertionError(f'Focus did not follow {expected[0][0]} at check {i+1}')
            if 'CabinetWClass' in windows:
                if cabinet not in (None, windows['CabinetWClass']['id']):
                    raise AssertionError('Folder navigation replaced the cabinet')
                cabinet = windows['CabinetWClass']['id']
            else:
                cabinet = None
            if expected == (DESKTOP, POPUP):
                if key != focus[i-1] or (self.frames[i+1] == (DESKTOP,) and key != focus[i+1]):
                    raise AssertionError('Opening or dismissing the menu lost desktop list focus')
        for exe, count in ((NOTEPAD, 1), (CALC, len(self.samples))):
            if log.lower().count(f'createprocess application="{exe.lower()}"') != count:
                raise AssertionError('Unexpected application launch count')
        if log.count('title=Version 5.1 (Build 2600') < len(self.samples):
            raise AssertionError('An About dialog did not identify Windows XP')
        if 'class=Edit title=Private XP fixture' not in log:
            raise AssertionError('Notepad did not display the copied fixture')
        samples = [counts[i] for i in self.samples]
        check_resources(samples)
        return len(frames), min(c['host_discs'] for c in counts)


def check_resources(samples):
    if any(s['processes'] != 1 or s['menus'] != 0 for s in samples):
        raise AssertionError('A child or menu survived its close')
    if len(samples) < 4:
        return
    # Compare equivalent idle points after the first two runs have loaded
    # shared libraries, initialized GDI caches and started XP shell workers.
    steady = samples[2:]
    for key, allowance in [('windows', 0), ('gdi', 0), ('kernel', 0), ('threads', 1),
                           ('heap_bytes', 0), ('committed_pages', 16)]:
        values = [s[key] for s in steady]
        if values[-1] - min(values) > allowance or all(b > a for a, b in zip(values, values[1:])):
            raise AssertionError(f'Repeated growth in {key} after close: {values}')
    print('Idle counts ' + ', '.join(f'{key}={steady[-1][key]}' for key in
          ('windows', 'gdi', 'kernel', 'threads', 'heap_bytes', 'committed_pages')), flush=True)


def wallpaper(shot, path, size, *, dialog=None):
    with Image.open(shot) as screen, Image.open(path) as picture:
        if screen.size != size:
            raise AssertionError(f'Unexpected resolution {screen.size}')
        if dialog is None:
            area = (120, 30, size[0]-30, size[1]-65)
            target = picture.convert('RGB').resize(size).crop(area)
            tolerance = 16
        else:
            # The XP preview monitor moves with the cascaded property sheet.
            x, y = dialog[:2]
            area = (x+125, y+91, x+277, y+203)
            target = picture.convert('RGB').resize((152, 112))
            tolerance = 24
        delta = ImageChops.difference(screen.convert('RGB').crop(area), target)
        if max(ImageStat.Stat(delta).mean) > tolerance:
            raise AssertionError('Wallpaper did not match the expected XP image')


def run(host, machine, size, fresh, require_disc):
    resolution = f'{size[0]}x{size[1]}'
    print('Testing', resolution, 'fresh journal' if fresh else 'cold restart', flush=True)
    for shot in ('boot.bmp', 'preview.bmp', 'done.bmp'):
        (machine / shot).unlink(missing_ok=True)
    test = Session(machine, size)
    test.document(machine, fresh)
    test.wallpaper(machine, fresh)
    test.step(.2, f'pbtext={machine}/sample.txt')
    for _ in range(6 if fresh else 1):
        test.cycle()
    test.step(.4, 'menu=quit')
    home = machine.parent
    env = {k: v for k, v in os.environ.items() if not k.startswith(('NEO98_', 'NEOXP_'))}
    deadline = int(test.time) + 30
    env.update(HOME=str(home), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_LOG_DIR=str(machine / 'logs'), NEO98_HOST_PASTEBOARD='unique',
               NEO98_HOST_INPUT=';'.join(test.steps), NEO98_HOST_DEADLINE=str(deadline))
    # Deliberately omit --machine and --exe. The normal XP selector must
    # ignore the stale machine and program in the private settings.ini.
    with tempfile.TemporaryFile(dir=machine) as output:
        result = subprocess.run([host, '--offline', '--no-microphone', '--desktop', resolution],
                                env=env, cwd=machine, stdout=output, stderr=subprocess.STDOUT,
                                timeout=deadline+12)
        output.seek(0)
        log = output.read().decode(errors='replace')
    # Guest logs can contain registry and personal data. Never echo a line.
    markers = (f'drive C: {machine}/C', 'registry starts from XP SYSTEM and SOFTWARE',
               'neoXP XP-only data loaded', r'DLL mapped C:\WINDOWS\system32\shell32.dll ',
               'Service Pack 3)', 'menu-script quit ok',
               f'input pbtext {machine}/sample.txt ok', 'OleGetClipboard')
    if result.returncode or ERROR.search(log) or any(m not in log for m in markers):
        count = log.count('NEO98 HOST tops ')
        raise AssertionError(f'Guest or selector failure after {count} checks (exit {result.returncode})')
    checks, discs = test.verify(log, require_disc)
    pictures = machine / 'C/WINDOWS/Web/Wallpaper'
    wallpaper(machine / 'boot.bmp', pictures / ('Bliss.bmp' if fresh else 'Autumn.jpg'), size)
    wallpaper(machine / 'done.bmp', pictures / 'Autumn.jpg', size)
    print(f'PASS {checks} window checks, XP wallpaper, only C mounted, host disc count {discs}', flush=True)


def exercise(root, host, require_disc):
    source = root / 'C'
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Expected a native neoXP executable')
    if source.is_symlink() or not (source / '.neoxp-standalone').is_file():
        raise ValueError('Expected an XP-only source drive')
    original = hive_digests(source)
    for size in ((1024, 768), (1152, 864)):
        with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-session-') as temp:
            home = Path(temp).resolve()
            machine = home / 'neoXP-standalone'
            finder(host, machine, missing=True)
            machine.mkdir()
            drive = clone_xp_desktop(source, machine)
            docs = drive / 'Documents and Settings/Administrator/My Documents'
            if docs.resolve() != docs:
                raise ValueError('Expected a local Documents folder')
            if docs.exists():
                docs.rename(machine / 'saved-documents')
            docs.mkdir()
            source_file = drive / FILE
            with source_file.open('xb') as output:
                output.write(DATA)
            (machine / 'files.txt').write_text(str(source_file) + '\n')
            (machine / 'sample.txt').write_text('Nonempty private XP clipboard')
            for fresh in (True, False):
                run(host, machine, size, fresh, require_disc)
                if hive_digests(drive) != original or hive_digests(source) != original:
                    raise AssertionError('An XP source hive changed')
                if (machine / 'Runtime').exists() or (home / 'neoXP/C.registry').stat().st_size:
                    raise AssertionError('A legacy runtime or journal was used')
                if not (machine / 'C.registry').stat().st_size:
                    raise AssertionError('XP did not write its journal')
                if any(p.is_symlink() or p.read_bytes() != DATA for p in (source_file, docs / FILE)):
                    raise AssertionError('Copy or restart changed the fixture bytes')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    parser.add_argument('--require-host-disc', action='store_true')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve(), args.require_host_disc)
