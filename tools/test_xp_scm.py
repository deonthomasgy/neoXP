# SPDX-License-Identifier: GPL-2.0-or-later
"""Test the guest service manager against synthetic imported services.

To also check a private offline XP SYSTEM hive set NEOXP_TEST_SYSTEM_HIVE
to its file path. Only aggregate counts are printed.
"""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class ServiceManagerTests(unittest.TestCase):
    def test_guest_queries(self):
        root = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory(prefix='neoxp-scm-') as work:
            binary = Path(work) / 'test_scm'
            subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I', root / 'src', root / 'tools/test_xp_scm.cpp', '-o', binary], check=True)
            subprocess.run([binary], check=True)
            if hive := os.environ.get('NEOXP_TEST_SYSTEM_HIVE'):
                subprocess.run([binary, hive], check=True)


if __name__ == '__main__':
    unittest.main()
