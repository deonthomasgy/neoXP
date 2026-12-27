# neoXP

![neoXP app icon](docs/images/neoxp-icon.png)

neoXP runs 32-bit Windows XP programs on Apple silicon. The host is a native ARM64 macOS app. FEX translates x86 instructions to ARM64 as programs run. The host implements a subset of Win32 and NT services in user space. It starts offline, without booting a PC, the XP kernel or its drivers. The native app runs without QEMU, an ISO or a mounted disk image.

Double-click **neoXP** to open the XP-only desktop in `~/neoXP-standalone`. The regular icon and the optional **neoXP Standalone** shortcut now open the same profile.

The [XP desktop repair plan](docs/XP-DESKTOP-PLAN.md) tracks remaining shell work and its acceptance tests.

| Launch | What opens | Required files |
| --- | --- | --- |
| Regular app | XP Explorer with Luna, Start, the taskbar, folder windows, System Properties and Display Properties | An extracted XP installation |
| Explicit XP-only `--machine` | Notepad, or the program named with `--exe` | The same extracted XP installation |
| Explicit compatibility `--machine` | The older desktop with XP Explorer and Me shell libraries | An extracted XP installation and a local Windows Me compatibility layer |

Both profiles have been tested with **32-bit English Windows XP Professional SP3**. Compatibility varies by program. The regular app requires a marked XP-only profile with the installed NT hives. It ignores saved compatibility machine paths and stops if the XP profile is missing or incomplete. The older drive, settings and registry journal stay separate.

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

## Start the XP desktop

Use a powered-off raw disk with one NTFS installation of XP. Close the setup VM before importing. With the disk at `~/neoXP/WindowsXP.raw`, run the following in the source directory. Skip the import if you already have an XP-only profile.

```sh
python3 tools/import_xp.py --xp-only
open build/neoXP.app
```

Install the built app in `/Applications` for regular use. If another XP application is already running, use `open -n /Applications/neoXP.app` to request Explorer in that same session.

## Standalone applications

```sh
open -n build/neoXP.app --args --machine "$HOME/neoXP-standalone"
open -n build/neoXP.app --args --machine "$HOME/neoXP-standalone" --exe 'C:\WINDOWS\system32\calc.exe'
```

The two `open` commands launch XP Notepad and Calculator. You can use them in either order. For a different disk or destination, supply `--disk FILE` and `--root FOLDER` to the importer and use the same folder with `--machine`. The applications share a writable C drive and a registry journal. The host reads XP's own code pages, system messages, resources and selected registry data. This profile has no `Runtime` folder and does not read NeoMe.

To launch from Finder, install the built app in `/Applications` and run the following once.

```sh
python3 tools/xp_shortcuts.py
open "$HOME/Applications"
```

Double-click **neoXP Notepad** or **neoXP Calculator**. These local launchers use `/Applications/neoXP.app` and the standalone profile. They continue to work when the host is replaced in place. Use `--app PATH` and `--root FOLDER` when creating launchers for a different setup.

Notepad supports opening, editing and saving small ANSI text files, Find and Replace, and the date and time command. Its underlying editor has a size and character-set limit. Unsupported files are protected from being overwritten. Printing and some common dialogs remain incomplete.

## Standalone desktop preview

Open **neoXP** in Applications. You can also create a separate Finder shortcut, for example to keep it beside the application shortcuts.

```sh
python3 tools/xp_shortcuts.py --desktop
open "$HOME/Applications/neoXP Standalone.app"
```

In Finder, press **Shift–Command–G**, enter `~/Applications`, then double-click **neoXP Standalone**. The shortcut starts the same host as this Terminal command.

```sh
open -n /Applications/neoXP.app --args --machine "$HOME/neoXP-standalone" --exe 'C:\WINDOWS\explorer.exe'
```

Explorer uses XP's own `shell32.dll`, `shlwapi.dll`, `browseui.dll`, `shdocvw.dll` and `msvcrt.dll` from System32. It loads XP SP3's version 6 common controls from WinSxS for grouped Tiles and other folder views. If the assembly is missing, Explorer uses XP's System32 controls with large icons in place of Tiles. The XP-only profile needs no Windows Me installation.

On a Mac, Luna uses the XP installation's Tahoma, Trebuchet MS Bold and Franklin Gothic Medium fonts, with Marlett for menu symbols. The host renders the required sizes in memory. Missing text faces fall back to the installed XP bitmap fonts.

