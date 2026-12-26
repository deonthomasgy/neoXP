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


def check_xp(folder):
    windows = folder / 'WINDOWS'
    for name in ('explorer.exe', 'system32/ntdll.dll', 'system32/kernel32.dll'):
        with (windows / name).open('rb') as source:
            if source.read(2) != b'MZ':
                raise RuntimeError(f'Invalid program image in {name}')
    with (windows / 'system32/config/software').open('rb') as source:
        if source.read(4) != b'regf':
            raise RuntimeError('Expected an NT registry hive.')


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


def desktop_files(drive):
    (drive / '.neo98-volume').write_text('00000000\tneoXP\n')
    windows = drive / 'WINDOWS'
    programs = windows / 'Start Menu/Programs'
    for folder in (drive / 'My Documents', windows / 'Desktop', programs / 'Accessories', programs / 'Startup'):
        folder.mkdir(exist_ok=True, parents=True)
    for title, group, path in (
        ('Calculator', 'Accessories', 'WINDOWS/system32/calc.exe'),
        ('Minesweeper', 'Games', 'WINDOWS/system32/winmine.exe'),
        ('Pinball', 'Games', 'Program Files/Windows NT/Pinball/PINBALL.EXE'),
    ):
        if not (drive / path).is_file():
            continue
        target = 'C:\\' + path.replace('/', '\\')
        for directory, depth in ((programs / group, 4), (windows / 'Desktop', 2)):
            directory.mkdir(exist_ok=True)
            link = directory / (title + '.lnk')
            if not link.exists():
                link.write_bytes(shortcut(target, target.rsplit('\\', 1)[0], title, depth))


def import_xp(disk, root, support):
    root.mkdir(mode=0o700, parents=True, exist_ok=True)
    targets = ('Runtime', 'C.registry', 'C')
    for name in targets:
        if os.path.lexists(root / name):
            raise FileExistsError(f'Refusing to replace {root / name}')
    components = ('SYSTEM', 'FONTS', 'SYSTEM.DAT', 'USER.DAT', 'EXPLORER.EXE', 'COMMAND/START.EXE')
    for name in (*components, 'CLASSES.DAT'):
        if not (support / 'WINDOWS' / name).exists():
            raise FileNotFoundError(f'NeoMe compatibility component missing: {name}')
    with tempfile.TemporaryDirectory(dir=root, prefix='.xp-import-') as temp:
        stage = Path(temp)
        drive = stage / 'C'
        drive.mkdir(mode=0o700)
        with mount_xp(disk) as volume:
            check_xp(volume)
            omit = ('pagefile.sys', 'hiberfil.sys', 'System Volume Information', 'IO.SYS', 'MSDOS.SYS')
            subprocess.run(['rsync', '-rt', *['--exclude=/' + s for s in omit],
                            str(volume) + '/', str(drive) + '/'], check=True)
            check_xp(drive)
            for name in ('WINDOWS/explorer.exe', 'WINDOWS/system32/ntdll.dll', 'WINDOWS/system32/kernel32.dll'):
                if (volume / name).read_bytes() != (drive / name).read_bytes():
                    raise RuntimeError(f'Copy failed verification for {name}')
        runtime = stage / 'Runtime'
        windows = runtime / 'WINDOWS'
        windows.mkdir(parents=True)
        for name in components:
            src = support / 'WINDOWS' / name
            dst = windows / ('neoXPShell.exe' if name == 'EXPLORER.EXE' else name)
            dst.parent.mkdir(exist_ok=True)
            if src.is_dir():
                shutil.copytree(src, dst, symlinks=True)
            else:
                shutil.copy2(src, dst)
        # Runtime is the host's read-only system tree. All new writes go to C.
        (runtime / '.neo98-index').touch()
        (drive / '.neo98-index').touch()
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
                    'shell': 'NeoMe Explorer', 'format': 1}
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
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP')
    parser.add_argument('--disk', type=Path)
    parser.add_argument('--support', type=Path, default=Path.home() / 'NeoMe/C')
    args = parser.parse_args()
    os.umask(0o077)
    try:
        import_xp(args.disk or args.root / 'WindowsXP.raw', args.root, args.support)
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f'XP import failed: {exc}\n')
