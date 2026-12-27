# SPDX-License-Identifier: GPL-2.0-or-later
"""Test the macOS XP profile without a Windows CD or an emulator."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import mac_app
import xp_shortcuts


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
    if (argc >= 2 && std::string(argv[1]) == "--select") {
        const auto launch = HostXP::Select(HostSettings::Home(), argc-1, argv+1);
        std::cout << launch.desktop << " " << launch.StandaloneProfile() << " "
                  << launch.Valid() << " " << launch.machine;
        return 0;
    }
    if (argc == 3 && std::string(argv[1]) == "--ready") {
        std::cout << HostXP::Ready(argv[2]);
        return 0;
    }
    if (argc == 3 && std::string(argv[1]) == "--profile") {
        const auto root = HostXP::ProfileRoot(argv[2]);
        std::cout << HostXP::NativeHost() << " " << (!root.empty() && HostXP::HasControlPanels(root))
                  << " " << root;
        return 0;
    }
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

    def test_native_profile_and_legacy_repair(self):
        binaries = self.home / 'bin'
        binaries.mkdir()

        def profile(name, folder):
            exe = binaries / name
            if not exe.exists():
                exe.hardlink_to(self.launcher)
            return subprocess.check_output([exe, '--profile', folder], text=True)

        drive = self.root / 'C'
        drive.mkdir()
        (drive / '.neo98-setup.json').touch()
        (self.root / 'C.registry').touch()
        self.assertEqual(profile('neoXP', self.root), '1 0 ')  # plain 9x folder
        windows = self.root / 'Runtime/WINDOWS'
        windows.mkdir(parents=True)
        (windows / 'SYSTEM.DAT').touch()
        self.assertEqual(profile('neoXP', self.root), '1 0 ')  # missing XP tree
        (drive / 'WINDOWS/system32').mkdir(parents=True)
        (drive / 'WINDOWS/system32/ntdll.dll').touch()
        (drive / 'WINDOWS/explorer.exe').touch()
        self.assertEqual(profile('neoXP', drive), f'1 0 {self.root}')
        (windows / 'RUNDLL32.EXE').touch()
        (windows / 'CONTROL.EXE').touch()
        self.assertEqual(profile('neoXP', self.root), f'1 0 {self.root}')
        (drive / 'WINDOWS/system32/rundll32.exe').touch()
        self.assertEqual(profile('neoXP', self.root), f'1 0 {self.root}')
        (drive / 'WINDOWS/system32/control.exe').touch()
        self.assertEqual(profile('neoXP', self.root), f'1 1 {self.root}')
        self.assertEqual(profile('NeoMe', drive), f'0 1 {self.root}')
        self.assertEqual(profile('neo98-host', drive), f'0 1 {self.root}')

    def test_finder_requires_xp_and_legacy_is_explicit(self):
        def select(*args):
            return subprocess.check_output([self.launcher, '--select', *args], text=True,
                                           env=dict(os.environ, HOME=str(self.home)))

        def fixture(root, paths):
            for name in paths:
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()

        common = ('C/.neo98-setup.json', 'C/WINDOWS/explorer.exe', 'C/WINDOWS/system32/ntdll.dll')
        fixture(self.root, (*common, 'Runtime/WINDOWS/SYSTEM.DAT', 'C.registry'))
        xp = self.home / 'neoXP-standalone'
        self.assertEqual(select(), f'1 1 0 {xp}')
        self.assertEqual(select('--machine', self.root), f'0 0 1 {self.root}')
        fixture(xp, (*common, 'C/WINDOWS/system32/config/software', 'C/WINDOWS/system32/config/system'))
        self.assertEqual(select(), f'1 1 0 {xp}')
        fixture(xp, ('C/.neoxp-standalone',))
        self.assertEqual(select(), f'1 1 1 {xp}')
        self.assertEqual(select('-psn_0_1234', '-NSDocumentRevisionsDebugMode', 'YES'), f'1 1 1 {xp}')
        self.assertEqual(select('--machine', xp), f'0 1 1 {xp}')
        fixture(xp, ('Runtime/WINDOWS/SYSTEM.DAT', 'C.registry'))
        self.assertEqual(select(), f'1 1 0 {xp}')
        (xp / 'C/.neoxp-standalone').unlink()
        self.assertEqual(select(), f'1 1 0 {xp}')

    def test_explicit_standalone_profile(self):
        def ready():
            return subprocess.check_output([self.launcher, '--ready', self.root], text=True) == '1'

        drive = self.root / 'C'
        for path in ('.neo98-setup.json', 'WINDOWS/explorer.exe', 'WINDOWS/system32/ntdll.dll',
                     'WINDOWS/system32/config/software'):
            item = drive / path
            item.parent.mkdir(parents=True, exist_ok=True)
            item.touch()
        (drive / '.neoxp-standalone').write_text('1\n')
        self.assertFalse(ready())
        (drive / 'WINDOWS/system32/config/system').touch()
        self.assertTrue(ready())
        # The compatibility settings picker cannot switch to an XP-only drive.
        for item in (self.root, drive):
            self.assertEqual(subprocess.check_output([self.launcher, '--profile', item], text=True), '0 0 ')
        (self.root / 'C.registry').touch()
        self.assertTrue(ready())
        (self.root / 'Runtime').mkdir()
        self.assertFalse(ready())

    def test_start_places(self):
        test = self.work / 'test_xp_start'
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(TOOLS.parent / 'src'), str(TOOLS / 'test_xp_start.cpp'),
                        '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_xp_automation(self):
        test = self.work / 'test_xp_automation'
        subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(TOOLS.parent / 'src'), str(TOOLS / 'test_xp_automation.cpp'),
                        '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_xp_shell_classes(self):
        test = self.work / 'test_xp_shell_classes'
        subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(TOOLS.parent / 'src'), str(TOOLS / 'test_xp_shell_classes.cpp'),
                        '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_standalone_launcher_selection(self):
        app = self.home / 'Applications/neoXP.app'
        binary = app / 'Contents/MacOS/neoXP'
        binary.parent.mkdir(parents=True)
        binary.touch()
        output = self.home / 'Applications'
        with self.assertRaisesRegex(ValueError, 'standalone'):
            xp_shortcuts.install(app, self.root, output)
        drive = self.root / 'C'
        (drive / 'WINDOWS/system32').mkdir(parents=True)
        (drive / '.neoxp-standalone').touch()
        (drive / 'WINDOWS/system32/calc.exe').touch()
        with patch.object(xp_shortcuts, 'launcher') as create:
            xp_shortcuts.install(app, self.root, output)
            create.assert_called_once_with(app, self.root, output, 'Calculator', 'calc.exe')
        with self.assertRaisesRegex(ValueError, 'Explorer'):
            xp_shortcuts.install(app, self.root, output, desktop=True)
        (drive / 'WINDOWS/explorer.exe').touch()
        with patch.object(xp_shortcuts, 'launcher') as create:
            xp_shortcuts.install(app, self.root, output, desktop=True)
            create.assert_called_once_with(app, self.root, output, 'Standalone', 'explorer.exe')
        existing = output / 'neoXP Calculator.app'
        existing.write_text('personal file')
        with self.assertRaises(FileExistsError):
            xp_shortcuts.install(app, self.root, output)
        self.assertEqual(existing.read_text(), 'personal file')
        (binary.parent / 'qemu-system-i386').touch()
        with self.assertRaisesRegex(ValueError, 'native'):
            xp_shortcuts.install(app, self.root, output)

    def test_about_dialog(self):
        test = self.work / 'test_xp_about'
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(TOOLS.parent / 'src'), str(TOOLS / 'test_xp_about.cpp'),
                        '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_xp_bind_context(self):
        test = self.work / 'test_xp_bind'
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(TOOLS.parent / 'src'), str(TOOLS / 'test_xp_bind.cpp'),
                        '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_xp_shared_counter_descriptor(self):
        test = self.work / 'test_xp_descriptor'
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(TOOLS.parent / 'src'), str(TOOLS / 'test_xp_descriptor.cpp'),
                        '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_xp_ole_clipboard(self):
        test = self.work / 'test_xp_clipboard'
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(TOOLS.parent / 'src'), str(TOOLS / 'test_xp_clipboard.cpp'),
                        '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_xp_start_dialog(self):
        test = self.work / 'test_xp_start_dialog'
        src = TOOLS.parent / 'src'
        subprocess.run(['c++', '-std=c++17', '-I', str(src),
                        str(TOOLS / 'test_xp_start_dialog.cpp'), str(src / 'files.cpp'),
                        str(src / 'dialog_template.cpp'), str(src / 'system_tree.cpp'),
                        str(src / 'volume.cpp'), '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_xp_stream(self):
        test = self.work / 'test_xp_stream'
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(TOOLS.parent / 'src'), str(TOOLS / 'test_xp_stream.cpp'),
                        '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_xp_file_transfer(self):
        test = self.work / 'test_xp_file_transfer'
        src = TOOLS.parent / 'src'
        subprocess.run(['c++', '-std=c++17', '-I', str(src),
                        str(TOOLS / 'test_xp_file_transfer.cpp'), str(src / 'files.cpp'),
                        str(src / 'system_tree.cpp'), str(src / 'volume.cpp'), '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_xp_selected_font(self):
        test = self.work / 'test_xp_gdi'
        src = TOOLS.parent / 'src'
        sources = ('gdi', 'gdi_font_catalog', 'gdi_truetype', 'dibeng', 'dib_text', 'win98_rect')
        # Omit unused driver entry points. This fixture only needs raster fonts.
        strip = '-Wl,-dead_strip' if sys.platform == 'darwin' else '-Wl,--gc-sections'
        subprocess.run(['c++', '-std=c++17', '-DNEO98_RUNTIME_CONTENT', '-ffunction-sections',
                        '-fdata-sections', strip, '-I', src, TOOLS / 'test_xp_gdi.cpp',
                        *(src / (name + '.cpp') for name in sources), '-o', test], check=True)
        subprocess.run([test], check=True)

    def test_native_unicode(self):
        test = self.work / 'test_xp_unicode'
        subprocess.run(['c++', '-std=c++17', '-I', str(TOOLS.parent / 'src'),
                        str(TOOLS / 'test_xp_unicode.cpp'), '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_standalone_inputs(self):
        test = self.work / 'test_xp_standalone'
        src = TOOLS.parent / 'src'
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                        '-DNEO98_RUNTIME_CONTENT', '-I', src, TOOLS / 'test_xp_standalone.cpp',
                        src / 'pe32.cpp', src / 'win98_exports.cpp', '-o', test], check=True)
        subprocess.run([test], check=True)

    def test_nt_registry(self):
        test = self.work / 'test_xp_registry'
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                        str(TOOLS / 'test_xp_registry.cpp'), '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_luna_and_applet_routing(self):
        test = self.work / 'test_xp_luna'
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                        '-I', str(TOOLS.parent / 'src'), str(TOOLS / 'test_xp_luna.cpp'),
                        '-o', str(test)], check=True)
        subprocess.run([test], check=True)

    def test_desktop_plan(self):
        from check_xp_desktop import SECTIONS, command

        self.assertEqual(set(SECTIONS), set(range(1, 8)))
        suites = [test for group in SECTIONS.values() for test in group]
        self.assertEqual(len(set(suites)), len(suites))
        for name in suites:
            args = command(name, self.home, self.launcher, require_host_disc=True)
            self.assertTrue((TOOLS / f'test_{name}.py').is_file())
            self.assertEqual(args[args.index('--root')+1], str(self.home))
            self.assertEqual(args[args.index('--host')+1], str(self.launcher))
            self.assertEqual('--xp-only' in args, name == 'neoxp_apps')
            self.assertEqual('--require-host-disc' in args, name == 'neoxp_integration')
            self.assertNotIn('--require-host-disc', command(name, self.home, self.launcher))

    def test_explorer_idle_resources(self):
        from host_window_lists import check_resources

        def sample(idle, active=280):
            return dict(windows=38, processes=1, menus=0, idle_dcs=idle, gdi=active+5*idle,
                        kernel=33, threads=7, heap_bytes=2160, committed_pages=706)

        warm = [sample(1), sample(2)]
        with patch('builtins.print'):
            check_resources(warm + [sample(2), sample(1), sample(2), sample(2)])
        for growth in (1, 5):
            with self.assertRaisesRegex(AssertionError, 'active_gdi'):
                check_resources(warm + [sample(2), sample(1, 280+growth)])
        with self.assertRaisesRegex(AssertionError, 'DC cache'):
            check_resources(warm + [sample(1), sample(2), sample(3)])

    def test_xp_session(self):
        test = self.work / 'test_xp_session'
        subprocess.run(['c++', '-std=c++17',
                        '-I', str(TOOLS.parent / 'src'), str(TOOLS / 'test_xp_session.cpp'),
                        '-o', str(test)], check=True)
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
