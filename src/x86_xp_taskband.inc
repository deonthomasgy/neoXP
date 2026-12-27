// SPDX-License-Identifier: GPL-2.0-or-later
// Only the XP Explorer image reaches this switch. Its task band owns
// one v6 toolbar in an MSTaskSwWClass. Other toolbars, including those
// in folder windows, keep their normal comctl32 message handling.
    API_CASE("XPStartNotify") {
        char host[64] = {};
        User::GetClassName(a[0], host, sizeof host);
        auto unsupported = [&]() {
            // Keep an unavailable namespace command out of the partial XP
            // shell-extension path. Other desktop operations stay live.
            const unsigned title = String("neoXP Standalone");
            const unsigned text = String("This command is unavailable in the standalone preview. "
                                         "Open neoXP directly to use the compatibility desktop.");
            const unsigned args[] = {a[0],text,title,0x10040};
            if (title && text) MessageBoxApi("MessageBoxA",args);
            if (title) Free(title);
            if (text) Free(text);
            return 1u;
        };
        if (XpRuntime::standalone && !strcmp(host,"SHELLDLL_DefView") &&
            XpLuna::Class(User::Parent(a[0]),"Progman")) {
            unsigned notify[4] = {};
            auto read = [&](unsigned p, void *out, unsigned size) {
                return virtual_memory.Access(p,size,false) && Read(p,out,size);
            };
            if (!a[3] || !read(a[3],notify,12) || User::Parent(notify[0]) != a[0] ||
                !XpLuna::Class(notify[0],"SysListView32")) return 0;
            // Both NM_DBLCLK and NM_RETURN precede LVN_ITEMACTIVATE.
            // Resolve its actual item once, regardless of the input method.
            const int code = int(notify[2]);
            if (code == -3 || code == -4) return 1;
            if (code != -114 || !read(a[3]+12,notify+3,4) || notify[3] == ~0u) return 0;
            unsigned item[16] = {4,notify[3]}; // LVIF_PARAM
            const unsigned mem = Allocate(sizeof item);
            if (!mem) return unsupported();
            const bool ok = Store(mem,item,sizeof item) && Send(notify[0],0x104b,0,mem) && // LVM_GETITEMW
                            Read(mem,item,sizeof item);
            const unsigned folder = ok ? XpShell::DesktopFolder(item[8],read) : 0;
            // Resolve My Documents through the XP shell's profile. Invoking
            // the virtual desktop item directly needs the missing extension
            // broker, while its canonical PIDL uses the normal Folder verb.
            const unsigned shell = FindModule("SHELL32.DLL");
            const unsigned special = ModuleProcedure(shell,"SHGetSpecialFolderLocation",0);
            const unsigned release = ModuleProcedure(shell,nullptr,155); // ILFree
            const unsigned open = ModuleProcedure(shell,"ShellExecuteExW",0);
            const unsigned get[] = {a[0],folder,mem};
            bool shown = false;
            if (folder && special && release && open && !Call(special,get,3)) {
                const unsigned pidl = Read32(mem);
                // SHELLEXECUTEINFOW, SEE_MASK_INVOKEIDLIST | SEE_MASK_FLAG_NO_UI
                const unsigned info[15] = {60,0x40c,a[0],0,0,0,0,1,0,pidl};
                shown = pidl && Store(mem,info,sizeof info) && Call(open,&mem,1);
                if (pidl) Call(release,&pidl,1);
            }
            Free(mem);
            return shown ? 1 : unsupported();
        }
        if (!XpLuna::enabled) return 0;
        if (!strcmp(host,"MSTaskSwWClass")) {
            // XP gives each toolbar button I_IMAGENONE and supplies the
            // target HWND at the start of its custom-draw item data. The
            // older toolbar reserves an icon slot but never draws the icon.
            // Keep normal notification routing and use only this paint's DC.
            unsigned draw[12], target = 0;
            if (a[3] && virtual_memory.Access(a[3],sizeof draw,false) && Read(a[3],draw,sizeof draw) &&
                draw[2] == 0xfffffff4 && draw[3] == 0x10001 && // NM_CUSTOMDRAW, CDDS_ITEMPREPAINT
                draw[4] && User::Parent(draw[0]) == a[0] && User::WindowFromDC(draw[4]) == draw[0] &&
                draw[11] && virtual_memory.Access(draw[11],4,false) && Read(draw[11],&target,4) &&
                User::IsWindow(target))
                XpLuna::tasks.Prepare(draw[0],draw[4],int(draw[5]),target);
            return 0;
        }
        // The 9x shell has no context-menu COM servers for XP's namespace
        // commands. Route a real list activation to the shell implementation.
        if (!XpLuna::start_panel || strcmp(host, "DesktopSFTBarHost")) return 0;
        unsigned hdr[4] = {};
        if (!a[3] || !virtual_memory.Access(a[3], 12, false) || !Read(a[3], hdr, 12)) return 0;
        const int code = int(hdr[2]);
        if (code != -2 && code != -4 && code != -114) return 0; // NM_CLICK, NM_RETURN, LVN_ITEMACTIVATE
        if (User::Parent(hdr[0]) != a[0]) return 0;
        User::GetClassName(hdr[0], host, sizeof host);
        if (strcmp(host, "SysListView32")) return 0;
        if (code == -4) {
            const unsigned focus[] = {hdr[0], 0x100c, ~0u, 1}; // LVM_GETNEXTITEM, LVNI_FOCUSED
            hdr[3] = Api("SendMessageA", focus);
        } else if (!virtual_memory.Access(a[3], sizeof hdr, false) || !Read(a[3]+12, &hdr[3], 4)) return 0;
        if (hdr[3] >= 64) return 0;
        unsigned item[16] = {4, hdr[3]}; // LVIF_PARAM
        const unsigned mem = Allocate(sizeof item);
        if (!mem) return 0;
        const unsigned get[] = {hdr[0], 0x104b, 0, mem}; // LVM_GETITEMW
        const bool ok = Store(mem, item, sizeof item) && Api("SendMessageA", get) && Read(mem, item, sizeof item);
        Free(mem);
        if (!ok) return 0;
        // XP-only Explorer has no in-process shell-extension broker. Match
        // its list entry to the PIDL issued by IPinnedList, then launch
        // the local XP program once this notification has unwound.
        if (const auto *pin = startLink(item[8])) {
            RequestOpen(pin->program);
            return 1;
        }
        const auto place = startPlace(item[8]);
        const auto command = place.command;
        if (command == XpStart::Action::Folder) return 0; // Explorer's own namespace handler
        if (XpRuntime::standalone && place.icon && command != XpStart::Action::Run)
            return unsupported();
        if (command == XpStart::Action::None) return 0;
        const unsigned tray = User::FindWindow("Shell_TrayWnd", nullptr);
        if (!tray || User::WindowProcess(tray) != process_id) return 0;
        if (command == XpStart::Action::Run)
            return User::PostMessage(tray, 0x111, 0x191, 0); // The classic shell's Run command.
        const unsigned shell = FindModule("SHELL32.DLL");
        if (command == XpStart::Action::Search) {
            const unsigned find = ModuleProcedure(shell, nullptr, 90); // SHFindFiles
            const unsigned query[] = {0, 0};
            return find && Call(find, query, 2);
        }
        // HelpCtr.exe relies on unavailable NT services. Open XP's local
        // Windows Help collection with the registered HTML Help viewer.
        const unsigned open = ModuleProcedure(shell, "ShellExecuteA", 0);
        const unsigned file = String("C:\\WINDOWS\\Help\\windows.chm");
        const unsigned args[] = {tray, 0, file, 0, 0, 1};
        const bool shown = open && file && Call(open, args, 6) > 32;
        if (file) Free(file);
        return shown;
    }
    API_CASE("InternalGetWindowText") {
        // Read the caption directly. An inter-thread WM_GETTEXT would
        // block the taskbar whenever an application stops pumping messages.
        if (!a[1] || !a[2] || !User::IsWindow(a[0])) return 0;
        char caption[User::TitleCapacity] = {};
        User::CaptionText(a[0], caption, sizeof caption);
        unsigned short text[User::TitleCapacity];
        unsigned length = 0;
        while (length + 1 < a[2] && length + 1 < User::TitleCapacity && caption[length]) {
            text[length] = AnsiWide(static_cast<unsigned char>(caption[length]));
            ++length;
        }
        text[length] = 0;
        return Store(a[1], text, (length + 1) * 2) ? length : 0;
    }
    API_CASE("SendMessageW") {
        constexpr unsigned set_redraw = 11, insert = 0x443, get_metrics = 0x465, set_metrics = 0x466;
        if ((a[1] == 0x108e && a[2] == 4) || (a[1] == 0x1003 && !a[2] && a[3])) {
            char klass[64] = {};
            User::GetClassName(User::Parent(a[0]), klass, sizeof klass);
            if (!strcmp(klass, "DesktopSFTBarHost")) {
                // The older list view has no LV_VIEW_TILE. A one-column
                // report with the same image list keeps natural hit testing
                // and sends the panel's normal item notifications.
                if (a[1] == 0x1003) {
                    const unsigned small[] = {a[0], a[1], 1, a[3]};
                    Api("SendMessageA", small);
                } else {
                    unsigned style[] = {a[0], unsigned(-16), 0};
                    style[2] = (Api("GetWindowLongA", style) & ~3u) | 0x4001;
                    Api("SetWindowLongA", style);
                    Gdi::RECT client = {};
                    if (User::GetClientRect(a[0], &client) && client.right > 0) {
                        const unsigned width[] = {a[0], 0x101e, 0, unsigned(client.right)};
                        Api("SendMessageA", width);
                    }
                    return 1;
                }
            }
        }
        if (XpLuna::start_panel && a[1] == 0x104d && a[3]) { // LVM_INSERTITEMW
            // The XP places list asks for IExtractIconW. A 9x shell folder
            // supplies only the ANSI interface, so every entry would use a
            // generic folder. Restore the icon on this private list only.
            char host[64] = {};
            User::GetClassName(User::Parent(a[0]), host, sizeof host);
            unsigned item[9] = {};
            if (!strcmp(host, "DesktopSFTBarHost") && Read(a[3], item, sizeof item) &&
                (item[0] & 6) == 6 && item[7] < 256) {
                // All the pinned .lnk files initially share the generic
                // document slot. Append the verified program's icon once
                // per image list, leaving that shared slot untouched.
                if (!item[7] && !(item[0] & ~7u)) {
                    if (const auto *pin = startLink(item[8])) {
                        const unsigned get[] = {a[0], 0x1002, 0, 0};
                        const unsigned list = Api("SendMessageA", get);
                        auto &state = xp_explorer_objects;
                        if (list != state.pin_list) {
                            state.pin_list = list;
                            memset(state.pin_images, 0, sizeof state.pin_images);
                        }
                        unsigned &index = state.pin_images[pin - XpShortcut::Installed];
                        if (!index && list) {
                            const unsigned replace = ModuleProcedure(FindModule("COMCTL32.DLL"), "ImageList_ReplaceIcon", 0);
                            unsigned icon = 0, small = 0;
                            if (replace) ShellExtractIconPair(pin->program, 0, 24, 24, 0, icon, small);
                            if (icon) {
                                const unsigned add[] = {list, ~0u, icon};
                                const unsigned image = Call(replace, add, 3);
                                if (image != ~0u) index = image;
                                ImageApi("DestroyIcon", &icon);
                            }
                            if (small) ImageApi("DestroyIcon", &small);
                        }
                        if (index) {
                            item[7] = index;
                            const unsigned copy = Allocate(64);
                            unsigned value = 0, args[16] = {a[0], a[1], a[2], copy};
                            const bool inserted = copy && Store(copy, item, sizeof item) &&
                                XpUnicodeApi(name, args, value);
                            if (copy) Free(copy);
                            if (inserted) return value;
                        }
                    }
                }
                const auto place = startPlace(item[8]);
                const char *file = place.module;
                const unsigned id = place.icon;
                if (id) {
                    const unsigned get[] = {a[0], 0x1002, 0, 0}; // LVM_GETIMAGELIST
                    const unsigned list = Api("SendMessageA", get);
                    const unsigned replace = ModuleProcedure(FindModule("COMCTL32.DLL"), "ImageList_ReplaceIcon", 0);
                    if (list && replace) {
                        // Use group icons from the installed XP files as
                        // resources only. Never execute the NT DLLs here.
                        const unsigned module = file ? LoadDatafileModule(file) : modules[0].handle;
                        const unsigned load[] = {module, id, 1, 24, 24, 0};
                        const unsigned icon = module ? ImageApi("LoadImageA", load) : 0;
                        if (file && module) FreeDatafileModule(module);
                        if (icon) {
                            const unsigned args[] = {list, item[7], icon};
                            Call(replace, args, 3);
                            ImageApi("DestroyIcon", &icon);
                        }
                    }
                }
            }
        }
        const unsigned message = a[1];
        bool taskInsert = false;
        if (message == get_metrics || message == set_metrics || message == insert || message == set_redraw) {
            const unsigned parent = User::Parent(a[0]);
            char band[64] = {}, toolbar[64] = {};
            User::GetClassName(parent, band, sizeof band);
            User::GetClassName(a[0], toolbar, sizeof toolbar);
            if (!strcmp(band, "MSTaskSwWClass") && !strcmp(toolbar, "ToolbarWindow32")) {
                // The older toolbar uses DefWindowProc for WM_SETREDRAW.
                // That removes WS_VISIBLE, unlike the XP task band's batching
                // of multiple button updates. Its final paint can be coalesced
                // by USER without ever making the toolbar unclickable.
                if (message == set_redraw) {
                    if (a[2]) User::InvalidateRect(a[0], nullptr, false);
                    return 0;
                }
                // The compatibility rebar positions the band itself. Supply
                // the missing child layout on the next metrics or insert call.
                Gdi::RECT button = {}, client = {};
                if (User::GetWindowRect(a[0], &button) && User::GetClientRect(parent, &client) &&
                    client.right > 0 && client.bottom > 0 &&
                    (button.right - button.left != client.right || button.bottom - button.top != client.bottom)) {
                    const unsigned move[] = {a[0], 0, 0, 0, unsigned(client.right), unsigned(client.bottom), 0x14};
                    Api("SetWindowPos", move);
                }
                taskInsert = message == insert;
                if (message == get_metrics || message == set_metrics) {
                    unsigned metrics[8];
                    if (!a[3] || !Read(a[3], metrics, sizeof metrics) || metrics[0] != sizeof metrics) return 0;
                    if (xp_task_metrics.toolbar != a[0]) {
                        xp_task_metrics = {};
                        xp_task_metrics.toolbar = a[0];
                    }
                    // TBMETRICS has three masked pairs of pixel dimensions:
                    // padding, bar padding, and inter-button spacing.
                    for (unsigned i = 0; i < 6; ++i) {
                        if (!(metrics[1] & (1u << (i / 2)))) continue;
                        if (message == set_metrics) xp_task_metrics.values[i] = metrics[i + 2];
                        else metrics[i + 2] = xp_task_metrics.values[i];
                    }
                    if (message == get_metrics) Store(a[3], metrics, sizeof metrics);
                    return 0;
                }
            }
        }
        unsigned value = 0;
        if (XpUnicodeApi(name, a, value)) {
            // The foreground change can arrive before the task button exists.
            // Refresh the active state after a successful TB_INSERTBUTTONW so
            // the first click on an active program minimizes it immediately.
            if (taskInsert && value && shell_state.taskman && shell_state.message) {
                const unsigned active = User::ForegroundActiveWindow();
                if (active && !(User::Style(active) & 0x20000000u))
                    User::PostMessage(shell_state.taskman, shell_state.message, 4, active);
            }
            return value;
        }
        last_error = 120;
        return 0;
    }
