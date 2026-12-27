#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise both Properties commands in an isolated copy of an English XP profile.

Run on macOS with build/analysis-venv/bin/python. All injected input targets a
dummy SDL display. The user's drive, settings and registry remain untouched.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from PIL import Image

import import_xp

ROOT = Path(__file__).resolve().parents[1]
FOLDER_VIEW = '@/CabinetWClass/SHELLDLL_DefView/SysListView32'
CONTROL_ASSEMBLY = ('x86_Microsoft.Windows.Common-Controls_'
                    '6595b64144ccf1df_6.0.2600.5512_x-ww_35d4ce83')
COMCTL_V6 = rf'DLL mapped C:\WINDOWS\WinSxS\{CONTROL_ASSEMBLY}\comctl32.dll '


def open_desktop_item(start, title, position='320,301'):
    # Return focus to the icon view, then navigate by display name. Both the
    # saved positions and the order can change when the desktop is resized.
    return [f'{start+delay:.1f}:{action}' for delay, action in (
        (0, f'click={position}'), (.3, 'key=24'), (.6, f'type={title}'), (1.4, 'key=0d'),
        (1.8, f'wait=CabinetWClass|{title}'))]


def clone_xp_desktop(source, machine):
    """Give coordinate-driven tests an empty Desktop on their own APFS copy."""
    drive = machine / 'C'
    if (source.name != 'C' or source.is_symlink() or not (source / '.neoxp-standalone').is_file()
            or drive.exists() or drive.is_symlink() or machine.resolve() != machine):
        raise ValueError('Expected an XP-only source and a new private machine')
    subprocess.run(['cp', '-cR', source, machine], check=True)
    # Item placement depends on desktop contents and saved positions. Park
    # user-created items outside the clone so scripted input cannot reach them.
    for user in ('Administrator', 'All Users'):
        desktop = drive / 'Documents and Settings' / user / 'Desktop'
        if desktop.resolve() != desktop:
            raise ValueError('Expected local desktop directories')
        if desktop.exists():
            desktop.rename(machine / ('saved-' + user))
        desktop.mkdir(parents=True)
    return drive


def run_desktop(host, machine, steps, extra_args=('--desktop', '1024x768'), *, classic=False):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('NEO98_', 'NEOXP_'))}
    env.update(HOME=str(machine), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_HOST_PASTEBOARD='unique',
               NEO98_SETTINGS_DIR=str(machine / 'settings'), NEO98_LOG_DIR=str(machine / 'logs'),
               NEO98_HOST_INPUT=';'.join(steps), NEO98_HOST_DEADLINE='55')
    if classic:
        env['NEOXP_CLASSIC'] = '1'
    result = subprocess.run([host, '--machine', str(machine), '--offline',
                             '--no-microphone', *extra_args],
                            env=env, cwd=machine, capture_output=True, timeout=70)
    log = result.stdout.decode(errors='replace')
    # Session logs can contain user-specific registry data. Only report the
    # name of the failed step. Never emit the log or a registration dialog.
    if f'drive C: {machine}/C' not in log:
        raise RuntimeError('The native host did not open the test profile')
    if r'\WINDOWS\NEO98HW.EXE' in log.upper() or 'class=AutoRunMain' in log:
        raise AssertionError('XP desktop automatically launched the 9x tray helper or a mounted disc')
    failures = ('FAULT BOX', 'CRASHREPORT', 'NEO98 HOST failed', 'NEO98 HOST deadline', 'EXCEPTION c0000005',
                'Unimplemented API', 'UNIMPLEMENTED EXPORT', ': no window /')
    if result.returncode or 'menu-script quit ok' not in log or any(s in log for s in failures):
        last = next((line for line in reversed(log.splitlines())
                     if line.startswith('NEO98 HOST input ') and len(line) < 120), 'startup')
        action = last.split(' ')[3] if last.startswith('NEO98 HOST input ') else 'startup'
        raise RuntimeError(f'Desktop test stopped after {action.split("=")[0]}, exit code {result.returncode}')
    return log


