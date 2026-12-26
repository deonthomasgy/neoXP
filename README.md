# neoXP

![neoXP app icon](docs/images/neoxp-icon.png)

neoXP opens an extracted Windows XP installation as drive C on Apple silicon. The macOS app translates x86 programs with the native host inherited from [NeoMe](https://github.com/deonthomasgy/neoMe). It starts offline and runs without a QEMU virtual machine, disk image or CD.

**Compatibility is partial.** The desktop uses Windows Me Explorer and XP's Bliss wallpaper. The host does not boot the NT kernel, load the XP registry or run XP Explorer. XP's original Explorer and registry hives stay in the imported folder. The host supports a subset of the Unicode calls used by XP programs, with text limited to the Windows ANSI code page.

The English XP Professional SP3 versions of Calculator, Minesweeper and 3D Pinball opened in testing. The importer creates desktop and Start menu shortcuts for these programs when present. XP Notepad currently fails to load.

## Build on macOS

Install the Xcode Command Line Tools and Homebrew. Run these commands from Terminal.

```sh
brew install llvm lld cmake ninja pkg-config sdl2
git clone https://github.com/deonthomasgy/neoXP.git
cd neoXP
export PATH="$(brew --prefix llvm)/bin:$(brew --prefix lld)/bin:$PATH"
python3 tools/mac_app.py app
```

The build creates a locally signed `build/neoXP.app`. Use `python3 tools/mac_app.py dmg` to package it. The normal app contains no QEMU executable, PC firmware, Microsoft files or product keys.

## Import once

Use your own installed 32-bit English XP Professional SP3 disk and your own [NeoMe installation](docs/NEOME.md). The importer expects a raw disk with one NTFS Windows installation. Shut down Windows before importing. Close NeoMe while copying its compatibility files.

```sh
python3 tools/import_xp.py --disk "$HOME/neoXP/WindowsXP.raw" --support "$HOME/NeoMe/C"
open build/neoXP.app
```

The importer mounts the disk read-only, checks the Windows files, copies the installation, then ejects the disk. It omits paging, hibernation, system restore data and the legacy IO.SYS and MSDOS.SYS entries. It refuses to replace an existing profile. To use a different machine folder, pass `--root FOLDER` to the importer and `--machine FOLDER` to the native executable.

| Path on the Mac | Contents |
| --- | --- |
| `~/neoXP/C` | Writable XP files and desktop shortcuts. The original Win16 `WINDOWS/system` folder is preserved as `WINDOWS/system.xp` to avoid a driver conflict. `WINDOWS/system32` keeps its original path. |
| `~/neoXP/Runtime` | A local copy of Me system libraries, fonts, base registry files, Explorer and START.EXE. The host reads this folder as a separate layer. |
| `~/neoXP/C.registry` | Independent compatibility registry journal, including Me class registrations. |
| `~/neoXP/WindowsXP.raw` | Original installation for recovery. Later changes to the desktop stay in the folder. |

Keep the entire profile private and outside the repository. Back up the folder with the app closed. The raw disk alone will not contain changes made after the import.

## Optional setup VM

If you need to install XP first, install a Cocoa-enabled QEMU build with `brew install qemu`. Put your bootable XP CD image at `~/neoXP/WindowsXP.iso`, then build and open the separate setup app.

```sh
python3 tools/mac_app.py setup-vm
open build/setup-vm/neoXP.app
```

Setup creates an 8 GiB sparse disk at `~/neoXP/WindowsXP.raw` and reuses it on subsequent launches. The virtual PC has 512 MiB of RAM and no network adapter. On a new disk choose the unpartitioned space and NTFS quick format. Supply your own product key. Leave the CD image in place through restarts and let Setup continue from the hard disk. After reaching the desktop, shut down from the Start menu and follow the import steps above.

For a custom QEMU build, set `NEOXP_QEMU` to the executable and `NEOXP_FIRMWARE` to its `pc-bios` directory.

## Project history

neoXP is an independent fork of [NeoMe](https://github.com/deonthomasgy/neoMe), based on [Neo98](https://github.com/horvath456/neo98). See the [original architecture notes](ARCHITECTURE.md) for the Windows 9x host.

Distributed under the [GNU GPL version 2 or later](COPYING). See [third-party credits](THIRD_PARTY.md). Windows is a Microsoft trademark.
