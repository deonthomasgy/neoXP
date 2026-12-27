#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Test default launch and a second Finder launch on a private XP-only drive."""
import argparse
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import time

from host_window_lists import tops, window
from test_neoxp_apps import ROOT, NOTEPAD, hive_digests
from test_neoxp_desktop import CONTROL_ASSEMBLY, COMCTL_V6, clone_xp_desktop, open_desktop_item, run_desktop

CALC = r'C:\WINDOWS\system32\calc.exe'
EXPLORER = r'C:\WINDOWS\explorer.exe'
GUEST = {'SciCalc': CALC, 'Notepad': NOTEPAD, 'Shell_TrayWnd': EXPLORER}


def finder(host, machine, *, missing=False):
    """No app arguments, no settings overrides and an obsolete saved machine."""
    home = machine.parent
    legacy = home / 'neoXP'
    env = {k: v for k, v in os.environ.items() if not k.startswith(('NEO98_', 'NEOXP_'))}
    env.update(HOME=str(home), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_HOST_PASTEBOARD='unique',
               NEO98_HOST_DEADLINE='24')
    if missing:
        for name in ('C/.neo98-setup.json', 'C/WINDOWS/explorer.exe', 'C/WINDOWS/system32/ntdll.dll',
                     'Runtime/WINDOWS/SYSTEM.DAT', 'C.registry'):
            path = legacy / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch()
        for profile in (legacy, machine):
            settings = home / 'Library/Application Support' / profile.name / 'settings.ini'
            settings.parent.mkdir(parents=True)
            settings.write_text(f'machine={legacy}\ndesktop=1024x768\ngame.program={NOTEPAD}\n')
        result = subprocess.run([host], env=env, cwd=home, capture_output=True, timeout=12)
        if result.returncode != 11 or b'--xp-only' not in result.stdout or b'drive C:' in result.stdout:
            raise AssertionError('Missing XP drive did not stop before opening the legacy desktop')
        print('PASS missing XP drive cannot fall back to the compatibility desktop', flush=True)
        return

    # Changing the 9x boot shell on this private clone must not redirect XP.
    ini = machine / 'C/WINDOWS/SYSTEM.INI'
    if ini.resolve() != ini:
        raise ValueError('Unexpected SYSTEM.INI link')
    ini.write_bytes(b'[boot]\r\nshell=notepad.exe\r\n')
    steps = ['0:wait=Shell_TrayWnd', '2.5:dblclick=34,15', '3:wait=CabinetWClass|My Computer',
             '4.5:tops=1', '5:click=263,71', '5.8:click=289,135', '6.3:wait=#32770|About Windows',
             '7:tops=2', '8:key=1b', '9:tops=1', '10:menu=quit']
    env['NEO98_HOST_INPUT'] = ';'.join(steps)
    result = subprocess.run([host], env=env, cwd=home, capture_output=True, timeout=30)
    log = result.stdout.decode(errors='replace')
    expected = (f'drive C: {machine}/C', f'settings={home}/Library/Application Support/{machine.name}/settings.ini',
                'registry starts from XP SYSTEM and SOFTWARE', 'neoXP XP-only data loaded',
                'neoXP visual style: Windows XP (Luna Blue)', r'DLL mapped C:\WINDOWS\system32\shell32.dll ',
                'title=Version 5.1 (Build 2600', 'Service Pack 3)', 'End-User License Agreement',
                'menu-script quit ok')
    invalid = ('CRASHREPORT', 'FAULT BOX', 'Unimplemented API', 'EXCEPTION c0000005',
               'NEO98 HOST failed', 'NEO98 HOST deadline',
               'Windows Me', 'Windows Millennium', 'Windows 98', 'NeoMe', '<A>', '</A>',
               'SYSTEM.INI [boot]', 'DLL mapped C:\\WINDOWS\\SYSTEM\\', r'\WINDOWS\NEO98HW.EXE',
               'class=AutoRunMain')
    missing = [s for s in expected if s not in log]
    found = [s for s in invalid if s.lower() in log.lower()]
    if result.returncode or missing or found:
        raise AssertionError(f'XP launch exited {result.returncode}, missing {missing}, unexpected {found}')
    if COMCTL_V6.lower() not in log.lower():
        raise AssertionError('The installed XP SP3 common controls did not load')
    sound = machine / 'C/WINDOWS/Media/Windows XP Startup.wav'
    if not re.search(r'SOUND session name=SystemStart file=C:\\WINDOWS\\Media\\Windows XP Startup\.wav '
                     rf'bytes={sound.stat().st_size} wait=0 result=0', log, re.I):
        raise AssertionError('Expected the installed XP startup sound on the stock SP3 profile')
    frames = tops(log)
    if len(frames) != 3:
        raise AssertionError('Missing XP desktop or dialog snapshots')
    for frame, klass, title in zip(frames, ('CabinetWClass', '#32770', 'CabinetWClass'),
                                   ('My Computer', 'About Windows', 'My Computer'), strict=True):
        active = window(frame, klass)
        if not active or not active['visible'] or active['title'] != title or frame['foreground'] != active['id']:
            raise AssertionError(f'Expected focus on {title}')
    if window(frames[-1], '#32770') or (legacy / 'C.registry').stat().st_size:
        raise AssertionError('About Windows did not close or a legacy registry was modified')
    print('PASS regular app, XP startup sound, My Computer > Help > About Windows and Escape', flush=True)