def check_wallpaper(screen, picture):
    # Check the actual desktop, outside icons, the clock and the taskbar.
    # Stretch mode maps the full source image to the 1024x768 display.
    with Image.open(screen) as shot, Image.open(picture) as original:
        if shot.size != (1024, 768):
            raise AssertionError(f'Unexpected desktop size {shot.size}')
        diff = []
        for y in range(32, 720, 21):
            for x in range(120, 1000, 21):
                pixel = shot.getpixel((x, y))
                target = original.getpixel((x * original.width // shot.width,
                                            y * original.height // shot.height))
                diff.extend(abs(a - b) for a, b in zip(pixel[:3], target[:3]))
        if sum(diff) / len(diff) > 20:
            raise AssertionError(f'{screen.name} did not show {picture.name}')


def check_system_launchers(host, machine):
    # Exercise both legacy spellings without Explorer. Only the installed
    # XP helper in System32 should run, even in an older imported profile.
    for exe, command in (
        ('control.exe', 'control.exe sysdm.cpl'),
        (r'C:\WINDOWS\RUNDLL32.EXE', 'rundll32.exe shell32.dll,Control_RunDLL sysdm.cpl'),
    ):
        log = run_desktop(host, machine, [
            '0:wait=#32770|System Properties', '2:tops=1', '3:menu=quit',
        ], ('--desktop', '1024x768', '--exe', exe, '--command', command)).lower()
        if ('class=#32770 title=system properties' not in log or
                r'dll mapped c:\windows\system32\sysdm.cpl ' not in log or
                (exe == 'control.exe' and r'neoxp resolved system32\rundll32.exe' not in log)):
            raise AssertionError(f'{exe} did not launch XP System Properties')
    print('PASS XP Control Panel and RunDLL32 launchers', flush=True)


def exercise(root, support, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    import_xp.check_xp(root / 'C')
    with tempfile.TemporaryDirectory(prefix='neoxp-desktop-') as folder:
        machine = Path(folder).resolve()
        for name in ('C', 'Runtime'):
            source = root / name
            if not source.is_dir() or source.is_symlink():
                raise ValueError(f'Expected an imported {name} directory')
            subprocess.run(['cp', '-cR', source, machine], check=True)
        # Start the test at Bliss regardless of the owner's current wallpaper.
        import_xp.compatibility_registry(support, machine / 'C')
        pictures = machine / 'C/WINDOWS/Web/Wallpaper'
        before, cancelled, changed, restart = [
            machine / (name + '.ppm') for name in ('before', 'cancelled', 'changed', 'restart')]
        steps = [
            '0:wait=Shell_TrayWnd', f'3:shot={before}',
            '3.5:rclick=36,94', '4:click=89,207', '4.1:wait=#32770|System Properties',
            '4.8:tops=2', '5:click=175,45@#32770|System Properties', '6:tops=2',
            '6.5:key=1b', '7.5:rclick=262,250', '8:click=310,415',
            '8.1:wait=#32770|Display Properties',
            # The XP sheet starts at Background. Cancel a real selection
            # and reopen the sheet before applying the installed JPEG.
            '9:click=63,340@#32770|Display Properties', '10:button=Cancel',
            '10.5:move=780,540', f'11.5:shot={cancelled}',
            '12:rclick=262,250', '12.5:click=310,415',
            '12.6:wait=#32770|Display Properties',
            '13.5:click=63,340@#32770|Display Properties', '14.5:button=OK',
            '14.6:wait=#32770|Internet Explorer', '15.1:key=0d',
            '15.5:move=780,540', f'19:shot={changed}', '20:menu=quit',
        ]
        log = run_desktop(host, machine, steps)
        for applet in ('sysdm.cpl', 'desk.cpl'):
            if 'control_rundll ' + applet not in log.lower():
                raise AssertionError(f'Shell failed to launch {applet}')
        if (r'dll mapped c:\windows\system32\sysdm.cpl ' not in log.lower()
                or r'win16 hosted library c:\windows\system\sysdm.cpl' in log.lower()):
            raise AssertionError('The XP System Properties control panel was not loaded')
        for name in ('desk.cpl', 'themeui.dll'):
            if 'dll mapped c:\\windows\\system32\\' + name + ' ' not in log.lower():
                raise AssertionError(f'XP Display Properties did not load {name}')
        if 'EXCEPTION c0000005' in log:
            raise AssertionError('A guest page fault occurred in the desktop test')
        for text in ('Microsoft Windows XP', 'Professional', 'Version 2002', 'Service Pack 3',
                     '&Device Manager', 'Hardware &Profiles'):
            if 'title=' + text not in log:
                raise AssertionError(f'Missing XP System Properties field {text}')
        if '0 bytes of RAM' in log or 'Unknown Intel P6 processor' in log:
            raise AssertionError('System Properties could not read the guest hardware')
        check_wallpaper(before, pictures / 'Bliss.bmp')
        check_wallpaper(cancelled, pictures / 'Bliss.bmp')
        check_wallpaper(changed, pictures / 'Autumn.jpg')
        run_desktop(host, machine, ['0:wait=Shell_TrayWnd', f'5:shot={restart}', '6:menu=quit'])
        check_wallpaper(restart, pictures / 'Autumn.jpg')
        print('PASS My Computer Properties, Display Properties, JPEG wallpaper and persistence')
        check_system_launchers(host, machine)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP')
    parser.add_argument('--support', type=Path, default=Path.home() / 'NeoMe/C')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.support.resolve(), args.host.resolve())
