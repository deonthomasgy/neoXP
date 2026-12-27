#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Drive XP Explorer, Control Panel and Display Properties on a private APFS clone."""
import argparse
import os
from pathlib import Path
import re
import tempfile

from PIL import Image, ImageChops, ImageStat

from host_window_lists import tops
from test_neoxp_apps import ROOT, hive_digests
from test_neoxp_desktop import clone_xp_desktop, run_desktop
from test_neoxp_desktop_commands import visible
from test_neoxp_explorer import start_item
from test_neoxp_launch import EXPLORER

DISPLAY = '@#32770|Display Properties'
OPEN = ('2.5:rclick=420,200', '3.2:key=26', '3.5:key=0d', '4.5:wait=#32770|Display Properties')


def session(host, machine, *steps, classic=False):
    # Do not pass --desktop. It would conceal a broken resolution journal.
    log = run_desktop(host, machine, ('0:wait=Shell_TrayWnd', *steps), ('--exe', EXPLORER))
    expected = 'Classic' if classic else 'Windows XP (Luna Blue)'
    if ('neoXP visual style: ' + expected not in log or
            'registry starts from XP SYSTEM and SOFTWARE' not in log or
            r'dll mapped c:\windows\system32\shell32.dll ' not in log.lower() or
            re.search(r'EXCEPTION [0-9a-f]{8}|DLL dependency load failed|DLL mapped C:\\WINDOWS\\SYSTEM\\|'
                      r'Windows (?:98|Me|Millennium)\b|unhandled guest exception', log, re.I)):
        raise AssertionError('Expected an XP-only session with ' + expected)
    frames = tops(log)
    if len(frames) != sum(':tops=' in step for step in steps):
        raise AssertionError('Missing a shell checkpoint')
    for frame in frames:
        for klass in ('Progman', 'Shell_TrayWnd'):
            if len(visible(frame, klass)) != 1:
                raise AssertionError('Missing or duplicate ' + klass)
    return log, frames


def active(frame, title, *, dialogs=1, folders=0):
    target = [w for w in frame['windows'] if w['visible'] and w['title'] == title]
    if (len(target) != 1 or target[0]['id'] != frame['foreground'] or
            len(visible(frame, '#32770')) != dialogs or len(visible(frame, 'CabinetWClass')) != folders or
            visible(frame, 'DV2ControlHost') or visible(frame, '#32768')):
        raise AssertionError('Unexpected window count or focus for ' + title)
    return target[0]


def desktop(frame, size=(1024, 768)):
    width, height = size
    bar = visible(frame, 'Shell_TrayWnd')[0]['frame']
    if (visible(frame, 'Progman')[0]['frame'] != [0, 0, width, height] or
            not (bar[0] <= 0 and bar[2] >= width and height-60 <= bar[1] <= height-16 and bar[3] >= height)):
        raise AssertionError('Taskbar or desktop did not follow the display size')


def applets(host, machine):
    # Select by installed name because Date and Time and other supported
    # applets change the icon order in this folder.
    log, frames = session(host, machine,
        '2.5:click=22,752', f'3.5:click={start_item("Control Panel")}', '4.5:wait=CabinetWClass|Control Panel',
        '5.5:tops=1', '6:key=24', '6.3:type=System', '7.2:key=0d',
        '8.8:tops=2', '9.4:key=1b', '10.5:key=24', '10.8:type=Display', '11.7:key=0d',
        '13.5:tops=2', '14.2:key=1b', '15.3:key=24', '15.6:type=Printers and Faxes',
        '16.5:key=0d', '18.8:tops=1', '19.7:close=Printers and Faxes',
        '21:tops=1', '21.3:menu=quit')
    panel, system, display, printers, done = frames
    start = active(panel, 'Control Panel', dialogs=0, folders=1)
    active(system, 'System Properties', folders=1)
    active(display, 'Display Properties', folders=1)
    end = active(printers, 'Printers and Faxes', dialogs=0, folders=1)
    if start['id'] != end['id']:
        raise AssertionError('The Printers folder did not reuse the Control Panel cabinet')
    active(done, 'Program Manager', dialogs=0)
    for name in ('sysdm.cpl', 'desk.cpl', 'themeui.dll', 'netid.dll'):
        if 'dll mapped c:\\windows\\system32\\' + name + ' ' not in log.lower():
            raise AssertionError('Missing installed XP applet module ' + name)
    print('PASS Control Panel > System, Display, Printers and Faxes and close', flush=True)

    _, (display, system, done) = session(host, machine,
        '2.5:click=22,752', '3.5:key=52', '4.5:wait=#32770|Run',
        '5.2:type=desk.cpl', '5.8:key=0d', '7.5:tops=1', '8:key=1b',
        '9.4:click=22,752', '10.3:key=52', '11:wait=#32770|Run',
        '11.5:type=control sysdm.cpl', '12:key=0d', '14.1:tops=1', '14.5:key=1b',
        '15.3:tops=1', '16:menu=quit')
    active(display, 'Display Properties')
    active(system, 'System Properties')
    active(done, 'Program Manager', dialogs=0)
    print('PASS Run > desk.cpl and control sysdm.cpl', flush=True)


