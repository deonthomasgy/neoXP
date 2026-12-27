#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the seven XP desktop repair plan sections on private APFS drive copies."""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from itertools import chain, zip_longest
import os
from pathlib import Path
import subprocess
import sys


TOOLS = Path(__file__).resolve().parent
SECTIONS = {
    1: ('neoxp_desktop_commands', 'neoxp_standalone'),
    2: ('neoxp_tasks', 'neoxp_folders', 'neoxp_pictures', 'neoxp_options', 'neoxp_sidebar'),
    3: ('neoxp_start', 'neoxp_apps'),
    4: ('neoxp_files', 'neoxp_task_files', 'neoxp_transfer'),
    5: ('neoxp_settings', 'neoxp_display', 'neoxp_appwiz'),
    6: ('neoxp_session', 'neoxp_launch', 'neoxp_sc', 'xp_scm_host'),
    7: ('neoxp_integration',),
}


def command(test, root, host, require_host_disc=False):
    args = [sys.executable, '-u', str(TOOLS / f'test_{test}.py'), '--root', str(root), '--host', str(host)]
    if test == 'neoxp_apps':
        args.append('--xp-only')
    if test == 'neoxp_integration' and require_host_disc:
        args.append('--require-host-disc')
    return args


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--section', type=int, action='append', choices=SECTIONS,
                        help='Run just this plan section. Repeat to combine sections.')
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--host', type=Path, default=TOOLS.parent / 'build/neoXP.app/Contents/MacOS/neoXP')
    parser.add_argument('--require-host-disc', action='store_true',
                        help='In section 7 require an unrelated optical disc to be present throughout.')
    parser.add_argument('--jobs', type=int, default=1, help='Number of independent suites to run in parallel')
    parser.add_argument('--list', action='store_true', help='List the selected suites and exit')
    args = parser.parse_args()
    selected = set(args.section or SECTIONS)
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    if args.require_host_disc and 7 not in selected:
        parser.error('--require-host-disc needs section 7')
    if args.list:
        for section in sorted(selected):
            print(section, *SECTIONS[section])
        return 0
    host = args.host.resolve()
    root = args.root.resolve()
    if host.name != 'neoXP' or not host.is_file() or (host.parent / 'qemu-system-i386').exists():
        parser.error('Specify the native neoXP executable')
    if not (root / 'C/.neoxp-standalone').is_file() or (root / 'C').is_symlink():
        parser.error('Specify an extracted XP-only profile')

    # Start the longest suites early. Each suite creates its own drive,
    # journal and dummy display. No tests are run on the supplied drive.
    order = (7, 5, 4, 2, 6, 3, 1) if args.jobs > 1 else sorted(selected)
    groups = [SECTIONS[n] for n in order if n in selected]
    batches = zip_longest(*groups) if args.jobs > 1 else groups
    tests = [test for test in chain.from_iterable(batches) if test]

    def run(test):
        sys.stdout.write(f'Running {test}\n')
        sys.stdout.flush()
        return subprocess.run(command(test, root, host, args.require_host_disc)).returncode

    failures = []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        running = {pool.submit(run, test): test for test in tests}
        for future in as_completed(running):
            test = running[future]
            if future.result():
                print(f'FAILED {test}', flush=True)
                failures.append(test)
            else:
                print(f'Passed {test}', flush=True)
    print(f'Passed {len(tests)-len(failures)} of {len(tests)} XP desktop suites')
    if failures:
        print('Failed suites', *sorted(failures))
    return int(bool(failures))


if __name__ == '__main__':
    os.umask(0o077)
    raise SystemExit(main())
