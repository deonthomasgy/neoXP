#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Import a powered-off Windows XP disk into a new native compatibility profile."""
from __future__ import annotations

import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import plistlib
import shutil
import struct
import subprocess
import tempfile

from build_host_devices import shortcut
import import_registry
import setup_winme
import win98_folder


# The guest still uses START to open files. CONTROL and RUNDLL32 are
# resolved from XP's own system32, including in older profiles.
SHELL_HELPERS = ('COMMAND/START.EXE',)
STANDALONE = '.neoxp-standalone'
DOCUMENTS_ICON = r'HKEY_LOCAL_MACHINE\Software\Classes\CLSID\{450D8FBA-AD25-11D0-98A8-0800361B1103}\DefaultIcon'


def install_helpers(windows, support):
    """Stage all missing launchers, then publish each without replacing files."""
    missing = []
    for name in SHELL_HELPERS:
        dst = windows / name
        if dst.parent.is_symlink() or dst.is_symlink():
            raise RuntimeError(f'Refusing a symlink in the runtime: {dst}')
        if dst.is_file():
            continue
        if os.path.lexists(dst):
            raise FileExistsError(dst)
        src = support / 'WINDOWS' / name
        if src.is_symlink() or not src.is_file():
            raise FileNotFoundError(f'NeoMe compatibility component missing: {name}')
        missing.append((src, dst))
    if not missing:
        return []
    with tempfile.TemporaryDirectory(dir=windows.parent, prefix='.helpers-') as temp:
        for src, dst in missing:
            staged = Path(temp) / dst.name
            shutil.copyfile(src, staged)
            data = staged.read_bytes()
            if not data.startswith(b'MZ') or data != src.read_bytes():
                raise RuntimeError(f'Invalid NeoMe launcher: {src}')
        for _, dst in missing:
            dst.parent.mkdir(exist_ok=True)
            os.link(Path(temp) / dst.name, dst)
    return [dst.name for _, dst in missing]


def repair_profile(root, support):
    """Repair an idle compatibility profile without mounting XP or resetting settings."""
    import fcntl

    drive = root / 'C'
    windows = root / 'Runtime/WINDOWS'
    journal = root / 'C.registry'
    if (os.path.lexists(drive / STANDALONE) or not (drive / '.neo98-setup.json').is_file()
            or not journal.is_file() or journal.is_symlink()
            or not (windows / 'SYSTEM.DAT').is_file() or windows.is_symlink()
            or (root / 'Runtime').is_symlink() or drive.is_symlink()):
        raise RuntimeError(f'Expected an imported neoXP profile in {root}')
    # Use the same exclusive drive lock as tools/host_single.h. Do not
    # update the shell's shortcuts or append to a live registry journal.
    fd = os.open(root / 'C.host-lock', os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW, 0o600)
    with os.fdopen(fd, 'r+b') as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as exc:
            raise RuntimeError('Quit neoXP before repairing its profile.') from exc
        check_xp(drive)
        added = install_helpers(windows, support)
        added.extend(install_shortcuts(drive, upgrade=True))
        if install_documents_icon(drive):
            added.append('My Documents icon')
    if added:
        print('Updated ' + ', '.join(added) + '.')
    else:
        print('The neoXP launchers and program shortcuts are up to date.')


@contextmanager
def mount_xp(disk):
    """Use the Mac's NTFS reader. Never mount the source for writing."""
    if not disk.is_file():
        raise FileNotFoundError(disk)
    if subprocess.run(['lsof', '-nP', '-t', str(disk)], stdout=subprocess.DEVNULL).returncode != 1:
        raise RuntimeError('Shut down Windows and close the setup VM before importing.')
    result = subprocess.check_output(['hdiutil', 'attach', '-readonly', '-nobrowse', '-noautoopen',
                                      '-imagekey', 'diskimage-class=CRawDiskImage', '-plist', str(disk)])
    entries = plistlib.loads(result)['system-entities']
    try:
        volumes = [Path(e['mount-point']) for e in entries if 'mount-point' in e]
        matches = [v for v in volumes if (v / 'WINDOWS/system32/ntdll.dll').is_file()]
        if len(matches) != 1:
            raise RuntimeError('Expected one mounted Windows installation.')
        yield matches[0]
    finally:
        subprocess.run(['hdiutil', 'detach', entries[0]['dev-entry']], check=True)


def check_xp(folder, *, xp_only=False):
    windows = folder / 'WINDOWS'
    for name in ('explorer.exe', 'system32/ntdll.dll', 'system32/kernel32.dll'):
        with (windows / name).open('rb') as source:
            if source.read(2) != b'MZ':
                raise RuntimeError(f'Invalid program image in {name}')
    for hive in (('software', 'system') if xp_only else ('software',)):
        with (windows / 'system32/config' / hive).open('rb') as source:
            if source.read(4) != b'regf':
                raise RuntimeError(f'Expected an NT registry hive in {hive}.')


