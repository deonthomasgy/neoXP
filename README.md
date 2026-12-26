# neoXP

![neoXP app icon](docs/images/neoxp-icon.png)

Run Windows XP Professional SP3 on an Apple silicon Mac. The macOS app bundles QEMU and PC firmware. Supply your own bootable 32-bit installation CD image and product key.

## Install Windows XP

1. Create a folder named `neoXP` in your home folder.
2. Put the CD image at `~/neoXP/WindowsXP.iso`.
3. Open `neoXP.app`. On first launch it creates an 8 GiB sparse disk at `~/neoXP/WindowsXP.raw`. The virtual PC has 512 MiB of RAM, one x86 CPU and no network adapter.
4. Follow Windows Setup. On a new disk, select the unpartitioned space and use NTFS quick format. Leave the ISO in place through all restarts. When Setup restarts, let it boot from the hard disk.
5. Shut down from the Windows Start menu before backing up the disk or moving the ISO. Subsequent launches reuse the same virtual disk.

The Windows files, product key and virtual disk belong outside the repository. Keep a backup of the disk with Windows shut down.

## Build on macOS

Install Xcode Command Line Tools and Homebrew, then run the following commands in Terminal.

```sh
brew install llvm lld cmake ninja pkg-config sdl2 qemu
git clone https://github.com/deonthomasgy/neoXP.git
cd neoXP
PATH="$(brew --prefix llvm)/bin:$(brew --prefix lld)/bin:$PATH" python3 tools/mac_app.py app
open build/neoXP.app
```

The default build is signed locally. To use a custom QEMU build, set `NEOXP_QEMU` to its executable with Cocoa display support and `NEOXP_FIRMWARE` to its `pc-bios` directory. Use `python3 tools/mac_app.py dmg` for a disk image.

## Project history

neoXP is an independent fork of [NeoMe](https://github.com/deonthomasgy/neoMe), based on [Neo98](https://github.com/horvath456/neo98). Windows XP boots its NT kernel under QEMU on every launch. The Windows Me and Windows 98 profiles use the older folder-based runtime and keep their own data. See the [NeoMe guide](docs/NEOME.md) and [original architecture notes](ARCHITECTURE.md) for those profiles.

Distributed under the [GNU GPL version 2 or later](COPYING). See [third-party credits](THIRD_PARTY.md). Windows is a Microsoft trademark.
