# XP desktop repair plan

The target is a usable Explorer session on Apple silicon with the installed 32-bit English XP Professional SP3 files. The ordinary neoXP icon must open `~/neoXP-standalone`, even with an old desktop profile present. The guest uses XP Explorer, System32 libraries, NT hives and the user's separate journal. macOS hosts the session and FEX translates the x86 programs. Keep automatic 9x media attachment, Windows Me files and the Setup VM out of this path.

## Starting point

Build `81b8298` passed the Mac checks for a cold launch, Luna, the startup sound, the two-column Start menu, selected shortcuts, folder activation, System and Display Properties, About Windows and `winver`. A subsequent interactive session stopped in XP SHELL32 after the About dialog closed and the desktop regained focus. A nonempty clipboard followed by a desktop right-click reproduced the same stop even without opening About.

Existing gaps include desktop items that cannot open, unsupported Start commands, a limited program launcher, missing thumbnails and incomplete file operations. The sections below define the work and the evidence required to close it. An unavailable-command notice can prevent a crash but does not count as a working command.

## 1. Desktop and context menus

Reproduce the Explorer stop after closing My Computer. Exercise blank space, each standard desktop icon and ordinary files using the mouse and keyboard. Trace the failing shell or COM call, implement its supported behavior and preserve focus when menus dismiss. Cover Refresh, Arrange Icons, New Folder, Properties, keyboard shortcuts and icon positions across restart. Inspect `x86_xp_boot.inc`, `x86_xp_taskband.inc` and the USER menu and notification paths.

**Pass when** repeated open, close, right-click, Escape and Properties cycles leave a responsive desktop. The test must verify the actual command result, no duplicate windows, and no exception or unimplemented call.

## 2. Explorer navigation and folder views

Exercise My Computer, C, My Documents, Pictures and Music. Follow folder shortcuts including Sample Pictures. Fix parent and child item identifiers, address entry, Back, Forward, Up, view changes, menu captions and folder refresh. Use XP's installed shell resources and image providers. Cover details and thumbnail views without unbounded callbacks.

**Pass when** folder navigation returns the expected paths and contents, shortcuts activate once, localized labels replace raw class IDs, thumbnails represent the source pictures, and closing the last folder leaves Explorer responsive.

## 3. Start, Run and program activation

Test both Start columns, shared and per-user Programs, pins, keyboard activation, recent items, Search, Help, Printers and Control Panel. Resolve shortcuts, document associations, quoted arguments and working directories through XP's shell. Handle a missing or unsupported application as a recoverable user-visible error. Check the existing special-place handlers and the process launch path before adding a new route.

**Pass when** each installed and supported target opens once with the correct arguments. Search returns real fixture files. Run handles success, an invalid command and retry. The menu dismisses, focus follows the target and an unsupported program cannot take down Explorer.

## 4. File operations and Recycle Bin

Use a disposable fixture tree in the XP drive. Exercise create, rename, copy, cut, paste, drag, drop, delete, undo, restore and empty. Implement shell file operations, clipboard formats, recycle metadata and shell change notifications where needed. Respect user cancellation, read-only media, name collisions and existing files. Keep destructive test cases confined to the fixture.

**Pass when** directory contents, file bytes, visible listings, recycle counts and restored paths agree after every operation and after relaunch. A canceled or failed operation must preserve the originals.

## 5. Control Panel, themes and desktop settings

Open installed applets from the Control Panel folder, Run and the desktop context menus. Verify XP identity and hardware information. Cover wallpaper selection and placement, Luna and Classic, fonts, DPI, screen size and the confirmation timer. Test the XP-only drive independently of any compatibility tests. Keep user settings in its journal.

**Pass when** Apply, OK, Cancel and timed rollback have the expected effect, input coordinates match the new desktop, and accepted changes survive a cold launch. No 9x system applet may appear.

## 6. Taskbar, notification area and session lifecycle

Check multiple task buttons, activation, minimize and restore, Alt+Tab, Show Desktop, tray icons, clock and taskbar menus. Exercise guest logoff, shutdown, restart, host quit, repeated launches and recovery after an application failure. Keep host power actions separate from guest controls. Honor a canceled close and preserve open documents.

**Pass when** one desktop owns one taskbar and the right buttons across launches, closing a child leaves the desktop usable, and guest controls affect only the guest. Verify journal persistence, shutdown sound selection and clean relaunch.

## 7. Integrated verification and release

Start sections 1–3 independently, then integrate shared shell, menu and launch changes before testing the remaining sections. Use separate worktrees and private APFS copies. Run the existing XP-only suites, focused regressions for sections 1–6 and a combined long session on the same profile. Include a fresh journal, an existing journal, stale compatibility settings, a missing XP profile and an unrelated mounted disc. Repeat at 1024×768 and a second supported size. Check taskbar and folder responsiveness after each transition. Track guest windows, handles and memory over repeated cycles.

