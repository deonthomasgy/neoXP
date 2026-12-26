# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the folder importer with disposable data and no installation media."""
from contextlib import nullcontext
import json
from pathlib import Path
import plistlib
import shutil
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
        for name in ('explorer.exe', 'system32/ntdll.dll', 'system32/kernel32.dll',
                     'system32/config/software', 'system/winspool.drv'):
            p = self.source / 'WINDOWS' / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(b'regf' if name.endswith('/software') else b'MZ XP')
        for name in ('SYSTEM/WINSPOOL.DRV', 'FONTS/VGAFIX.FON', 'SYSTEM.DAT',
                     'USER.DAT', 'EXPLORER.EXE', 'CLASSES.DAT', 'COMMAND/START.EXE'):
            p = self.me / 'WINDOWS' / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(b'MZ Me')
        self.pinball = Path('Program Files/Windows NT/Pinball/PINBALL.EXE')
        (self.source / self.pinball).parent.mkdir(parents=True)
        (self.source / self.pinball).write_bytes(b'MZ game')

    def run_import(self):
        def copy(args, check):
            self.assertEqual(args[:2], ['rsync', '-rt'])
            self.assertIn('--exclude=/pagefile.sys', args)
            shutil.copytree(args[-2], args[-1], dirs_exist_ok=True)

        with patch.object(xp, 'mount_xp', return_value=nullcontext(self.source)), \
                patch.object(xp.subprocess, 'run', side_effect=copy), \
                patch.object(xp.import_registry, 'parse', return_value={'tree': {}}):
            xp.import_xp(self.disk, self.root, self.me)

    def test_separate_shell_and_preserved_files(self):
        self.run_import()
        drive = self.root / 'C'
        runtime = self.root / 'Runtime/WINDOWS'
        self.assertEqual((drive / 'WINDOWS/explorer.exe').read_bytes(), b'MZ XP')
        self.assertEqual((drive / 'WINDOWS/system32/config/software').read_bytes(), b'regf')
        self.assertEqual((drive / 'WINDOWS/system.xp/winspool.drv').read_bytes(), b'MZ XP')
        self.assertEqual((runtime / 'SYSTEM/WINSPOOL.DRV').read_bytes(), b'MZ Me')
        self.assertEqual((runtime / 'neoXPShell.exe').read_bytes(), b'MZ Me')
        self.assertEqual((runtime / 'COMMAND/START.EXE').read_bytes(), b'MZ Me')
        self.assertFalse((drive / 'WINDOWS/system').exists())
        self.assertIn(b'PINBALL.EXE', (drive / 'WINDOWS/Desktop/Pinball.lnk').read_bytes())
        self.assertEqual(json.loads((drive / '.neo98-setup.json').read_text())['shell'], 'NeoMe Explorer')
        journal = (self.root / 'C.registry').read_bytes()
        self.assertTrue(journal.startswith(xp.win98_folder.JOURNAL_SIGNATURE))
        self.assertIn(b'Bliss.bmp', journal)
        self.assertTrue((self.source / 'WINDOWS/system/winspool.drv').is_file())
        self.assertEqual(self.disk.read_bytes(), b'original disk')

    def test_missing_game_adds_no_dead_shortcut(self):
        (self.source / self.pinball).unlink()
        self.run_import()
        self.assertFalse((self.root / 'C/WINDOWS/Desktop/Pinball.lnk').exists())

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