def missing_controls(host, machine):
    # Keep an incomplete installation on XP's own older controls and raster
    # fonts. Only move the optional files in this test's APFS clone.
    windows = machine / 'C/WINDOWS'
    controls = windows / 'WinSxS' / CONTROL_ASSEMBLY / 'comctl32.dll'
    files = [controls] + [windows / 'Fonts' / name for name in
                          ('tahoma.ttf', 'tahomabd.ttf', 'trebucbd.ttf', 'framd.ttf')]
    for path in files:
        if path.resolve() != path or not path.is_file():
            raise ValueError('Expected a complete local SP3 installation on the test clone')
        path.rename(machine / path.name)
    steps = ['0:wait=Shell_TrayWnd', *open_desktop_item(2.3, 'My Computer'), '5:tops=1',
             '5.4:click=263,71', '6.2:click=289,135', '7:wait=#32770|About Windows',
             '8:tops=2', '8.3:key=1b', '9.2:tops=1', '10:menu=quit']
    log = run_desktop(host, machine, steps, ('--desktop', '1024x768', '--exe', EXPLORER))
    expected = (r'DLL mapped C:\WINDOWS\system32\comctl32.dll ', 'Version 5.1 (Build 2600', 'Service Pack 3)')
    forbidden = (COMCTL_V6, 'DLL mapped C:\\WINDOWS\\SYSTEM\\', 'Windows Me', 'Windows 98')
    if any(x.lower() not in log.lower() for x in expected) or any(x.lower() in log.lower() for x in forbidden):
        raise AssertionError('Missing optional files changed shell identity or control provider')
    for frame, title in zip(tops(log), ('My Computer', 'About Windows', 'My Computer'), strict=True):
        if not any(w['visible'] and w['id'] == frame['foreground'] and w['title'] == title
                   for w in frame['windows']):
            raise AssertionError('Expected focus on ' + title)
    print('PASS XP System32 controls and raster fonts when the SP3 assembly and Luna fonts are absent', flush=True)


