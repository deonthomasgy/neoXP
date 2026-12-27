#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Make Finder launchers for a private XP-only profile."""
import argparse
import os
from pathlib import Path
import plistlib
import shlex
import shutil
import subprocess
import tempfile


def guest_program(program):
    return ('WINDOWS/' if program == 'explorer.exe' else 'WINDOWS/system32/') + program


def launcher(app, machine, output, title, program):
    name = 'neoXP ' + title
    target = output / (name + '.app')
    if os.path.lexists(target):
        raise FileExistsError(f'Refusing to replace {target}')
    command = shlex.join(['/usr/bin/open', '-n', str(app), '--args', '--machine', str(machine),
                          '--exe', 'C:\\' + guest_program(program).replace('/', '\\')])
    script = 'do shell script "' + command.replace('\\', '\\\\').replace('"', '\\"') + '"'
    with tempfile.TemporaryDirectory(dir=output) as temp:
        bundle = Path(temp) / target.name
        subprocess.run(['/usr/bin/osacompile', '-o', bundle, '-e', script], check=True)
        contents = bundle / 'Contents'
        plist = contents / 'Info.plist'
        info = plistlib.loads(plist.read_bytes())
        info.update(CFBundleIdentifier='com.neoxp.standalone.' + program[:-4], CFBundleName=name,
                    CFBundleDisplayName=name, CFBundleIconFile='neoXP.icns', LSUIElement=True)
        plist.write_bytes(plistlib.dumps(info))
        shutil.copyfile(app / 'Contents/Resources/neoXP.icns', contents / 'Resources/neoXP.icns')
        subprocess.run(['/usr/bin/codesign', '--force', '--sign', '-', bundle], check=True)
        subprocess.run(['/usr/bin/codesign', '--verify', '--strict', bundle], check=True)
        bundle.rename(target)
    print(target)


def install(app, machine, output, *, desktop=False):
    if not (app / 'Contents/MacOS/neoXP').is_file() or (app / 'Contents/MacOS/qemu-system-i386').exists():
        raise ValueError('Choose a native neoXP.app')
    if not (machine / 'C/.neoxp-standalone').is_file() or (machine / 'Runtime').exists():
        raise ValueError('Choose a standalone profile from import_xp.py --xp-only')
    output.mkdir(mode=0o700, parents=True, exist_ok=True)
    programs = [('Standalone', 'explorer.exe')] if desktop else [('Notepad', 'notepad.exe'), ('Calculator', 'calc.exe')]
    for title, program in programs:
        if (machine / 'C' / guest_program(program)).is_file():
            launcher(app, machine, output, title, program)
        elif desktop:
            raise ValueError('The standalone drive is missing XP Explorer')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--app', type=Path, default=Path('/Applications/neoXP.app'))
    parser.add_argument('--root', type=Path, default=Path.home() / 'neoXP-standalone')
    parser.add_argument('--output', type=Path, default=Path.home() / 'Applications')
    parser.add_argument('--desktop', action='store_true',
                        help='Create only the neoXP Standalone desktop preview launcher')
    args = parser.parse_args()
    os.umask(0o077)
    try:
        install(args.app.resolve(), args.root.resolve(), args.output.resolve(), desktop=args.desktop)
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f'Could not create neoXP launchers. {exc}\n')