def category_pages(host, machine):
    # The XP category links send names such as @Desktop to desk.cpl.
    # Opening the right applet on the default Themes tab is insufficient.
    steps = ['2.5:dblclick=34,15', '3.1:wait=CabinetWClass|My Computer', '4.1:click=110,236',
             '5.1:wait=CabinetWClass|Control Panel', '5.9:tops=3', '6.5:click=395,223', '8:tops=3']
    pages = ('Themes', 'Desktop', 'Screen Saver', 'Settings')
    for i in range(len(pages)):
        start, y = 8.2 + 5.6*i, 244 + 30*i
        steps.extend((f'{start:.1f}:move=337,{y}', f'{start+.6:.1f}:click=337,{y}',
                      f'{start+1.1:.1f}:wait=#32770|Display Properties', f'{start+3.3:.1f}:tops=2',
                      f'{start+3.8:.1f}:key=1b', f'{start+5.1:.1f}:tops=2'))
    # Closing the last cabinet must leave the desktop list ready for
    # keyboard navigation without clicking it to restore focus.
    log, frames = session(host, machine, *steps, '30.7:close=Control Panel', '32:tops=2',
        '32.5:key=24', '32.9:type=My Computer', '33.8:key=0d', '35.8:tops=2',
        '36.1:close=My Computer', '37.4:tops=2', '37.8:menu=quit')
    first = active(frames[0], 'Control Panel', dialogs=0, folders=1)
    for frame in frames[1:-3:2]:
        panel = active(frame, 'Control Panel', dialogs=0, folders=1)
        if panel['id'] != first['id']:
            raise AssertionError('The display task replaced the Control Panel window')
    pieces = log.split('NEO98 HOST tops ')[1:]
    for i, page in enumerate(pages):
        active(frames[2+2*i], 'Display Properties', folders=1)
        selected = re.findall(r'^NEO98 HOST child .*?visible=1 .*?class=#32770 title=(.*)$',
                              pieces[2+2*i], re.M)
        if [name.strip() for name in selected] != [page]:
            raise AssertionError('Control Panel did not open the requested display page ' + page)
    active(frames[-3], 'Program Manager', dialogs=0)
    active(frames[-2], 'My Computer', dialogs=0, folders=1)
    active(frames[-1], 'Program Manager', dialogs=0)
    print('PASS Appearance and Themes links to four display pages and return to desktop keyboard', flush=True)


