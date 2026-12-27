#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check which XP tests run on CI and which require an installed guest."""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_xp_desktop as desktop
import test_public as public


class RunnerTests(unittest.TestCase):
    def test_plan_coverage(self):
        suites = [name for group in desktop.SECTIONS.values() for name in group]
        self.assertEqual(set(desktop.SECTIONS), set(range(1, 8)))
        self.assertEqual(len(suites), len(set(suites)))
        self.assertTrue(public.NEEDS_XP <= {p.name for p in public.scripts()})
        self.assertTrue({'test_neoxp.py', 'test_import_xp.py', 'test_xp_scm.py'}.isdisjoint(public.NEEDS_XP))
        for suite in suites:
            args = desktop.command(suite, 'profile', 'host', require_host_disc=True)
            self.assertIn(Path(args[2]).name, public.NEEDS_XP)
            self.assertEqual(args[3:7], ['--root', 'profile', '--host', 'host'])
            self.assertEqual('--xp-only' in args, suite == 'neoxp_apps')
            self.assertEqual('--require-host-disc' in args, suite == 'neoxp_integration')

    def result(self, name, source):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            script = folder / name
            script.write_text(source)
            with (patch.object(public, 'ROOT', folder),
                  patch.object(public.neo98, 'tool_environment', return_value={})):
                return public.run(Path(sys.executable), script, None, folder, 15, folder / 'no-windows')

    def test_public_check_never_starts_the_guest(self):
        result = self.result('test_neoxp_launch.py', """
import os, sys
assert sys.argv[1:] == ['--help']
assert os.environ['HOME'] == os.environ['NEO98_SETTINGS_DIR']
print('--root --host')
""")
        self.assertEqual(result['status'], 'NEEDS-XP')

    def test_import_and_option_errors_fail(self):
        for source in ("raise ImportError('fixture')", "print('--root')", "raise SystemExit(77)"):
            self.assertEqual(self.result('test_neoxp_launch.py', source)['status'], 'FAIL')

    def test_unregistered_suite_runs_in_full(self):
        source = "import sys\nassert len(sys.argv) == 1"
        self.assertEqual(self.result('test_neoxp_unit.py', source)['status'], 'PASS')
        self.assertEqual(self.result('test_neoxp_unit.py', 'raise SystemExit(1)')['status'], 'FAIL')


if __name__ == '__main__':
    unittest.main()
