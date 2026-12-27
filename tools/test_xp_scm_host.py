#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run a freestanding x86 service client against an APFS clone on macOS.

Build the native host first. Put clang, llvm-dlltool and lld-link on PATH.
The original profile stays untouched. No registry values are printed.
"""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def build(machine, env):
    from build_host_devices import import_libraries
    src = ROOT / 'tools/test_xp_scm_guest.c'
    obj = machine / 'scmtest.obj'
    exe = machine / 'C/scmtest.exe'
    libs = import_libraries(machine / 'imports', env, [src])
    subprocess.run(['clang', '--target=i686-pc-windows-msvc', '-O2', '-ffreestanding', '-fno-builtin',
                    '-fno-stack-protector', '-Wall', '-Wextra', '-Werror', '-c', src, '-o', obj],
                   env=env, check=True)
    subprocess.run(['lld-link', '/entry:mainCRTStartup', '/subsystem:windows,5.1', '/osversion:5.1',
                    '/machine:x86', '/nodefaultlib', '/timestamp:0', '/out:' + str(exe), obj, *libs],
                   env=env, check=True)


def exercise(root, host, classic=False):
    if host.name != 'neoXP' or (host.parent / 'qemu-system-i386').exists():
        raise ValueError('Specify the native neoXP executable')
    with tempfile.TemporaryDirectory(prefix='neoxp-scm-host-') as folder:
        machine = Path(folder).resolve()
        standalone = (root / 'C/.neoxp-standalone').is_file()
        for name in (('C',) if standalone else ('C', 'Runtime', 'C.registry')):
            source = root / name
            if source.is_symlink() or not (source.is_file() if name == 'C.registry' else source.is_dir()):
                raise ValueError(f'Expected an imported {name}')
            subprocess.run(['cp', '-cR', source, machine], check=True)
        for path in (machine / 'C/scmtest.exe', machine / 'C/scmtest.bin'):
            if path.exists() or path.is_symlink():
                raise ValueError(f'The test profile already contains {path.name}')
        env = {k: v for k, v in os.environ.items() if not k.startswith(('NEO98_', 'NEOXP_'))}
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   NEO98_SETTINGS_DIR=str(machine / 'settings'), NEO98_LOG_DIR=str(machine / 'logs'),
                   NEO98_HOST_INPUT='5:menu=quit', NEO98_HOST_DEADLINE='20')
        if classic:
            env['NEOXP_CLASSIC'] = '1'
        build(machine, env)
        # Bundled dylibs are relative to the executable in Contents/MacOS.
        # Keep it in place and give it only the cloned drive and settings.
        result = subprocess.run([host, '--machine', machine, '--offline', '--no-microphone',
                                 '--exe', r'C:\scmtest.exe'], cwd=machine, env=env,
                                capture_output=True, timeout=30)
        log = result.stdout.decode(errors='replace')
        report = machine / 'C/scmtest.bin'
        if (not report.is_file() or report.is_symlink() or report.stat().st_size != 32 or
                f'drive C: {machine}/C' not in log or 'FAULT BOX' in log or 'CRASHREPORT' in log):
            raise RuntimeError(f'No valid SCM guest report, native host exit code {result.returncode}')
        line, error, count, pages, active, themes, description, version = struct.unpack('<8I', report.read_bytes())
        if line:
            raise AssertionError(f'SCM guest check failed at line {line} with last error {error}')
        if standalone and version != 0x0a280105:
            raise AssertionError('Standalone GetVersion did not return XP build 2600')
        luna = 'neoXP visual style: Windows XP (Luna Blue)' in log
        if classic and luna or not luna and 'neoXP visual style: Classic' not in log:
            raise AssertionError('Unexpected native visual style')
        if (result.returncode or not count or not pages or active != int(luna) or
                themes != (4 if luna else 1)):
            raise AssertionError('Unexpected x86 service count or Themes state')
        style = 'Luna' if luna else 'Classic'
        print(f'PASS x86 service queries in {style}, {count} Win32 services, {pages} pages, '
              f'{active} active, Themes description present = {bool(description)}')
        return count


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP')
    parser.add_argument('--host', type=Path, default=ROOT / 'build/neoXP.app/Contents/MacOS/neoXP')
    args = parser.parse_args()
    os.umask(0o077)
    root, host = args.root.resolve(), args.host.resolve()
    if exercise(root, host) != exercise(root, host, classic=True):
        raise AssertionError('Theme selection changed the list of installed services')
