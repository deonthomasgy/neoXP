#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Test default launch and a second Finder launch on a private XP-only drive."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time

from host_window_lists import tops, window
from test_neoxp_apps import ROOT, NOTEPAD, hive_digests

CALC = r'C:\WINDOWS\system32\calc.exe'
EXPLORER = r'C:\WINDOWS\explorer.exe'
GUEST = {'SciCalc': CALC, 'Notepad': NOTEPAD, 'Shell_TrayWnd': EXPLORER}


def pair(host, machine, first, second):
    ready = machine / 'ready.bmp'
    ready.unlink(missing_ok=True)
    steps = [f'0:wait={first}', f'0.6:shot={ready}', f'1:wait={second}', '2:tops=1']
    closing, remaining = (second, first) if first == 'Shell_TrayWnd' else (first, second)
    close = 'Calculator' if closing == 'SciCalc' else 'Untitled - Notepad'
    steps.extend([f'2.4:close={close}', f'3:wait={remaining}', '3.5:tops=1'])
    steps.append('5:menu=quit')
    env = {k: v for k, v in os.environ.items() if not k.startswith(('NEO98_', 'NEOXP_'))}
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_SETTINGS_DIR=str(machine / 'settings'), NEO98_LOG_DIR=str(machine / 'logs'),
               NEO98_HOST_DEADLINE='24')
    base = [host, '--machine', machine]
    args = base + (['--exe', GUEST[first]] if first != 'Notepad' else [])
    # Use a file so even a verbose host can reach its first window without
    # stalling on a full pipe. Never print the guest session log.
    with tempfile.TemporaryFile() as log:
        process = subprocess.Popen(args, env=dict(env, NEO98_HOST_INPUT=';'.join(steps)), cwd=machine,
                                   stdout=log, stderr=subprocess.STDOUT)
        try:
            end = time.monotonic() + 15
            while not ready.is_file() and process.poll() is None and time.monotonic() < end:
                time.sleep(0.05)
            if not ready.is_file():
                raise AssertionError(f'{first} did not start in the standalone profile')
            guest = GUEST[second]
            request = subprocess.run([*base, '--exe', guest], env=env, cwd=machine, capture_output=True, timeout=10)
            if request.returncode or ('handed over: open ' + guest).encode() not in request.stdout:
                raise AssertionError('Second launch failed to hand the program to the first process')
            process.wait(timeout=28)
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
        log.seek(0)
        text = log.read().decode(errors='replace')
    if process.returncode or 'menu-script quit ok' not in text or any(
            s in text for s in ('FAULT BOX', 'CRASHREPORT', 'EXCEPTION c0000005', 'DLL dependency load failed',
                                r'\COMMAND\START.EXE', r'\WINDOWS\NEO98HW.EXE')):
        raise AssertionError(f'Host failed during {first} to {second} launch')
    frames = tops(text)
    if not frames or not all((window(frames[0], klass) or {}).get('visible') for klass in (first, second)):
        raise AssertionError('Both windows should be present after a second launch')
    if (len(frames) != 2 or window(frames[1], closing) or
            not (window(frames[1], remaining) or {}).get('visible')):
        raise AssertionError(f'Closing {closing} did not leave {remaining} running')
    print(f'PASS {first} then {second} in one XP-only profile', flush=True)


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    if (root / 'C').is_symlink() or not (root / 'C/.neoxp-standalone').is_file():
        raise ValueError('Expected a standalone profile')
    with tempfile.TemporaryDirectory(prefix='neoxp-shared-') as folder:
        machine = Path(folder).resolve()
        subprocess.run(['cp', '-cR', root / 'C', machine], check=True)
        before = hive_digests(machine / 'C')
        pair(host, machine, 'Notepad', 'SciCalc')
        pair(host, machine, 'SciCalc', 'Notepad')
        pair(host, machine, 'Shell_TrayWnd', 'Notepad')
        pair(host, machine, 'Notepad', 'Shell_TrayWnd')
        if before != hive_digests(machine / 'C') or (machine / 'Runtime').exists():
            raise AssertionError('Standalone profile changed its NT hives or added a runtime layer')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
