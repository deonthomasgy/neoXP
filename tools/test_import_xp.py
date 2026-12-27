# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the folder importer with disposable data and no installation media."""
from contextlib import nullcontext
import json
from pathlib import Path
import plistlib
import shutil
import struct
import tempfile
import unittest
from unittest.mock import patch

import import_xp as xp


class ImportTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        base = Path(temp.name)
        self.root = base / 'neoXP'
        self.source = base / 'NT volume'
        self.me = base / 'NeoMe/C'
        self.disk = base / 'WindowsXP.raw'
        self.disk.write_bytes(b'original disk')
        for name in ('explorer.exe', 'system32/ntdll.dll', 'system32/kernel32.dll', 'system32/notepad.exe',
                     'system32/config/software', 'system32/config/system', 'system/winspool.drv',
                     'system32/control.exe', 'system32/rundll32.exe'):
            p = self.source / 'WINDOWS' / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(b'regf' if '/config/' in name else b'MZ XP')
        for name in ('SYSTEM/WINSPOOL.DRV', 'FONTS/VGAFIX.FON', 'SYSTEM.DAT',
                     'USER.DAT', 'CLASSES.DAT', 'COMMAND/START.EXE'):
            p = self.me / 'WINDOWS' / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(b'MZ Me')
        self.pinball = Path('Program Files/Windows NT/Pinball/PINBALL.EXE')
        (self.source / self.pinball).parent.mkdir(parents=True)
        (self.source / self.pinball).write_bytes(b'MZ game')

    def run_import(self, classes=None, *, xp_only=False):
        def copy(args, check):
            self.assertEqual(args[:2], ['rsync', '-rt'])
            self.assertIn('--exclude=/pagefile.sys', args)
            shutil.copytree(args[-2], args[-1], dirs_exist_ok=True)

        with patch.object(xp, 'mount_xp', return_value=nullcontext(self.source)), \
                patch.object(xp.subprocess, 'run', side_effect=copy), \
                patch.object(xp.import_registry, 'parse', return_value={'tree': classes or {}}) as parse:
            xp.import_xp(self.disk, self.root, None if xp_only else self.me, xp_only=xp_only)
            if xp_only:
                parse.assert_not_called()

    def test_standalone_xp_requires_no_me_data(self):
        shutil.rmtree(self.me)
        self.run_import(xp_only=True)
        drive = self.root / 'C'
        self.assertEqual(list(self.root.iterdir()), [drive])
        self.assertEqual((drive / xp.STANDALONE).read_text(), '1\n')
        self.assertEqual(json.loads((drive / '.neo98-setup.json').read_text())['os_version'], '5.1')
        self.assertTrue((drive / 'My Documents').is_dir())
        self.assertTrue((drive / '.neo98-index').is_file())
        self.assertFalse((drive / 'WINDOWS/system.xp').exists())
        self.assertFalse((drive / 'WINDOWS/Desktop').exists())
        for source in self.source.rglob('*'):
            if source.is_file():
                self.assertEqual((drive / source.relative_to(self.source)).read_bytes(), source.read_bytes())
        with self.assertRaisesRegex(RuntimeError, 'neoXP profile'):
            xp.repair_profile(self.root, self.me)
        with self.assertRaises(FileExistsError):
            self.run_import(xp_only=True)
        self.assertEqual(self.disk.read_bytes(), b'original disk')

    def test_standalone_checks_the_system_hive(self):
        (self.source / 'WINDOWS/system32/config/system').write_bytes(b'not NT')
        with self.assertRaisesRegex(RuntimeError, 'hive in system'):
            self.run_import(xp_only=True)
        self.assertEqual(list(self.root.iterdir()), [])

    def test_standalone_cannot_mix_with_an_existing_profile(self):
        self.root.mkdir()
        for name in ('C', 'C.registry', 'Runtime'):
            path = self.root / name
            path.write_bytes(b'keep')
            with self.assertRaises(FileExistsError):
                self.run_import(xp_only=True)
            self.assertEqual(path.read_bytes(), b'keep')
            path.unlink()

    def test_separate_shell_and_preserved_files(self):
        self.run_import()
        drive = self.root / 'C'
        runtime = self.root / 'Runtime/WINDOWS'
        self.assertEqual((drive / 'WINDOWS/explorer.exe').read_bytes(), b'MZ XP')
        self.assertEqual((drive / 'WINDOWS/system32/config/software').read_bytes(), b'regf')
        self.assertEqual((drive / 'WINDOWS/system.xp/winspool.drv').read_bytes(), b'MZ XP')
        self.assertEqual((runtime / 'SYSTEM/WINSPOOL.DRV').read_bytes(), b'MZ Me')
        self.assertFalse((runtime / 'neoXPShell.exe').exists())
        self.assertFalse((runtime / 'EXPLORER.EXE').exists())
        self.assertEqual((runtime / 'COMMAND/START.EXE').read_bytes(), b'MZ Me')
        for name in ('control.exe', 'rundll32.exe'):
            self.assertFalse((runtime / name.upper()).exists())
            self.assertEqual((drive / 'WINDOWS/system32' / name).read_bytes(), b'MZ XP')
        self.assertFalse((drive / 'WINDOWS/system').exists())
        self.assertIn(b'PINBALL.EXE', (drive / 'WINDOWS/Desktop/Pinball.lnk').read_bytes())
        self.assertEqual(json.loads((drive / '.neo98-setup.json').read_text())['shell'], 'Windows XP Explorer')
        journal = (self.root / 'C.registry').read_bytes()
        self.assertTrue(journal.startswith(xp.win98_folder.JOURNAL_SIGNATURE))
        self.assertIn(b'Bliss.bmp', journal)
        self.assertTrue((self.source / 'WINDOWS/system/winspool.drv').is_file())
        self.assertEqual(self.disk.read_bytes(), b'original disk')

    def test_missing_game_adds_no_dead_shortcut(self):
        (self.source / self.pinball).unlink()
        self.run_import()
        self.assertFalse((self.root / 'C/WINDOWS/Desktop/Pinball.lnk').exists())

    def test_shortcut_icons_reference_the_program_and_upgrade_original_links(self):
        self.run_import()
        desktop = self.root / 'C/WINDOWS/Desktop/Pinball.lnk'
        menu = self.root / 'C/WINDOWS/Start Menu/Programs/Games/Pinball.lnk'
        target = r'C:\Program Files\Windows NT\Pinball\PINBALL.EXE'
        original = xp.shortcut(target, target.rsplit('\\', 1)[0], 'Pinball', 2)
        current = desktop.read_bytes()
        self.assertTrue(struct.unpack_from('<I', current, 20)[0] & 0x40)
        self.assertTrue(current.endswith(struct.pack('<H', len(target)) + target.encode() + bytes(4)))
        desktop.write_bytes(original)
        menu.write_bytes(b'custom icon')
        xp.repair_profile(self.root, self.me)
        self.assertEqual(desktop.read_bytes(), current)
        self.assertEqual(menu.read_bytes(), b'custom icon')
        desktop.unlink()
        desktop.symlink_to(menu)
        xp.repair_profile(self.root, self.me)
        self.assertTrue(desktop.is_symlink())
        self.assertEqual(menu.read_bytes(), b'custom icon')

    def test_documents_icon_respects_newer_guest_preferences(self):
        path = xp.DOCUMENTS_ICON.split('Classes\\')[1]
        (self.source / 'WINDOWS/system32/mydocs.dll').write_bytes(b'MZ XP')
        self.run_import({path.lower(): (path, None, None, [('', 1, b'mydocs.dll')])})
        journal = self.root / 'C.registry'
        installed = journal.read_bytes()
        new_icon = br'C:\WINDOWS\system32\mydocs.dll,-100' + b'\0'
        self.assertTrue(installed.endswith(new_icon))
        record = xp.win98_folder.journal_record(3, xp.DOCUMENTS_ICON, '')
        old = installed[:installed.rindex(record)]
        journal.write_bytes(old)
        xp.repair_profile(self.root, self.me)
        xp.repair_profile(self.root, self.me)
        self.assertEqual(journal.read_bytes(), installed)
        for edit in (record + struct.pack('<II', 1, 7) + b'custom\0',
                     xp.win98_folder.journal_record(4, xp.DOCUMENTS_ICON, '')):
            journal.write_bytes(old + edit)
            xp.repair_profile(self.root, self.me)
            self.assertEqual(journal.read_bytes(), old + edit)

    def test_repair_leaves_a_running_profile_unchanged(self):
        import fcntl
        self.run_import()
        link = self.root / 'C/WINDOWS/Desktop/Pinball.lnk'
        link.unlink()
        with (self.root / 'C.host-lock').open('w') as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            with self.assertRaisesRegex(RuntimeError, 'Quit neoXP'):
                xp.repair_profile(self.root, self.me)
        self.assertFalse(link.exists())

    def test_repair_preserves_custom_links_and_adds_xp_notepad(self):
        self.run_import()
        desktop = self.root / 'C/WINDOWS/Desktop/Notepad.lnk'
        programs = self.root / 'C/WINDOWS/Start Menu/Programs/Accessories/Notepad.lnk'
        desktop.unlink()
        programs.write_bytes(b'custom')
        xp.repair_profile(self.root, self.me)
        self.assertEqual(programs.read_bytes(), b'custom')
        self.assertIn(br'C:\WINDOWS\system32\notepad.exe', desktop.read_bytes())
        self.assertIn(br'C:\My Documents', desktop.read_bytes())

    def test_repair_only_supplies_missing_helpers(self):
        self.run_import()
        runtime = self.root / 'Runtime/WINDOWS'
        (runtime / 'CONTROL.EXE').write_bytes(b'MZ existing')
        (runtime / 'COMMAND/START.EXE').unlink()
        self.disk.unlink()
        journal = self.root / 'C.registry'
        journal.write_bytes(journal.read_bytes() + b'personal settings')
        before = journal.read_bytes()
        xp.repair_profile(self.root, self.me)
        xp.repair_profile(self.root, self.root / 'support-no-longer-available')
        self.assertEqual((runtime / 'CONTROL.EXE').read_bytes(), b'MZ existing')
        self.assertFalse((runtime / 'RUNDLL32.EXE').exists())
        self.assertEqual((runtime / 'COMMAND/START.EXE').read_bytes(), b'MZ Me')
        self.assertEqual(journal.read_bytes(), before)
        self.assertEqual((self.root / 'C/WINDOWS/explorer.exe').read_bytes(), b'MZ XP')

    def test_repair_refuses_unrelated_folders(self):
        with self.assertRaisesRegex(RuntimeError, 'neoXP profile'):
            xp.repair_profile(self.me, self.me)
        self.assertFalse((self.me / 'Runtime').exists())

    def test_repair_checks_all_launchers_before_adding_any(self):
        self.run_import()
        runtime = self.root / 'Runtime/WINDOWS'
        (runtime / 'COMMAND/START.EXE').unlink()
        (self.me / 'WINDOWS/COMMAND/START.EXE').write_bytes(b'invalid')
        with self.assertRaisesRegex(RuntimeError, 'Invalid NeoMe launcher'):
            xp.repair_profile(self.root, self.me)
        self.assertFalse((runtime / 'COMMAND/START.EXE').exists())

    def test_repair_does_not_follow_a_launcher_symlink(self):
        self.run_import()
        path = self.root / 'Runtime/WINDOWS/COMMAND/START.EXE'
        path.unlink()
        path.symlink_to(self.disk)
        with self.assertRaisesRegex(RuntimeError, 'symlink'):
            xp.repair_profile(self.root, self.me)
        self.assertEqual(self.disk.read_bytes(), b'original disk')

    def test_existing_profiles_are_never_replaced(self):
        self.root.mkdir()
        for name in ('C', 'C.registry', 'Runtime'):
            p = self.root / name
            p.write_bytes(b'keep')
            with self.assertRaises(FileExistsError):
                xp.import_xp(self.disk, self.root, self.me)
            self.assertEqual(p.read_bytes(), b'keep')
            p.unlink()

    def test_invalid_hive_leaves_no_profile(self):
        (self.source / 'WINDOWS/system32/config/software').write_bytes(b'bad')
        with self.assertRaisesRegex(RuntimeError, 'hive'):
            self.run_import()
        self.assertEqual(list(self.root.iterdir()), [])

    def test_in_use_disk_rejected_before_mount(self):
        with patch.object(xp.subprocess, 'run') as run, patch.object(xp.subprocess, 'check_output') as attach:
            run.return_value.returncode = 0
            with self.assertRaisesRegex(RuntimeError, 'Shut down'), xp.mount_xp(self.disk):
                self.fail('unexpected mount')
            attach.assert_not_called()

    def test_read_only_mount_ejected_on_error(self):
        plist = plistlib.dumps({'system-entities': [{'dev-entry': '/dev/disk9'},
                                                   {'mount-point': str(self.source)}]})
        with patch.object(xp.subprocess, 'run') as run, patch.object(xp.subprocess, 'check_output', return_value=plist) as attach:
            run.return_value.returncode = 1
            with self.assertRaisesRegex(RuntimeError, 'failure'), xp.mount_xp(self.disk) as mounted:
                self.assertEqual(mounted, self.source)
                raise RuntimeError('failure')
            self.assertIn('-readonly', attach.call_args.args[0])
            run.assert_called_with(['hdiutil', 'detach', '/dev/disk9'], check=True)


if __name__ == '__main__':
    unittest.main()