**Pass when** the combined session and cold restart finish without guest stops, stale windows, repeated resource growth, altered source hives, unwanted media or legacy libraries. Verify the native binary, state layout, signed app and disk image. Preserve the previous bundle and user journal during replacement. Recheck the normal launch and About Windows on the installed build. Keep guest files, screenshots, raw reports, license details and local paths out of source control.

## Progress and scope

Run the following commands from the repository root on the Mac with a built app and a separate XP-only drive. The tests capture input and screenshots on an isolated display.

| Section | Verified behavior | Regression command |
| --- | --- | --- |
| 1 | Closing About and a folder with a nonempty clipboard leaves context menus responsive. XP saves icon positions across restart, F5 and Arrange by Name at 1024×768 and 1152×864. New Folder updates the desktop. The menu key, Shift+F10, Alt+Enter, My Documents, Recycle Bin and regular item Properties work. XP's shell worker watches real directory changes. | `build/analysis-venv/bin/python tools/test_neoxp_desktop_commands.py` |
| 2 | Back, Forward, Up, typed paths and the Folders tree reuse one cabinet. XP SP3's version 6 common controls render grouped Tiles with 48-pixel icons. File menu captions, Sample Pictures and Music links, Details, List, Icons and 18 color checks on JPEG, PNG and BMP thumbnails pass. F3 and the Search button open local file search inside the cabinet. The test opens a nested match in Notepad and excludes it after turning off subfolder search. | `build/analysis-venv/bin/python tools/test_neoxp_folders.py` and `build/analysis-venv/bin/python tools/test_neoxp_sidebar.py` |
| 3 | Pins, per-user and shared Programs, Start then R, Win+R, error recovery, quoted arguments, shortcut working folders, search results, text associations, Control Panel and Printers pass. XP saves text documents opened in Notepad in Recent Documents. The shortcut reopens the file once after a cold launch. Help reads local XP Tour topics. Full Help Center and print services are unavailable. | `build/analysis-venv/bin/python tools/test_neoxp_start.py` and `build/analysis-venv/bin/python tools/test_neoxp_standalone.py` |
| 4 | F2 rename, Copy, Cut and Paste, multi-selection and clearing a completed cut pass on a private pasteboard. Drag between the desktop and Explorer folders, Ctrl-copy, Escape, Delete, Shift+Delete, Undo, Restore, conflicting names and Empty are checked against file bytes, listings and the XP INFO2 index. Drops are limited to Explorer views in one process. A partially completed multi-file move has no automatic rollback. | `build/analysis-venv/bin/python tools/test_neoxp_files.py`, `build/analysis-venv/bin/python tools/test_neoxp_transfer.py` and `PYTHONPATH=tools python3 -m unittest tools/test_neoxp.py` |
| 5 | System Properties reports XP SP3, the guest x86 processor and memory. Control Panel, Run, Luna and Classic, all three Luna text sizes, 96 and 120 DPI, wallpaper placement, Cancel, the 15-second resolution rollback and input after a saved resize pass. On macOS, Luna uses the installed Tahoma, Trebuchet MS Bold and Franklin Gothic Medium faces. The host uses bitmap fallback for missing faces and some symbols. Network Connections reports that its service is unavailable. | `build/analysis-venv/bin/python tools/test_neoxp_settings.py` and `build/analysis-venv/bin/python tools/test_neoxp_display.py` |
| 6 | Task buttons, minimize, restore, the Alt+Tab chooser, Show Desktop, tray icon callbacks, clock and taskbar menus pass. Log Off, Restart and Turn Off affect the guest only. A canceled close or quit preserves an unsaved Notepad document. Session sounds respect the XP theme, explicit silence and No Sounds. A second launch reuses the active desktop. | `build/analysis-venv/bin/python tools/test_neoxp_launch.py` and `build/analysis-venv/bin/python tools/test_neoxp_session.py` |
| 7 | Repeated launches of Explorer folders, About, menus, Run, Calculator and a text document cover 220 window checks across two resolutions, including cold restarts. Check focus, process exits, resource counts, unmodified hives and C as the only mounted volume. A missing XP profile must stop startup. Use the optional disc check with a separate optical volume mounted on macOS. | `build/analysis-venv/bin/python tools/test_neoxp_integration.py` with optional `--require-host-disc` |

Two additional checks cover Explorer commands. `tools/test_neoxp_sidebar.py` saves a local folder to Favorites and verifies its target after a cold restart. `tools/test_neoxp_options.py` opens the installed General, View and File Types pages, then shows and hides file extensions across restarts. The History pane has no web navigation service. File Types editing and some advanced options remain unverified.

The native host does not boot an NT kernel. Commands that require missing operating system services remain open work.