def picture(machine, name, source='Autumn.jpg', placement='Stretch', *, outside=False, size=(1024, 768)):
    with Image.open(machine / (name + '.bmp')) as screen:
        if screen.size != size:
            raise AssertionError('Unexpected display dimensions for ' + name)
        actual = screen.convert('RGB')
    area = (475 if outside else 135, 30, size[0]-25, size[1]-50)
    if source is None:
        # The SP3 desktop places its Recycle Bin at bottom right. Only
        # sample the solid desktop area, leaving that icon and label out.
        area = (area[0], area[1], size[0]-110, area[3])
        if max(ImageStat.Stat(actual.crop(area)).stddev) > 1:
            raise AssertionError('Classic did not clear the wallpaper')
        return
    with Image.open(machine / 'C/WINDOWS/Web/Wallpaper' / source) as bitmap:
        image = bitmap.convert('RGB')
    if placement == 'Stretch':
        expected = image.resize(size)
    else:
        expected = Image.new('RGB', size, actual.getpixel((700, 55)))
        if placement == 'Center':
            expected.paste(image, ((size[0]-image.width)//2, (size[1]-image.height)//2))
        elif placement == 'Tile':
            for y in range(0, size[1], image.height):
                for x in range(0, size[0], image.width):
                    expected.paste(image, (x, y))
        else:
            raise ValueError('Unknown wallpaper placement')
    diff = ImageChops.difference(actual, expected).crop(area)
    if max(ImageStat.Stat(diff).mean) > 10:
        raise AssertionError(f'{name} did not show {source} with {placement} placement')


def wallpaper(host, machine):
    _, (done,) = session(host, machine, *OPEN, f'5.5:click=86,45{DISPLAY}',
        f'6.7:click=72,310{DISPLAY}', f'8:click=370,325{DISPLAY}', '8.5:key=24', '9:key=0d',
        f'9.7:shot={machine}/pending.bmp', '10.2:button=Apply', f'11.8:shot={machine}/center.bmp',
        f'12.3:click=370,325{DISPLAY}', '12.9:key=23', '13.2:key=0d', '14:button=Cancel',
        '15:move=110,20', f'16:shot={machine}/cancel.bmp', '16.6:tops=1', '17:menu=quit')
    active(done, 'Program Manager', dialogs=0)
    picture(machine, 'pending', 'Bliss.bmp', outside=True)
    picture(machine, 'center', placement='Center', outside=True)
    picture(machine, 'cancel', placement='Center')
    session(host, machine, f'2.1:shot={machine}/recenter.bmp', *OPEN,
        f'5.5:click=86,45{DISPLAY}', f'6.8:click=370,325{DISPLAY}', '7.3:key=24', '7.8:key=28',
        '8:key=0d', '8.9:button=OK', f'10.6:shot={machine}/tiled.bmp', '11.1:menu=quit')
    picture(machine, 'recenter', placement='Center')
    picture(machine, 'tiled', placement='Tile')
    session(host, machine, f'2.1:shot={machine}/retile.bmp', *OPEN, f'5.5:click=86,45{DISPLAY}',
        f'6.8:click=370,325{DISPLAY}', '7.3:key=23', '8:key=0d', '8.9:button=OK',
        f'10.6:shot={machine}/stretch.bmp', '11.1:menu=quit')
    picture(machine, 'retile', placement='Tile')
    picture(machine, 'stretch')
    print('PASS Center, Tile, Stretch, Apply, Cancel, OK and cold wallpaper restart', flush=True)


def resolution(host, machine):
    change = (*OPEN, f'5.5:click=281,45{DISPLAY}', f'6.5:click=133,329{DISPLAY}',
              '8:button=Apply', '9:wait=#32770|Monitor Settings', '10:tops=2')
    before, after = (1024, 768), (1152, 864)
    log, (prompt, reverted, done) = session(host, machine, *change, '26.5:tops=2',
        '27:key=1b', '28:tops=1', f'28.5:shot={machine}/rollback.bmp', '29:menu=quit')
    active(prompt, 'Monitor Settings', dialogs=2)
    desktop(prompt, after)
    if (not re.search(r'title=Reverting in 1[0-5] seconds', log) or
            'title=neoXP Monitor on neoXP Display Adapter' not in log or
            'title=1024 by 768 pixels' not in log or 'title=1152 by 864 pixels' not in log):
        raise AssertionError('Missing XP monitor information or countdown')
    active(reverted, 'Display Properties')
    desktop(reverted, before)
    active(done, 'Program Manager', dialogs=0)
    desktop(done, before)
    picture(machine, 'rollback')
    # The right-click lies beyond both original desktop boundaries. The
    # visible menu must touch the guest click and dismiss cleanly.
    _, (prompt, changed, menu, done) = session(host, machine, *change, '11:button=Yes',
        '13:button=OK', '14.2:tops=1', '15:rclick=1103,796', '16:tops=1',
        '16.6:key=1b', '17.5:tops=1', f'18:shot={machine}/changed.bmp', '18.4:menu=quit')
    active(prompt, 'Monitor Settings', dialogs=2)
    for frame in (prompt, changed, menu, done):
        desktop(frame, after)
    for frame in (changed, done):
        active(frame, 'Program Manager', dialogs=0)
    menus = visible(menu, '#32768')
    if len(menus) != 1:
        raise AssertionError('Missing desktop menu in the new display area')
    left, top, right, bottom = menus[0]['frame']
    if not left <= 1103 <= right or not top <= 796 <= bottom:
        raise AssertionError('Desktop coordinates did not follow the new display size')
    picture(machine, 'changed', size=after)
    _, (restarted, menu, done) = session(host, machine, '2.5:tops=1',
        f'3:shot={machine}/resized.bmp', '3.5:click=22,848', '4.3:tops=1',
        '5:key=1b', '5.5:click=1103,796', '6.3:tops=1', '6.7:menu=quit')
    desktop(restarted, after)
    if len(visible(menu, 'DV2ControlHost')) != 1:
        raise AssertionError('Start did not open on the resized desktop')
    active(done, 'Program Manager', dialogs=0)
    picture(machine, 'resized', size=after)
    print('PASS resolution countdown, timed rollback, Yes, resized input and cold restart', flush=True)


def identity(host, machine):
    log, (general, hardware, done) = session(host, machine, '2.7:rclick=34,15',
        '3.3:key=26', '3.7:key=0d', '4.4:wait=#32770|System Properties', '5.6:tops=2',
        '6.2:click=174,45@#32770|System Properties', '7.4:tops=2', '7.8:key=1b',
        '9:tops=1', '9.4:menu=quit')
    if active(general, 'System Properties')['id'] != active(hardware, 'System Properties')['id']:
        raise AssertionError('Hardware tab did not use the original applet')
    active(done, 'Program Manager', dialogs=0)
    for label in ('Microsoft Windows XP', 'Professional', 'Version 2002', 'Service Pack 3',
                  '&Device Manager', 'Hardware &Profiles'):
        if 'title=' + label not in log:
            raise AssertionError('Missing XP System Properties field ' + label)
    if (not re.search(r'title=x86 Family \d+ Model \d+', log) or
            not re.search(r'title=(?:x86 Family .* )?Stepping \d+', log) or
            not re.search(r'title=[1-9][\d.]* [GM]B of RAM', log)):
        raise AssertionError('Missing virtual x86 processor identification or memory capacity')
    print('PASS My Computer Properties shows XP SP3, virtual CPU, memory and Hardware', flush=True)

    # The shell stub depends on the NT Network Connections service. This
    # checks that the guest explains its absence and can dismiss the notice.
    log, (notice, done) = session(host, machine, '2.4:rclick=34,94', '3.5:key=26',
        '3.9:key=0d', '5.5:tops=2', '5.9:key=1b', '6.7:tops=1', '7:menu=quit')
    active(notice, 'Network Connections')
    active(done, 'Program Manager', dialogs=0)
    if (r'dll mapped c:\windows\system32\ncpa.cpl ' not in log.lower() or
            'Network Connections service is unavailable' not in log):
        raise AssertionError('Expected a recoverable Network Connections service notice')
    print('PASS missing Network Connections service is reported and dismissed', flush=True)


def themes(host, machine):
    # The installed XP-only profile sorts Windows Classic before Windows XP.
    # Pick relative to Browse so that a Modified Theme entry is harmless.
    for classic, action in ((False, 'Cancel'), (False, 'Apply'), (True, 'OK')):
        shot = machine / ('classic.bmp' if classic else 'luna.bmp')
        steps = [f'2.1:shot={shot}', *OPEN, f'5:click=38,41{DISPLAY}',
                 f'6:click=204,{129 if classic else 136}{DISPLAY}', '6.5:key=23', '6.8:key=26']
        if not classic:
            steps.append('7.1:key=26')
        steps.extend(['7.4:key=0d', f'8.3:button={action}'])
        if action != 'Cancel':
            steps.extend(['10:tops=2', '10.8:key=0d'])
        if action == 'Apply':
            steps.append('12.4:button=OK')
        steps.extend(['13:move=110,20', '14:tops=1', f'14.4:shot={machine}/themed.bmp', '15:menu=quit'])
        _, frames = session(host, machine, *steps, classic=classic)
        if action != 'Cancel':
            active(frames[0], 'Visual Style', dialogs=2)
        active(frames[-1], 'Program Manager', dialogs=0)
        with Image.open(shot) as screen:
            r, g, b = ImageStat.Stat(screen.crop((360, 749, 640, 763))).mean[:3]
            if not (min(r, g, b) > 120 and max(r, g, b)-min(r, g, b) < 28 if classic else b > r+90):
                raise AssertionError('Unexpected theme on the XP taskbar')
        if classic:
            picture(machine, 'classic', None)
        picture(machine, 'themed', 'Bliss.bmp' if classic or action == 'Cancel' else None)
    session(host, machine, f'2.5:shot={machine}/restored.bmp', '3.5:menu=quit')
    picture(machine, 'restored', 'Bliss.bmp')
    print('PASS Themes Cancel, Classic Apply, Luna OK, taskbar and wallpaper restart', flush=True)


def appearance(host, machine):
    # Changing Luna's font size changes the non-client caption height on
    # restart. Keep the DPI and dialog font fixed for this test.
    heights = []
    for offset, action, selection in ((0, 'Apply', ('8:key=24', '8.3:key=28')),
                                      (4, 'OK', ('8:key=23',)), (10, 'OK', ('8:key=24',))):
        before, after = machine / 'current.bmp', machine / 'preview.bmp'
        close = ('13.5:button=OK',) if action == 'Apply' else ()
        _, (sheet, notice, done) = session(host, machine, *OPEN,
            f'5.6:click=239,{44+offset}{DISPLAY}', '6.4:tops=2', f'6.8:shot={before}',
            f'7:click=210,{390+offset}{DISPLAY}', *selection, '8.8:key=0d', f'9.6:shot={after}',
            f'10.2:button={action}', '11.5:tops=2', '12.4:key=0d', *close,
            '15:tops=1', '15.5:menu=quit')
        left, top, _, bottom = active(sheet, 'Display Properties')['frame']
        heights.append(bottom-top)
        active(notice, 'Visual Style', dialogs=2)
        active(done, 'Program Manager', dialogs=0)
        rect = (left+32, top+70+offset, left+368, top+240+offset)
        with Image.open(before) as current, Image.open(after) as preview:
            diff = ImageChops.difference(current.crop(rect), preview.crop(rect))
            if max(ImageStat.Stat(diff).mean) < 5:
                raise AssertionError('Font size did not change the Appearance preview')
    _, (sheet,) = session(host, machine, *OPEN, '5.5:tops=2', '6:key=1b', '7:menu=quit')
    _, top, _, bottom = active(sheet, 'Display Properties')['frame']
    if heights != [bottom-top+extra for extra in (0, 4, 10)]:
        raise AssertionError('Luna font size did not restore the installed caption metrics')
    print('PASS Luna preview and persistence for Normal, Large Fonts and Extra Large Fonts', flush=True)


def dpi(host, machine):
    advanced = 'neoXP Monitor and neoXP Display Adapter Properties'
    width = []
    for large, action in ((False, 'Cancel'), (False, 'OK'), (True, 'OK')):
        dropdown, choice = ((379, 247), (184, 268)) if large else ((296, 220), (178, 250))
        log, (current, change, selected, outer, done) = session(host, machine, *OPEN,
            f'5.5:click={351 if large else 281},46{DISPLAY}', '6.7:button=Advanced', '7.8:tops=2',
            f'8.3:click={dropdown[0]},{dropdown[1]}', f'9:click={choice[0]},{choice[1]}',
            '9.7:tops=1', '10.4:button=OK', '11.6:tops=2', f'12.2:button={action}',
            '13.8:tops=2', '14.6:button=Cancel' if action == 'Cancel' else '14.6:button=Close',
            '16:tops=1', '16.5:menu=quit')
        left, _, right, _ = active(current, advanced, dialogs=2)['frame']
        width.append(right-left)
        active(change, 'Change DPI Setting', dialogs=3)
        active(selected, advanced, dialogs=2)
        active(outer, 'Display Properties')
        active(done, 'Program Manager', dialogs=0)
        if ('SetupGetIntField' not in log or 'SetupGetStringFieldW' not in log or
                ('SetupChangeFontSize' in log) != (action == 'OK') or
                'title=Normal size (96 dpi)' not in log or 'title=125% normal size (120 dpi)' not in log):
            raise AssertionError('XP could not enumerate or apply the installed font sizes')
    if width[0] != width[1] or width[2] < width[1] * 1.15:
        raise AssertionError('Cancel changed DPI or 120 DPI did not scale XP dialogs')
    log, (restored,) = session(host, machine, *OPEN, f'5.5:click=281,46{DISPLAY}',
        '6.7:button=Advanced', '8:tops=2', '8.5:button=Cancel', '9.5:button=Cancel', '10.5:menu=quit')
    left, _, right, _ = active(restored, advanced, dialogs=2)['frame']
    if right-left != width[0] or 'title=Normal size (96 dpi)' not in log:
        raise AssertionError('Normal DPI did not return after restart')
    print('PASS installed font.inf, DPI Cancel, 96 to 120 and back, dialog scaling after reboot', flush=True)


def exercise(root, host):
    source = root / 'C'
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Expected a native neoXP executable')
    if source.is_symlink() or not (source / '.neoxp-standalone').is_file():
        raise ValueError('Expected an XP-only drive')
    with tempfile.TemporaryDirectory(dir=ROOT / 'build', prefix='xp-settings-') as folder:
        machine = Path(folder).resolve()
        clone_xp_desktop(source, machine)
        before = hive_digests(machine / 'C')
        identity(host, machine)
        category_pages(host, machine)
        applets(host, machine)
        themes(host, machine)
        appearance(host, machine)
        dpi(host, machine)
        wallpaper(host, machine)
        resolution(host, machine)
        if before != hive_digests(machine / 'C') or (machine / 'Runtime').exists():
            raise AssertionError('Settings changed an XP hive or created a legacy runtime')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
