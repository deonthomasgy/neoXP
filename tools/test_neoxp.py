# SPDX-License-Identifier: GPL-2.0-or-later
"""Test the macOS XP profile without a Windows CD or an emulator."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import mac_app


class XPTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        work = tempfile.TemporaryDirectory()
        cls.addClassCleanup(work.cleanup)
        cls.work = Path(work.name)
        cls.launcher = cls.work / 'launcher'
        subprocess.run(['c++', '-std=c++17', '-I', str(TOOLS), '-x', 'c++', '-',
                        '-o', str(cls.launcher)], check=True, text=True, input="""
#include "host_xp.h"
#include <iostream>
int main(int argc, char **argv) {
    std::cerr << HostXP::Start(argv[1], argv[2], argc == 4);
    return 1; // successful exec never returns
}
""")
        cls.contents = cls.work / 'neoXP.app/Contents'
        emulator = cls.contents / 'MacOS/qemu-system-i386'
        emulator.parent.mkdir(parents=True)
        emulator.write_text('#!/bin/sh\nprintf "%s\\\\n" "$@"\n')
        emulator.chmod(0o755)
        bios = cls.contents / 'Resources/pc-bios/bios-256k.bin'
        bios.parent.mkdir(parents=True)
        bios.touch()

    def setUp(self):
        home = tempfile.TemporaryDirectory(dir=self.work, prefix='home, with spaces ')
        self.addCleanup(home.cleanup)
        self.home = Path(home.name)
        self.root = self.home / 'neoXP'
        self.root.mkdir(mode=0o700)
        self.iso = self.root / 'WindowsXP.iso'
        self.disk = self.root / 'WindowsXP.raw'

    def launch(self, *args):
        return subprocess.run([self.launcher, self.contents, self.home, *args],
                              capture_output=True, text=True)

    def test_bundle_identity(self):
        info = mac_app.xp_info_plist('1.0', '23')
        for field in ('CFBundleName', 'CFBundleDisplayName', 'CFBundleExecutable', 'CFBundleIconFile'):
            self.assertEqual(info[field], 'neoXP')
        self.assertNotIn('NSServices', info)
        self.assertNotIn('CFBundleDocumentTypes', info)
        self.assertNotEqual(info['CFBundleIdentifier'], mac_app.IDENTIFIER)

    def test_native_unicode(self):
        test = self.work / 'test_xp_unicode'
        subprocess.run(['c++', '-std=c++17', '-I', str(TOOLS.parent / 'src'),
                        str(TOOLS / 'test_xp_unicode.cpp'), '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_first_launch_and_restart(self):
        self.assertIn('WindowsXP.iso', self.launch().stderr)
        self.assertFalse(self.disk.exists())
        self.iso.touch()
        first = self.launch()
        self.assertEqual(first.returncode, 0, first.stderr)
        self.assertEqual(self.disk.stat().st_size, 8 * 1024**3)
        self.assertEqual(self.disk.stat().st_mode & 0o777, 0o600)
        self.assertIn('order=cd', first.stdout)
        self.assertIn('-nic\nnone\n', first.stdout)
        self.assertNotIn('-qmp', first.stdout)
        with self.disk.open('r+b') as image:
            image.write(b'installed')
        self.iso.unlink()
        restart = self.launch()
        self.assertEqual(restart.returncode, 0, restart.stderr)
        self.assertNotIn('-cdrom', restart.stdout)
        with self.disk.open('rb') as image:
            self.assertEqual(image.read(9), b'installed')

    def test_monitor_requires_private_directory(self):
        self.disk.touch()
        self.assertIn('unix:setup.sock', self.launch('--setup-monitor').stdout)
        self.root.chmod(0o755)
        self.assertNotEqual(self.launch('--setup-monitor').returncode, 0)

    def test_symlink_does_not_open_another_disk(self):
        other = self.home / 'other.raw'
        other.write_bytes(b'untouched')
        self.disk.symlink_to(other)
        self.iso.touch()
        self.assertNotEqual(self.launch().returncode, 0)
        self.assertEqual(other.read_bytes(), b'untouched')


if __name__ == '__main__':
    unittest.main()