def pair(host, machine, first, second, *, regular_app=False):
    ready = machine / 'ready.bmp'
    ready.unlink(missing_ok=True)
    steps = [f'0:wait={first}', f'0.6:shot={ready}', f'1:wait={second}', '2:tops=1']
    closing, remaining = (second, first) if first == 'Shell_TrayWnd' else (first, second)
    close = 'Calculator' if closing == 'SciCalc' else 'Untitled - Notepad'
    steps.extend([f'2.4:close={close}', f'3:wait={remaining}', '3.5:tops=1'])
    steps.append('5:menu=quit')
    env = {k: v for k, v in os.environ.items() if not k.startswith(('NEO98_', 'NEOXP_'))}
    env.update(HOME=str(machine.parent), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_HOST_PASTEBOARD='unique',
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
            launch = [host] if regular_app else [*base, '--exe', guest]
            request = subprocess.run(launch, env=env, cwd=machine, capture_output=True, timeout=10)
            if request.returncode or ('handed over: open ' + guest).lower().encode() not in request.stdout.lower():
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
                                'NEO98 HOST failed', 'NEO98 HOST deadline', 'Unimplemented API',
                                r'\COMMAND\START.EXE', r'\WINDOWS\NEO98HW.EXE')):
        raise AssertionError(f'Host failed during {first} to {second} launch')
    frames = tops(text)
    if not frames or not all((window(frames[0], klass) or {}).get('visible') for klass in (first, second)):
        raise AssertionError('Both windows should be present after a second launch')
    if (len(frames) != 2 or window(frames[1], closing) or
            not (window(frames[1], remaining) or {}).get('visible')):
        raise AssertionError(f'Closing {closing} did not leave {remaining} running')
    source = 'regular app' if regular_app else second
    print(f'PASS {first} then {source} in one XP-only profile', flush=True)


def theme_sounds(host, machine):
    # Replay the two records ThemeUI writes when changing a theme, then
    # distinguish that reset from an explicitly silent sound or scheme.
    journal = machine / 'C.registry'
    initial = journal.read_bytes()
    base = rb'HKEY_USERS\.Default\AppEvents\Schemes'
    event = base + rb'\Apps\.Default\SystemStart\.Current'

    def entry(key, value):
        header = struct.pack('<BH', 4 if value is None else 3, len(key)) + key + b'\0\0'
        if value is None:
            return header
        return header + struct.pack('<II', 1, len(value) + 1) + value + b'\0'

    env = {k: v for k, v in os.environ.items() if not k.startswith(('NEO98_', 'NEOXP_'))}
    env.update(HOME=str(machine.parent), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_HOST_PASTEBOARD='unique', NEO98_HOST_DEADLINE='10',
               NEO98_HOST_INPUT='0:wait=Shell_TrayWnd;1.8:menu=quit')
    for scheme, value, audible in ((b'.current', None, True), (b'.Current', b'', False),
                                   (b'.None', None, False)):
        journal.write_bytes(initial + entry(event, value) + entry(base, scheme))
        result = subprocess.run([host], env=env, cwd=machine.parent, capture_output=True, timeout=17)
        log = result.stdout
        sound = (rb'file=C:\WINDOWS\Media\Windows XP Startup.wav' if audible else b'file=<none>')
        if (result.returncode or b'menu-script quit ok' not in log or b'CRASHREPORT' in log or
                b'NEO98 HOST deadline' in log or b'NEO98 HOST failed' in log or
                b'SOUND session name=SystemStart ' + sound not in log):
            raise AssertionError('Unexpected XP startup sound after changing themes')
    print('PASS XP theme sound inheritance, explicit silence and No Sounds', flush=True)


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    resources = host.parent.parent / 'Resources'
    if any((resources / path).exists() for path in ('NEO98HW.EXE', 'NEO98CAP.DRV', 'setup/tools/setup_win98.py')):
        raise AssertionError('Unexpected 9x tray, driver or setup files in the XP bundle')
    if (root / 'C').is_symlink() or not (root / 'C/.neoxp-standalone').is_file():
        raise ValueError('Expected a standalone profile')
    with tempfile.TemporaryDirectory(prefix='neoxp-shared-') as folder:
        machine = Path(folder).resolve() / 'neoXP-standalone'
        finder(host, machine, missing=True)
        machine.mkdir()
        clone_xp_desktop(root / 'C', machine)
        before = hive_digests(machine / 'C')
        finder(host, machine)
        pair(host, machine, 'Notepad', 'SciCalc')
        pair(host, machine, 'SciCalc', 'Notepad')
        pair(host, machine, 'Shell_TrayWnd', 'Notepad')
        pair(host, machine, 'Notepad', 'Shell_TrayWnd')
        pair(host, machine, 'Notepad', 'Shell_TrayWnd', regular_app=True)
        theme_sounds(host, machine)
        missing_controls(host, machine)
        if before != hive_digests(machine / 'C') or (machine / 'Runtime').exists():
            raise AssertionError('Standalone profile changed its NT hives or added a runtime layer')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