- Choose **My Computer → Help → About Windows** or enter `winver` in **Start → Run**. XP's own shell displays the version and service pack. The license link appears as plain text.
- Open **My Computer → neoXP (C:)** to browse the extracted installation. Click **Folders** for the navigation tree. Use **Back**, **Forward** or **Up** to navigate in the same window.
- In **My Pictures**, double-click a JPEG, PNG, BMP or TIFF file to open Windows Picture and Fax Viewer. Use the arrow keys to move between images and **Alt+F4** to return to the same folder. TIFF annotation storage is unavailable.
- In **My Computer**, expand **System Tasks**, **Other Places** or **Details** in the blue pane on the left. Selecting a drive changes the details. In a writable folder, choose **Make a new folder** to create a directory.
- Select a file in a regular folder to reveal **Rename**, **Move**, **Copy** and **Delete** in **File and Folder Tasks**. Choose a destination in the XP folder tree to copy or move the file.
- If an older profile hides the blue pane, choose **Tools → Folder Options → General → Show common tasks in folders**. Close the **Folders** navigation tree if it is open. The setting persists. Explorer uses classic folders when the installed SP3 common controls, DUSER or MSIMG32 are missing.
- Press **Ctrl+I** in a folder and choose **Add** to save it to Favorites. The list refreshes automatically. Saved local shortcuts work across restarts. **Ctrl+H** opens the History pane. Browsing the web and recording web history are unavailable.
- Use **Tools → Folder Options → View** to show or hide extensions for known file types. Open folders and desktop labels refresh when XP saves the change.
- Click **Search** in Explorer or press **F3**. Enter a file name or a wildcard, set **Look in** to a folder on C and press **Enter**. Use **Customize** to exclude subfolders. Select a result and click **Open**. This local search is limited to the first 500 matches and skips hidden and system files.
- Drag a desktop file onto a folder to move it. Hold **Ctrl** to copy or press **Esc** to cancel. Open **Recycle Bin** to restore a deleted item. Emptying the bin removes its contents permanently.
- Open **Start → All Programs → Games → Minesweeper** or use the Calculator, Minesweeper and Notepad pins. XP's own shell merges shared and personal shortcuts and opens the installed links. The Pinball executable opens and closes, though full gameplay and audio are untested.
- Choose **Start → Run** and enter `calc`, `winmine`, `notepad`, `pinball`, `sysdm.cpl` or `desk.cpl`. XP handles command lookup and error messages. The host currently accepts a limited set of guest programs.
- Choose **Start → Search** to find a file by name or wildcard on C. Open a text file from the results in XP Notepad and reopen it from **My Recent Documents**. **Help and Support** opens the offline lessons from the installed Windows XP Tour.
- Open **Start → Control Panel** or **Printers and Faxes**. The printer folder opens without a running print spooler. Printing is unavailable.
- Choose **Add or remove programs** under **My Computer → System Tasks** or run `appwiz.cpl` to view the XP program list. The host reads up to 256 visible machine-wide entries. The imported list is read-only and may be empty. Installing, modifying, repairing and uninstalling programs are unsupported.
- Right-click **My Computer → Properties** to check the XP edition, service pack and virtual hardware.
- Right-click the desktop and select **Properties**. Use **Desktop** to change the wallpaper and its position, or **Appearance** to change Luna's font size. Use **Settings → Advanced** for DPI. Quit and reopen neoXP after a DPI change.
- Choose **Settings** in Display Properties to change resolution. Confirm the new size within 15 seconds to keep it. Otherwise XP restores the old size.
- In **Control Panel**, you can switch between Category View and Classic View. The **Appearance and Themes** links open the corresponding Themes, Desktop, Screen Saver or Settings tab.
- Use **Alt+Tab** to switch tasks. Press **Esc** while holding Alt to cancel. Double-click the tray clock or choose **Control Panel → Date and Time** to open the XP calendar.
- Use **Start → Turn Off Computer** for guest shutdown or restart. If Notepad asks to save a document, **Cancel** keeps the session open.

All Programs lists the installed shortcuts, including programs that cannot run yet. Run lets you correct a command after a failed launch. My Pictures supports JPEG, PNG and BMP thumbnails. Several Control Panel items, networking and some desktop commands remain incomplete. Save your work and quit neoXP with **Command–Q**.

The host reads the XP shell mapping from the SOFTWARE hive and the startup and shutdown sound selections from XP's local user hives. It supports WAV files in the guest's `Windows\Media` folder. Discs mounted by macOS stay outside the guest until you select **Machine → Mount ISO or folder as CD-ROM** or use `--cdrom`.

