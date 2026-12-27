#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check XP task switching, notification icons and guest-only session transitions.

Run on macOS with build/analysis-venv/bin/python after building neoXP.
Requires clang, llvm-dlltool and lld-link for the freestanding tray client.
Only a private APFS clone receives input. No commands act on the host session.
"""
import argparse
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from PIL import Image, ImageChops

from host_window_lists import tops, window
from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import COMCTL_V6, clone_xp_desktop, open_desktop_item, run_desktop
from test_neoxp_explorer import children, start_item, task_color
from test_neoxp_launch import EXPLORER

START = ['0:wait=Shell_TrayWnd']
FAILURE = re.compile(r'FAULT BOX|CRASHREPORT|NEO98 HOST (?:failed|deadline)|EXCEPTION [0-9a-f]{8}|'
                     r'Unimplemented (?:API|export)|MISSING IMPORT|DLL dependency load failed|'
                     r'Session end skips unresponsive|class=AutoRunMain|\\WINDOWS\\NEO98HW\.EXE', re.I)


def snapshots(log, count):
    frames = tops(log)
    if COMCTL_V6.lower() not in log.lower():
        raise AssertionError('Explorer did not load the installed XP SP3 common controls')
    if FAILURE.search(log) or len(frames) != count:
        raise AssertionError(f'XP guest error or incomplete input ({len(frames)} of {count} checkpoints)')
    for index, frame in enumerate(frames):
        for name in ('Shell_TrayWnd', 'Progman'):
            if sum(w['class'] == name and w['visible'] for w in frame['windows']) != 1:
                raise AssertionError(f'Expected one visible {name} at checkpoint {index}')
        if window(frame, 'Shell_TrayWnd')['process'] != window(frame, 'Progman')['process']:
            raise AssertionError('Explorer did not own both desktop and taskbar')
    return frames


def foreground(frame, name, title=None):
    active = next((w for w in frame['windows'] if w['id'] == frame['foreground']), None)
    if (not active or not active['visible'] or active['style'] & 0x20000000 or
            active['class'] != name or (title and active['title'] != title)):
        raise AssertionError(f'Expected {title or name} in the foreground')


def desktop(host, machine, steps, size='1024x768'):
    return run_desktop(host, machine, START + steps, ('--desktop', size, '--exe', EXPLORER))


def tasks(host, machine):
    empty, active, hidden, restored, cleared = (machine / f'task-{i}.bmp' for i in range(5))
    log = desktop(host, machine, [
        f'1.9:shot={empty}',
        *open_desktop_item(2.1, 'My Computer'),
        *open_desktop_item(4.3, 'My Documents', '11,696'),
        '6.8:tops=2', '7:click=163,752', '7.4:move=500,500',
        '8.5:tops=1', f'8.6:shot={active}', '9:click=163,752', '9.4:move=500,500',
        '10.5:tops=1', f'10.6:shot={hidden}', '11:click=163,752', '11.4:move=500,500',
        '12.5:tops=1', f'12.6:shot={restored}', '13:click=337,752', '14.5:tops=1',
        '15:keydown=12', '15.1:key=09', '15.2:keyup=12', '16:tops=1',
        '16.3:keydown=12', '16.4:keydown=10', '16.5:key=09', '16.6:keyup=10', '16.7:keyup=12',
        '17.5:tops=1', '17.8:close=My Documents', '18.8:tops=1',
        '19:keydown=5b', '19.1:key=44', '19.2:keyup=5b', '20:tops=1', '20.3:keydown=5b',
        '20.4:key=44', '20.5:keyup=5b', '21.4:tops=1',
        # Keep the cursor outside the taskbar for the empty-band comparison.
        '21.5:move=500,500', '21.7:close=My Computer', f'22.9:shot={cleared}', '23.2:menu=quit'])
    for i, frame in enumerate(snapshots(log, 10)):
        folders = [w for w in frame['windows'] if w['class'] == 'CabinetWClass' and w['visible']]
        if len(folders) != (2 if i < 7 else 1):
            raise AssertionError(f'Wrong number of folders at checkpoint {i}')
        minimized = [w['title'] for w in folders if w['style'] & 0x20000000]
        if minimized != (['My Computer'] if i in (2, 8) else []):
            raise AssertionError(f'Unexpected minimized folder at checkpoint {i}')
        if i == 8:
            foreground(frame, 'WorkerW')
        else:
            foreground(frame, 'CabinetWClass', 'My Documents' if i in (0, 2, 4, 6) else 'My Computer')
    # A blank button can still activate its window. Verify the installed
    # v6 toolbar also paints its icon, label and active state, then erases
    # both buttons when the last window closes.
    bar, = children(log, 'MSTaskSwWClass', 'Running Applications')
    if task_color(hidden, bar) <= max(task_color(active, bar), task_color(restored, bar)):
        raise AssertionError('The active task should appear pressed')
    x, y = bar[:2]
    area = (x + 4, y + 4, x + 312, y + 22)
    with Image.open(empty) as before, Image.open(cleared) as after:
        if ImageChops.difference(before.crop(area), after.crop(area)).getbbox():
            raise AssertionError('Closed applications left stale task buttons')
    print('PASS XP task button colors and labels, minimize/restore, Alt+Tab, close and Show Desktop', flush=True)


def chooser(host, machine):
    # Exercise two Tab presses without changing z-order, then cancel and
    # commit independent selections. Only anonymous pixel statistics leave
    # the private test machine.
    shots = [machine / f'chooser-{i}.ppm' for i in range(6)]
    log = desktop(host, machine, [
        *open_desktop_item(2.4, 'My Computer'),
        *open_desktop_item(5.8, 'My Documents', '11,696'),
        '9.3:tops=1', f'9.5:shot={shots[0]}', '10:keydown=12', '10.1:key=09',
        f'11:shot={shots[1]}', '11.3:tops=1', '11.5:key=09', f'12.3:shot={shots[2]}',
        '12.5:tops=1', '12.7:key=1b', '13:keyup=12', f'13.8:shot={shots[3]}',
        '14:tops=1', '14.3:keydown=12', '14.5:key=09', f'15.3:shot={shots[4]}',
        '15.6:keyup=12', f'16.7:shot={shots[5]}', '17:tops=1', '17.4:menu=quit'])
    frames = snapshots(log, 5)
    for frame in frames[:-1]:
        foreground(frame, 'CabinetWClass', 'My Documents')
    foreground(frames[-1], 'CabinetWClass', 'My Computer')

    def center(path):
        with Image.open(path) as screen:
            return screen.crop((350, 340, 674, 428)).convert('RGB')

    before, second, first, canceled, again, done = map(center, shots)
    focus, plain = second.getpixel((54, 10)), second.getpixel((10, 10))
    if (focus == plain or first.getpixel((10, 10)) != focus or first.getpixel((54, 10)) != plain
            or again.getpixel((54, 10)) != focus):
        raise AssertionError('Alt+Tab selection did not follow the keyboard')
    icons = [first.crop((left, 14, left + 32, 46)) for left in (14, 58)]
    if (any(len(icon.getcolors(1024)) < 8 for icon in icons)
            or not ImageChops.difference(*icons).getbbox()):
        raise AssertionError('Missing or duplicate XP task icons in Alt+Tab')
    if (not ImageChops.difference(first, second).crop((12, 59, 296, 78)).getbbox()
            or ImageChops.difference(before, canceled).getbbox()
            or done.getpixel((54, 10)) == focus):
        raise AssertionError('Alt+Tab title or dismissal failed')
    print('PASS XP task chooser, icons, selected title, Escape and Alt release', flush=True)


def clock(host, machine):
    # A new desktop size can start with an alphabetically sorted layout.
    # Select My Computer by name so the final activation tests input focus.
    log = desktop(host, machine, [
        '2.7:rclick=577,581', '3.6:tops=2', '4:key=1b', '4.8:tops=1',
        '5:rclick=762,583', '6:tops=2', '6.4:key=1b', '7:tops=1',
        '7.8:rclick=577,582', '8.5:key=26', '8.7:key=0d', '10:tops=2', '10.6:key=1b',
        '11.2:tops=1', '11.5:dblclick=762,583', '14.3:tops=2', '14.6:key=1b',
        '15.6:tops=1', *open_desktop_item(16, 'My Computer'),
        '19.3:tops=1', '19.6:menu=quit'], '800x600')
    frames = snapshots(log, 9)
    for i in (0, 2):
        if not any(w['class'] == '#32768' and w['visible'] for w in frames[i]['windows']):
            raise AssertionError('Missing taskbar or clock menu')
    for i in (1, 3, 5, 7):
        if any(w['class'] in ('#32768', '#32770') and w['visible'] for w in frames[i]['windows']):
            raise AssertionError('Escape left a menu or dialog open')
    foreground(frames[4], '#32770', 'Taskbar and Start Menu Properties')
    foreground(frames[6], '#32770', 'Date and Time Properties')
    foreground(frames[8], 'CabinetWClass', 'My Computer')
    if (not re.search(r'class=TrayClockWClass title=\d+:\d\d', log) or 'class=ClockWndMain' not in log
            or r'dll mapped c:\windows\system32\timedate.cpl ' not in log.lower()):
        raise AssertionError('XP clock or installed Date and Time applet did not initialize')
    print('PASS 800x600 taskbar menus, Properties, XP tray clock and Date and Time', flush=True)


def panel_clock(host, machine):
    # Select by the applet's installed label so other Control Panel entries
    # can come and go without changing the action under test.
    log = desktop(host, machine, [
        '2.7:click=22,752', f'3.8:click={start_item("Control Panel")}', '5:wait=CabinetWClass|Control Panel',
        '7.6:key=24', '7.9:type=Date and Time', '8.8:tops=2', '9.1:key=0d',
        '10:wait=#32770|Date and Time Properties', '12:tops=2', '12.4:key=1b',
        # Enter must reopen the selected applet without a click or new selection.
        '13.6:tops=2', '14:key=0d', '16.5:tops=2', '16.9:key=1b', '18.2:tops=2',
        '18.6:key=24', '18.9:type=Add or Remove Programs', '20.2:key=0d',
        '22.9:tops=2', '23.3:close=Add or Remove Programs', '24.8:tops=2', '25.2:menu=quit'])
    frames = snapshots(log, 7)
    for i in (1, 3):
        foreground(frames[i], '#32770', 'Date and Time Properties')
    foreground(frames[5], 'NativeHWNDHost', 'Add or Remove Programs')
    if ('class=ClockWndMain' not in log
            or r'dll mapped c:\windows\system32\timedate.cpl ' not in log.lower()):
        raise AssertionError('Control Panel did not run the installed XP clock')
    # An active frame with no focused child cannot accept the next key.
    # In the DirectUI view, the list is under an invisible notification
    # sink. Match its actual focus handle even when its parent is hidden.
    pieces = log.split('NEO98 HOST tops ')[1:]
    focus = re.findall(r'^NEO98 HOST tops .*?focus=(\w+)', log, re.M)
    if len(focus) != len(frames):
        raise AssertionError('Missing Control Panel focus checkpoint')
    for i in (0, 2, 4, 6):
        foreground(frames[i], 'CabinetWClass', 'Control Panel')
        if frames[i]['foreground'] != frames[0]['foreground'] or focus[i] != focus[0] or not re.search(
                rf'^NEO98 HOST child id={focus[i]} .* class=SysListView32 ', pieces[i], re.M):
            raise AssertionError('An applet did not return keyboard focus to the original folder list')
    print('PASS Date and Time, Escape, Enter to reopen and keyboard launch of Add or Remove Programs',
          flush=True)


def tray_demo(machine):
    libs = []
    for dll, signatures in (
        ('USER32', 'RegisterClassA@4 CreateWindowExA@48 DefWindowProcA@16 LoadIconA@8 '
                   'ShowWindow@8 SetWindowTextA@8 GetMessageA@16 DispatchMessageA@4'),
        ('SHELL32', 'Shell_NotifyIconA@8 Shell_NotifyIconW@8'),
        ('KERNEL32', 'ExitProcess@4'),
    ):
        definition = machine / (dll + '.def')
        definition.write_text(f'LIBRARY {dll}.DLL\nEXPORTS\n' + '\n'.join(signatures.split()) + '\n')
        library = machine / (dll + '.lib')
        subprocess.run(['llvm-dlltool', '-m', 'i386', '-k', '-d', definition, '-l', library], check=True)
        libs.append(library)
    obj = machine / 'tray.obj'
    subprocess.run(['clang', '--target=i686-pc-windows-msvc', '-O1', '-ffreestanding', '-fno-stack-protector',
                    '-c', ROOT / 'tools/xp_session_tray.c', '-o', obj], check=True)
    subprocess.run(['lld-link', '/entry:mainCRTStartup', '/subsystem:windows', '/timestamp:0', '/nodefaultlib',
                    '/machine:x86', '/out:' + str(machine / 'C/SessionTray.exe'), obj, *libs], check=True)


def tray(host, machine):
    if (machine / 'C/SessionTray.exe').exists() or (machine / 'C/SessionTray.exe').is_symlink():
        raise ValueError('Unexpected existing tray fixture')
    tray_demo(machine)
    shot = machine / 'tray-icon.bmp'
    log = desktop(host, machine, [
        r'2.5:guestopen=C:\SessionTray.exe', '4.3:tops=2', f'4.5:shot={shot}',
        '5:click=940,750', '6:tops=2',
        '6.5:rclick=940,750', '7.5:tops=2', '7.9:close=Removed', '9.2:tops=1',
        *open_desktop_item(9.6, 'My Computer'), '12.5:tops=1', '13:menu=quit'])
    frames = snapshots(log, 5)
    for i, expected in enumerate(('Added', 'Updated', 'Removed')):
        client = window(frames[i], 'XpSessionTray')
        if not client or client['title'] != expected:
            raise AssertionError(f'Tray icon did not reach {expected}')
    pager = [tuple(map(int, box)) for box in re.findall(
        r'frame=(\d+),(\d+),(\d+),(\d+) .*?class=SysPager ', log)]
    if [right - left for left, _, right, _ in pager] != [22, 22, 0]:
        raise AssertionError('The tray failed to allocate and reclaim one icon')
    with Image.open(shot) as image:
        pixels = image.crop(pager[0]).convert('RGB').getcolors(1024)
    if sum(n for n, (r, g, b) in pixels if r > 155 and g > 105 and b < 95) < 12:
        raise AssertionError('The registered icon never appeared in the tray')
    if window(frames[3], 'XpSessionTray') or window(frames[4], 'XpSessionTray'):
        raise AssertionError('The failed tray client did not exit')
    foreground(frames[4], 'CabinetWClass', 'My Computer')
    print('PASS XP tray icon add, callback, Unicode update, deletion and recovery after client error', flush=True)


def veto(host, machine):
    document = machine / 'C/SessionProbe.txt'
    if document.exists() or document.is_symlink():
        raise ValueError('Unexpected existing session fixture')
    log = desktop(host, machine, [
        '2.6:keydown=5b', '2.7:key=52', '2.8:keyup=5b', '4:type=notepad', '4.5:key=0d',
        '6.3:type=GuestFixture', '7:close=Untitled - Notepad', '7.7:tops=2', '8:button=Cancel',
        '8.7:tops=2', '9:click=22,752', '10.3:click=185,714', '11.5:tops=2', '12:button=Log Off',
        # A pending save prompt must survive the ordinary five-second worker timeout.
        '13.2:tops=2', '18.4:tops=2', '19:button=Cancel', '20.4:tops=2', '20.7:menu=quit',
        '21.7:tops=2', '22:button=Cancel', '22.8:tops=2', '23:keydown=a2', '23.1:key=53',
        '23.2:keyup=a2', '24:wait=#32770|Save As', r'24.6:type=C:\SessionProbe.txt',
        '25.3:key=0d', '26.2:tops=2', '26.6:menu=quit'])
    frames = snapshots(log, 9)
    for i in (0, 3, 4, 6):
        foreground(frames[i], '#32770', 'Notepad')
    for i in (1, 5, 7):
        foreground(frames[i], 'Notepad', 'Untitled - Notepad')
    foreground(frames[2], '#32770', 'Log Off Windows')
    foreground(frames[8], 'Notepad', 'SessionProbe.txt - Notepad')
    if (log.count('Session end denied') != 2 or 'SOUND session name=SystemExit' in log
            or 'NEO98 HOST exitwindows' in log or log.count('menu-script quit ok') != 2
            or not document.is_file() or document.read_bytes() != b'GuestFixture'):
        raise AssertionError('A canceled close, Log Off or host Quit lost an open document')
    print('PASS cancel close, Log Off and host Quit, then save the intact document', flush=True)


def end_session(host, machine, steps, flags, *, silent=False):
    # Unlike run_desktop, guest shutdown ends without a host Quit. Restart
    # and Log Off re-exec the guest. Consume each scripted action only once.
    env = {k: v for k, v in os.environ.items() if not k.startswith(('NEO98_', 'NEOXP_'))}
    env.update(HOME=str(machine), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_HOST_PASTEBOARD='unique', NEO98_SETTINGS_DIR=str(machine / 'settings'),
               NEO98_LOG_DIR=str(machine / 'logs'), NEO98_HOST_INPUT_ONCE='1',
               NEO98_HOST_INPUT=';'.join(START + steps), NEO98_HOST_DEADLINE='35')
    result = subprocess.run([host, '--machine', machine, '--offline', '--no-microphone',
                             '--desktop', '1024x768', '--exe', EXPLORER], env=env, cwd=machine,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60)
    log = result.stdout.decode(errors='replace')
    relaunch = flags != 1
    if (result.returncode or f'drive C: {machine}/C' not in log or FAILURE.search(log)
            or re.findall(r'NEO98 HOST exitwindows flags=(\w+)', log) != [f'{flags:08x}']
            or log.count('NEO98 HOST restart reason=exitwindows') != int(relaunch)
            or log.count('menu-script quit ok') != int(relaunch)):
        raise AssertionError(f'Guest session transition failed for flags {flags:#x}')
    events = re.findall(r'SOUND session name=(\w+)', log)
    if events != ['SystemStart', 'SystemExit'] + (['SystemStart'] if relaunch else []):
        raise AssertionError('Expected a single XP shutdown sound event and clean next startup')
    if silent:
        expected = 'file=<none>'
    else:
        size = (machine / 'C/WINDOWS/Media/Windows XP Shutdown.wav').stat().st_size
        expected = rf'file=C:\WINDOWS\Media\Windows XP Shutdown.wav bytes={size} wait=1 result=0'
    if 'SOUND session name=SystemExit ' + expected not in log:
        raise AssertionError('Guest did not honor its XP shutdown sound setting')
    return log


def lifecycle(host, machine):
    # Start > Up > Enter uses the keyboard path through the installed shell.
    log = end_session(host, machine, [
        '2.7:click=22,752', '3.8:key=26', '4:key=0d', '5.4:tops=2', '5.8:button=Cancel',
        '6.8:tops=1', '7.2:click=22,752', '8.3:click=270,714', '9.6:tops=2', '10:button=OK'], 1)
    before, cancel, after = snapshots(log, 3)
    foreground(before, '#32770', 'Shut Down Windows')
    foreground(cancel, 'Progman')
    foreground(after, '#32770', 'Shut Down Windows')
    print('PASS guest Turn Off cancel, shutdown and synchronous installed XP shutdown sound', flush=True)

    # Only the private registry journal changes. Silence the exit event,
    # restart from the dialog, then exercise Log Off in a later process.
    journal = machine / 'C.registry'
    if journal.resolve() != journal or not journal.read_bytes().startswith(b'NEO98REG1'):
        raise AssertionError('Missing XP registry journal')
    event = rb'HKEY_USERS\.Default\AppEvents\Schemes\Apps\.Default\SystemExit\.Current'
    with journal.open('ab') as out:
        out.write(struct.pack('<BH', 3, len(event)) + event + b'\0\0' + struct.pack('<II', 1, 1) + b'\0')
    # After the re-exec timestamps start at zero again.
    ready = ['11.3:tops=1', *open_desktop_item(11.8, 'My Computer'), '14.6:tops=1', '15:menu=quit']
    log = end_session(host, machine, [
        '2.7:click=22,752', '3.8:key=26', '4:key=0d', '5.4:tops=2', '5.8:key=28',
        '6.3:tops=2', '6.7:button=OK'] + ready, 2, silent=True)
    frames = snapshots(log, 4)
    if re.findall(r'class=ComboBox title=(Shut down|Restart)', log) != ['Shut down', 'Restart']:
        raise AssertionError('Failed to switch from Shut down to Restart')
    foreground(frames[-2], 'Progman')
    foreground(frames[-1], 'CabinetWClass', 'My Computer')
    log = end_session(host, machine, [
        '2.5:click=22,752', '3.8:click=185,714', '5:tops=2', '5.7:button=Log Off'] + ready,
        0x80000000, silent=True)
    confirm, restored, folder = snapshots(log, 3)
    foreground(confirm, '#32770', 'Log Off Windows')
    foreground(restored, 'Progman')
    foreground(folder, 'CabinetWClass', 'My Computer')
    print('PASS guest Restart, Log Off, journal persistence, silent exit and responsive relaunch', flush=True)


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    with tempfile.TemporaryDirectory(prefix='xp-session-', dir=ROOT / 'build') as folder:
        machine = Path(folder).resolve()
        drive = clone_xp_desktop(root / 'C', machine)
        hives = hive_digests(drive)
        for check in (tasks, chooser, tray, clock, panel_clock, veto, lifecycle):
            check(host, machine)
        if hive_digests(drive) != hives or (machine / 'Runtime').exists():
            raise AssertionError('Expected unchanged XP hives and no legacy runtime')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