def compatibility_registry(support, drive):
    """The host understands CREG plus a journal. Keep XP's NT hives intact."""
    registry = drive.with_suffix('.registry')
    win98_folder.registry_overlay(drive, registry)
    classes = import_registry.parse(support / 'WINDOWS/CLASSES.DAT')['tree']
    with registry.open('ab') as journal:
        journal.write(setup_winme.class_records(classes))
        # The compatibility registry stores HKCU under the default user.
        desktop = r'HKEY_USERS\.Default\Control Panel\Desktop'
        journal.write(win98_folder.journal_record(1, desktop))
        for name, value in [('Wallpaper', r'C:\WINDOWS\Web\Wallpaper\Bliss.bmp'),
                            ('TileWallpaper', '0'), ('WallpaperStyle', '2')]:
            data = value.encode('ascii') + b'\0'
            journal.write(win98_folder.journal_record(3, desktop, name))
            journal.write(struct.pack('<II', 1, len(data)) + data)
    install_documents_icon(drive)


def install_documents_icon(drive):
    """Update only the original Me class default, leaving its COM server intact."""
    if not (drive / 'WINDOWS/system32/mydocs.dll').is_file():
        return False
    registry = drive.with_suffix('.registry')
    record = win98_folder.journal_record(3, DOCUMENTS_ICON, '')
    original = record + struct.pack('<II', 1, 11) + b'mydocs.dll\0'
    # This exact record is emitted by setup_winme.class_records. A later
    # write, deletion or customization (also through HKCR) wins over it.
    data = registry.read_bytes().lower()
    suffix = DOCUMENTS_ICON[DOCUMENTS_ICON.index('\\CLSID\\'):].lower().encode('ascii')
    if (not data.startswith(win98_folder.JOURNAL_SIGNATURE.lower()) or original.lower() not in data
            or data.count(suffix) != 1):
        return False
    value = br'C:\WINDOWS\system32\mydocs.dll,-100' + b'\0'
    with registry.open('ab') as journal:
        journal.write(record + struct.pack('<II', 1, len(value)) + value)
    return True


def desktop_files(drive):
    (drive / '.neo98-volume').write_text('00000000\tneoXP\n')
    install_shortcuts(drive)


def install_shortcuts(drive, upgrade=False):
    """Create absent links and optionally update unmodified older neoXP links."""
    added = []
    windows = drive / 'WINDOWS'
    programs = windows / 'Start Menu/Programs'
    for folder in (windows, drive / 'My Documents', drive / 'My Documents/My Music',
                   drive / 'My Documents/My Pictures', windows / 'Desktop', windows / 'Start Menu',
                   programs, programs / 'Accessories', programs / 'Startup', programs / 'Games'):
        if folder.is_symlink():
            raise RuntimeError(f'Refusing a symlink in the desktop folders: {folder}')
        folder.mkdir(exist_ok=True)
    for title, group, path in (
        ('Calculator', 'Accessories', 'WINDOWS/system32/calc.exe'),
        ('Notepad', 'Accessories', 'WINDOWS/system32/notepad.exe'),
        ('Minesweeper', 'Games', 'WINDOWS/system32/winmine.exe'),
        ('Pinball', 'Games', 'Program Files/Windows NT/Pinball/PINBALL.EXE'),
    ):
        if not (drive / path).is_file():
            continue
        target = 'C:\\' + path.replace('/', '\\')
        working = r'C:\My Documents' if title == 'Notepad' else target.rsplit('\\', 1)[0]
        for directory, depth in ((programs / group, 4), (windows / 'Desktop', 2)):
            link = directory / (title + '.lnk')
            # The Me shell sometimes leaves icons generic when it must
            # infer a link's icon. Point directly at the imported program.
            data = shortcut(target, working, title, depth, icon=target)
            if not os.path.lexists(link):
                with link.open('xb') as output:
                    output.write(data)
            elif upgrade and not link.is_symlink() and link.is_file():
                legacy = shortcut(target, working, title, depth)
                if link.stat().st_size != len(legacy) or link.read_bytes() != legacy:
                    continue
                with tempfile.TemporaryDirectory(dir=drive.parent, prefix='.shortcut-') as temp:
                    staged = Path(temp) / link.name
                    staged.write_bytes(data)
                    os.replace(staged, link)
            else:
                continue
            added.append(str(link.relative_to(drive)))
    return added


def extract_drive(disk, drive, xp_only):
    """Copy and check the installed OS before publishing either kind of profile."""
    drive.mkdir(mode=0o700)
    with mount_xp(disk) as volume:
        check_xp(volume, xp_only=xp_only)
        omit = ('pagefile.sys', 'hiberfil.sys', 'System Volume Information', 'IO.SYS', 'MSDOS.SYS',
                STANDALONE, '.neo98-index', '.neo98-volume', '.neo98-setup.json')
        subprocess.run(['rsync', '-rt', *['--exclude=/' + s for s in omit],
                        str(volume) + '/', str(drive) + '/'], check=True)
        check_xp(drive, xp_only=xp_only)
        for name in ('WINDOWS/explorer.exe', 'WINDOWS/system32/ntdll.dll', 'WINDOWS/system32/kernel32.dll'):
            if (volume / name).read_bytes() != (drive / name).read_bytes():
                raise RuntimeError(f'Copy failed verification for {name}')
    (drive / '.neo98-index').touch()


