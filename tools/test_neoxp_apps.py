#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise imported English XP programs on macOS.

Run with Python 3 after building the native neoXP host. All input goes to an
SDL dummy display. The test uses private APFS copies of C, Runtime and the
registry, and never launches Windows Setup. With --xp-only only C is
copied and the journal is created fresh by the native host.
If the XP-only profile includes Pinball, check its startup and clean exit.
"""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
NOTEPAD = r'C:\WINDOWS\system32\notepad.exe'


def hive_digests(drive):
    config = drive / 'WINDOWS/system32/config'
    if config.resolve() != config:
        raise ValueError('Unexpected link in the XP registry directory')
    values = []
    for name in ('system', 'software'):
        hive = config / name
        if hive.is_symlink() or not hive.is_file():
            raise ValueError(f'Expected the imported {name} hive')
        digest = hashlib.sha256()
        with hive.open('rb') as stream:
            for part in iter(lambda: stream.read(1024 * 1024), b''):
                digest.update(part)
        values.append(digest.digest())
    return values


def run(host, machine, app, steps, document=None, *, expect_exit=False, command_line=None):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('NEO98_', 'NEOXP_'))}
    env.update(HOME=str(machine), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_HOST_PASTEBOARD='unique',
               NEO98_SETTINGS_DIR=str(machine / 'settings'), NEO98_LOG_DIR=str(machine / 'logs'),
               NEO98_HOST_INPUT=';'.join(steps), NEO98_HOST_DEADLINE='30')
    standalone = (machine / 'C/.neoxp-standalone').is_file()
    args = [host, '--machine', machine, '--offline', '--no-microphone', '--exe', app,
            '--directory', 'C:\\' if standalone else r'C:\My Documents']
    if command_line:
        args.extend(['--command', command_line])
    elif document:
        args.extend(['--command', app + ' C:\\' + document])
    result = subprocess.run(args, env=env, cwd=machine, capture_output=True, timeout=45)
    log = result.stdout.decode(errors='replace')
    # Avoid printing registry entries or other contents of the private copy.
    finished = ('NEO98 HOST exited code=0 ' in log and 'menu-script quit' not in log
                if expect_exit else 'menu-script quit ok' in log)
    if (result.returncode or f'drive C: {machine}/C' not in log or not finished
            or 'FAULT BOX' in log or 'CRASHREPORT' in log or 'NEO98 HOST deadline' in log):
        raise RuntimeError(f'Native app test failed for {app}, exit code {result.returncode}')
    if standalone and ('neoXP XP-only data loaded' not in log or 'registry starts from XP SYSTEM and SOFTWARE' not in log
                       or 'DLL dependency load failed' in log or (machine / 'Runtime').exists()):
        raise RuntimeError('Expected only the XP runtime and NT registry hives')
    return log


def exercise(root, host, standalone=False):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    with tempfile.TemporaryDirectory(prefix='neoxp-apps-') as folder:
        machine = Path(folder).resolve()
        for name in (('C',) if standalone else ('C', 'Runtime', 'C.registry')):
            source = root / name
            if source.is_symlink() or not (source.is_file() if name == 'C.registry' else source.is_dir()):
                raise ValueError(f'Expected an imported {name}')
            subprocess.run(['cp', '-cR', source, machine], check=True)
        drive = machine / 'C'
        if standalone:
            if not (drive / '.neoxp-standalone').is_file():
                raise ValueError('Expected an XP-only profile')
            if any((drive / 'WINDOWS' / path).exists() for path in ('SYSTEM.DAT', 'USER.DAT', 'SYSTEM/CP_1252.NLS')):
                raise ValueError('Unexpected legacy runtime files on the XP drive')
            hives = hive_digests(drive)
            pinball = drive / 'Program Files/Windows NT/Pinball/PINBALL.EXE'
            if pinball.is_file():
                if pinball.resolve() != pinball:
                    raise ValueError('Unexpected link to the installed executable')
                title = '3D Pinball for Windows - Space Cadet'
                log = run(host, machine, r'C:\Program Files\Windows NT\Pinball\PINBALL.EXE', [
                    '0:wait=|' + title, '0.6:tops=1', '2:tops=1', '2.4:keydown=12',
                    '2.5:key=73', '2.6:keyup=12', '4:menu=quit'], expect_exit=True)
                frames = re.findall(r'NEO98 HOST top .*visible=1 .*title=' + re.escape(title), log)
                if (len(frames) != 2 or 'MessageBoxA' in log or 'Unimplemented API' in log
                        or r'dll mapped c:\windows\system32\msvcrt.dll ' not in log.lower()):
                    raise AssertionError('Installed Pinball failed startup or clean exit')
                print('PASS XP-only Pinball startup and clean exit')
        note = drive / 'npcheck.txt'
        if note.exists() or note.is_symlink():
            raise ValueError('npcheck.txt already exists in the test profile')

        log = run(host, machine, r'C:\WINDOWS\system32\calc.exe', [
            '0:wait=SciCalc|Calculator', '0.6:tops=2',
            '1:key=32', '1.3:key=6b', '1.6:key=33', '2:key=0d', '2.4:tops=2', '3:menu=quit'])
        display = re.findall(r'NEO98 HOST child .*class=Edit title=([^\r\n]*)', log)
        if [line.strip() for line in display] != ['0.', '5.']:
            raise AssertionError('Calculator failed to initialize or compute 2 + 3')

        # Open the installed About dialog twice and dismiss it with OK
        # then Escape. Alt+F4 must let Notepad exit on its own. The final
        # host Quit is only a timeout fallback if a prompt has blocked it.
        log = run(host, machine, NOTEPAD, [
            '0:wait=Notepad|Untitled - Notepad', '0.5:keydown=12', '0.6:key=48', '0.7:keyup=12',
            '1:key=41', '1.3:wait=#32770|About Notepad', '1.5:tops=2', '1.8:key=0d',
            '2.2:keydown=12', '2.3:key=48', '2.4:keyup=12', '2.7:key=41',
            '3:wait=#32770|About Notepad', '3.2:tops=2', '3.5:key=1b',
            '3.9:keydown=12', '4:key=73', '4.1:keyup=12', '5:menu=quit'], expect_exit=True)
        if (log.count('class=#32770 title=About Notepad') != 2
                or log.count('class=Static title=Version 5.1 (Build 2600') != 2
                or re.findall(r'modal dialog end result=(\d+)', log) != ['1', '2']
                or 'WinHelpW' not in log or 'MessageBoxW' in log):
            raise AssertionError('Notepad About, dialog dismissal or clean exit failed')

        if standalone:
            # Exercise View > Status Bar, the editor's context menu, then
            # View > Status Bar again. XP's USER32 supplies the window
            # system menu and the context menu used by the Edit control.
            log = run(host, machine, NOTEPAD, [
                '0:wait=Notepad', '0.4:type=Hello neoXP', '0.7:keydown=12', '0.8:key=56',
                '0.9:keyup=12', '1.2:key=53', '1.6:tops=2', '2:rclick=50,60@Notepad',
                '2.6:key=1b', '3:keydown=12', '3.1:key=56', '3.2:keyup=12',
                '3.5:key=53', '3.9:tops=2', '4.3:menu=quit', '5:button=No'])
            status = re.findall(r'NEO98 HOST child .*visible=([01]) .*class=msctls_statusbar32\b', log)
            if status != ['1', '0']:
                raise AssertionError('Notepad failed to show and hide its XP status bar')

        run(host, machine, r'C:\WINDOWS\notepad.exe', [
            '0:wait=Notepad|Untitled - Notepad', '0.6:type=Hello neoXP', '1:key=0d', '1.3:type=Second',
            '1.6:keydown=a2', '1.7:key=53', '1.8:keyup=a2', '2:wait=#32770|Save As',
            r'3:type=C:\npcheck.txt', '3.6:key=0d', '4:wait=Notepad|npcheck.txt - Notepad',
            '4.8:menu=quit'])
        initial = b'Hello neoXP\r\nSecond'
        if note.read_bytes() != initial:
            raise AssertionError('Notepad Save As did not preserve CRLF text')

        run(host, machine, NOTEPAD, [
            '0:wait=Notepad|Untitled - Notepad', '0.5:keydown=a2', '0.6:key=4f', '0.7:keyup=a2',
            '1:wait=#32770|Open', r'2:type=C:\npcheck.txt', '2.6:key=0d',
            '3:wait=Notepad|npcheck.txt - Notepad', '3.5:keydown=a2', '3.6:key=23', '3.7:keyup=a2',
            '4:type= line', '4.5:keydown=a2', '4.6:key=53', '4.7:keyup=a2', '5.5:menu=quit'])
        if note.read_bytes() != initial + b' line':
            raise AssertionError('Notepad Open, edit and Save failed to round-trip the file')

        note.write_bytes(b'first\r\nsecond row\r\nSecond row')
        run(host, machine, NOTEPAD, [
            '0:wait=Notepad|npcheck.txt - Notepad', '0.6:keydown=a2', '0.7:key=48', '0.8:keyup=a2',
            '1:wait=#32770|Replace', '1.3:type=second', '1.7:key=09', '2:type=changed',
            '2.5:button=Replace All', '3.2:key=1b', '3.6:keydown=a2', '3.7:key=53', '3.8:keyup=a2',
            '4.5:menu=quit'], note.name)
        if note.read_bytes() != b'first\r\nchanged row\r\nchanged row':
            raise AssertionError('Notepad Replace All failed a case-insensitive search')

        initial = b'caf\xe9\r\n'
        note.write_bytes(initial)
        run(host, machine, NOTEPAD, [
            '0:wait=Notepad|npcheck.txt - Notepad', '0.5:keydown=a2', '0.6:key=23', '0.7:keyup=a2',
            '1:key=74', '1.4:keydown=a2', '1.5:key=53', '1.6:keyup=a2', '2.4:menu=quit'], note.name)
        saved = note.read_bytes()
        if not saved.startswith(initial) or not re.fullmatch(rb'\d{1,2}:\d\d [AP]M \d+/\d+/\d+', saved[len(initial):]):
            raise AssertionError('Notepad failed to preserve ANSI text or insert its date and time')

        for data in (b'x' * 70000, '\ufeff\u4e16\u754c'.encode('utf-16-le')):
            note.write_bytes(data)
            # Dismiss the protection warning, then cancel its Save As dialog
            # before asking the host to quit. Both are modal in XP Notepad.
            log = run(host, machine, NOTEPAD, [
                '0:wait=Notepad|npcheck.txt - Notepad', '0.6:tops=2', '1:type=xyz',
                '1.4:keydown=a2', '1.5:key=53', '1.6:keyup=a2', '2.3:button=OK',
                '3.4:button=Cancel', '4.5:menu=quit', '5.8:button=No'], note.name)
            if 'neoXP cannot display this file' not in log or note.read_bytes() != data:
                raise AssertionError('Unsupported document was not protected from edits')
        if standalone:
            if hive_digests(drive) != hives or not (machine / 'C.registry').is_file():
                raise AssertionError('Expected unchanged NT hives and a separate native journal')
            print('PASS XP-only startup and unchanged SYSTEM and SOFTWARE hives')
        print('PASS XP Calculator, Notepad About, clean exit, Save As, Open, edits, Replace All, F5 and unsupported-file protection')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    parser.add_argument('--xp-only', action='store_true', help='Use only the marked XP C drive and no existing journal')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve(), args.xp_only)