## Compatibility desktop

Use your own installed 32-bit English XP Professional SP3 disk and your own [NeoMe installation](docs/NEOME.md). The importer expects a raw disk with one NTFS Windows installation. Shut down Windows before importing. Close NeoMe while copying its compatibility files.

```sh
python3 tools/import_xp.py --disk "$HOME/neoXP/WindowsXP.raw" --support "$HOME/NeoMe/C"
open -n build/neoXP.app --args --machine "$HOME/neoXP"
```

Only this explicit profile uses Me for several shell libraries, the Background page and some controls. Its Help menu can identify the compatibility shell as Windows Me.

The importer mounts the disk read-only, checks the Windows files, copies the installation, then ejects the disk. It omits paging, hibernation, system restore data and the legacy IO.SYS and MSDOS.SYS entries. It refuses to replace an existing profile. To use a different machine folder, pass `--root FOLDER` to the importer and `--machine FOLDER` to the native executable.

| Path on the Mac | Contents |
| --- | --- |
| `~/neoXP/C` | Writable XP files and desktop shortcuts. The original Win16 `WINDOWS/system` folder is preserved as `WINDOWS/system.xp` to avoid a driver conflict. `WINDOWS/system32` keeps its original path. |
| `~/neoXP/Runtime` | A local copy of Me system libraries, fonts, base registry files and START.EXE. The host reads this folder as a separate layer. |
| `~/neoXP/C.registry` | Independent compatibility registry journal, including Me class registrations. |
| `~/neoXP/WindowsXP.raw` | Original installation for recovery. Later changes to the desktop stay in the folder. |

Keep the entire profile private and outside the repository. Back up the folder with the app closed. The raw disk alone will not contain changes made after the import.

Existing users can quit the desktop and run the following to restore missing launchers and update unmodified neoXP shortcuts. No reimport is required.

```sh
python3 tools/import_xp.py --repair
```

The host draws Luna Blue from the profile's installed `luna.msstyles`. Right-click **My Computer** and choose **Properties** for XP System Properties. Right-click the desktop and choose **Properties** to change the wallpaper or resolution. Changes persist in the profile. An explicit `--desktop WxH` overrides the stored resolution.

To change the visual style, open **Display Properties → Appearance → Windows and buttons**. Choose **Windows XP style** or **Windows Classic style**, click **Apply**, and restart neoXP. The preview supports the original English XP SP3 Luna Blue style at normal size. Set `NEOXP_CLASSIC=1` to test Classic or `NEOXP_CLASSIC_START=1` to keep Luna with the single-column menu.

## NT services and compatibility

The host reads selected settings from XP's SYSTEM and SOFTWARE hives, including the active control set, OS version and service configuration. It replays guest changes from a separate journal. The Service Control Manager supports local status and configuration queries, service enumeration and related read-only calls. The Themes provider reflects whether Luna is active. Other installed entries are reported as stopped. Service queries cannot start Windows binaries or control macOS services.

The translation engine, USER and GDI implementations and parts of the compatibility runtime come from the NeoMe and Neo98 projects. Some older 16-bit paths use Unicorn. An XP-only profile removes the dependency on installed Me files while retaining these parts of the host.

## Verification

The synthetic tests run without Windows files. From the checkout, use Python 3 and a C++17 compiler.

```sh
PYTHONPATH=tools python3 -m unittest tools.test_import_xp tools.test_neoxp tools.test_xp_scm
python3 tools/test_api_ids.py
```

After building the app, run all seven sections of the desktop plan on macOS. Each suite uses a private APFS copy of the XP-only profile and a dummy display. Use a Python environment with Pillow and the LLVM tools on PATH. Run the first command for a full check. The other two commands list the suites or select just desktop and display checks.

```sh
python3 tools/check_xp_desktop.py --jobs 4
python3 tools/check_xp_desktop.py --list
python3 tools/check_xp_desktop.py --section 1 --section 5
```

The following separate checks use the optional compatibility profile.

```sh
python3 tools/test_neoxp_apps.py
python3 tools/test_neoxp_sc.py
python3 tools/test_xp_scm_host.py
python3 tools/test_neoxp_explorer.py
python3 tools/test_neoxp_desktop.py
python3 tools/test_neoxp_resolution.py
python3 tools/test_neoxp_style.py
```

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
