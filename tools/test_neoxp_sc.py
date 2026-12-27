#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the installed English XP Service Controller in a private macOS profile."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SC = r'C:\WINDOWS\system32\sc.exe'


def query(host, machine, command, api, *, classic=False):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('NEO98_', 'NEOXP_'))}
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               NEO98_SETTINGS_DIR=str(machine / 'settings'), NEO98_LOG_DIR=str(machine / 'logs'),
               NEO98_TRACE_CALLS_FROM='1', NEO98_HOST_DEADLINE='12')
    if classic:
        env['NEOXP_CLASSIC'] = '1'
    result = subprocess.run([host, '--machine', machine, '--offline', '--no-microphone',
                             '--exe', SC, '--command', f'"{SC}" {command}'],
                            env=env, cwd=machine, capture_output=True, timeout=25)
    # Verify real guest code executed the query. Only inspect the captured
    # console stream in memory. Service configuration can be user-specific.
    log = result.stdout.decode(errors='replace')
    expected = (f'drive C: {machine}/C', 'neoXP system messages loaded from XP KERNEL32.DLL',
                'NEOXP.CRT!__wgetmainargs ', 'NEOXP.SCM!OpenSCManagerW ',
                f'NEOXP.SCM!{api} ', 'NEO98 HOST exited code=0 ')
    if (result.returncode or not all(item in log for item in expected)
            or any(item in log for item in ('CRASHREPORT', 'FAULT BOX', 'Unhandled guest exception'))):
        raise RuntimeError(f'Guest sc.exe failed to finish {command}')
    if (machine / 'C/.neoxp-standalone').is_file() and 'registry starts from XP SYSTEM and SOFTWARE' not in log:
        raise RuntimeError('Guest sc.exe did not load the standalone NT registry')
    writes = re.findall(r'^CONSOLE_WRITE data=([0-9a-f]+)', log, re.MULTILINE)
    return b''.join(bytes.fromhex(piece) for piece in writes).decode('cp437')


def exercise(root, host):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    with tempfile.TemporaryDirectory(prefix='neoxp-sc-') as folder:
        machine = Path(folder).resolve()
        standalone = (root / 'C/.neoxp-standalone').is_file()
        for name in (('C',) if standalone else ('C', 'Runtime', 'C.registry')):
            source = root / name
            if source.is_symlink() or not (source.is_file() if name == 'C.registry' else source.is_dir()):
                raise ValueError(f'Expected an imported {name}')
            subprocess.run(['cp', '-cR', source, machine], check=True)

        for classic in (False, True):
            status = query(host, machine, 'query "Themes"', 'QueryServiceStatus', classic=classic)
            state = r'1\s+STOPPED' if classic else r'4\s+RUNNING'
            if 'SERVICE_NAME: Themes' not in status or not re.search(r'STATE\s*:\s*' + state, status):
                raise AssertionError('Guest service state disagrees with the selected desktop style')
        extended = query(host, machine, 'queryex Themes', 'QueryServiceStatusEx')
        if 'SERVICE_NAME: Themes' not in extended or 'RUNNING' not in extended or 'PID' not in extended:
            raise AssertionError('Missing extended status from SC')
        # Exercise SC's wide argument parser and numeric buffer-size option.
        services = query(host, machine, 'query type= service state= all bufsize= 131072', 'EnumServicesStatusW')
        if ('SERVICE_NAME: Themes' not in services or services.count('SERVICE_NAME:') < 2
                or 'RUNNING' not in services or 'STOPPED' not in services):
            raise AssertionError('SC did not enumerate running and stopped services')
        config = query(host, machine, 'qc Themes', 'QueryServiceConfigW')
        if not all(k in config for k in ('SERVICE_NAME: Themes', 'BINARY_PATH_NAME', 'DEPENDENCIES',
                                         'START_TYPE', 'SERVICE_START_NAME')):
            raise AssertionError('SC could not read the complete service configuration')
        missing = query(host, machine, 'query NeoXPNoSuchService', 'OpenServiceW')
        if 'FAILED 1060' not in missing or 'does not exist' not in missing:
            raise AssertionError('SC failed to report a missing service with its system error text')
    print('PASS XP sc.exe query, queryex, enumeration, qc, missing service and Classic desktop state')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    exercise(args.root.resolve(), args.host.resolve())