def import_xp(disk, root, support=None, *, xp_only=False):
    root.mkdir(mode=0o700, parents=True, exist_ok=True)
    targets = ('Runtime', 'C.registry', 'C')
    for name in targets:
        if os.path.lexists(root / name):
            raise FileExistsError(f'Refusing to replace {root / name}')
    if xp_only:
        # The host seeds the registry from XP's SYSTEM and SOFTWARE hives
        # and creates its own journal on first launch. Keep WINDOWS/system.
        with tempfile.TemporaryDirectory(dir=root, prefix='.xp-import-') as temp:
            drive = Path(temp) / 'C'
            extract_drive(disk, drive, True)
            (drive / 'My Documents').mkdir(exist_ok=True)
            (drive / '.neo98-volume').write_text('00000000\tneoXP\n')
            (drive / STANDALONE).write_text('1\n')
            metadata = {'name': 'Windows XP applications', 'os_version': '5.1', 'format': 1}
            (drive / '.neo98-setup.json').write_text(json.dumps(metadata, indent=2) + '\n')
            drive.rename(root / 'C')
        print(f'Imported the standalone Windows XP applications profile into {root / "C"}')
        return
    if support is None:
        raise RuntimeError('The compatibility desktop requires a NeoMe support folder.')
    components = ('SYSTEM', 'FONTS', 'SYSTEM.DAT', 'USER.DAT')
    for name in (*components, 'CLASSES.DAT', *SHELL_HELPERS):
        if not (support / 'WINDOWS' / name).exists():
            raise FileNotFoundError(f'NeoMe compatibility component missing: {name}')
    with tempfile.TemporaryDirectory(dir=root, prefix='.xp-import-') as temp:
        stage = Path(temp)
        drive = stage / 'C'
        extract_drive(disk, drive, False)
        runtime = stage / 'Runtime'
        windows = runtime / 'WINDOWS'
        windows.mkdir(parents=True)
        for name in components:
            src = support / 'WINDOWS' / name
            dst = windows / name
            if src.is_dir():
                shutil.copytree(src, dst, symlinks=True)
            else:
                shutil.copy2(src, dst)
        install_helpers(windows, support)
        # Runtime is the host's read-only system tree. All new writes go to C.
        (runtime / '.neo98-index').touch()
        # Win16 SYSTEM files would shadow the runtime's print and graphics
        # drivers. Preserve the whole directory next to the unmodified SYSTEM32.
        system = drive / 'WINDOWS/system'
        if system.is_dir():
            backup = system.with_name('system.xp')
            if os.path.lexists(backup):
                raise FileExistsError(backup)
            system.rename(backup)
        desktop_files(drive)
        compatibility_registry(support, drive)
        metadata = {'name': 'Windows XP compatibility desktop', 'os_version': '5.1',
                    'shell': 'Windows XP Explorer', 'format': 1}
        (drive / '.neo98-setup.json').write_text(json.dumps(metadata, indent=2) + '\n')
        # Publish the drive last so the app never starts against a partial tree.
        journal = root / 'C.registry'
        os.link(stage / 'C.registry', journal)
        try:
            runtime.rename(root / 'Runtime')
            try:
                drive.rename(root / 'C')
            except OSError:
                (root / 'Runtime').rename(runtime)
                raise
        except OSError:
            journal.unlink()
            raise
    print(f'Imported {sum(1 for f in (root / "C").rglob("*") if f.is_file())} files into {root / "C"}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, help='new profile directory (default ~/neoXP or ~/neoXP-standalone)')
    parser.add_argument('--xp-only', action='store_true',
                        help='import just XP for standalone programs, without desktop compatibility files')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--disk', type=Path)
    mode.add_argument('--repair', action='store_true',
                      help='repair launchers and original shortcuts in a closed native profile')
    parser.add_argument('--support', type=Path, default=Path.home() / 'NeoMe/C')
    args = parser.parse_args()
    if args.xp_only and args.repair:
        parser.error('--repair only applies to a compatibility desktop')
    root = args.root or Path.home() / ('neoXP-standalone' if args.xp_only else 'neoXP')
    disk_root = Path.home() / 'neoXP' if args.xp_only else root
    os.umask(0o077)
    try:
        if args.repair:
            repair_profile(root, args.support)
        else:
            import_xp(args.disk or disk_root / 'WindowsXP.raw', root, args.support, xp_only=args.xp_only)
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f'neoXP profile setup failed: {exc}\n')
