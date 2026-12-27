// SPDX-License-Identifier: GPL-2.0-or-later
// Only the XP Explorer image reaches this switch. Its task band owns
// one v6 toolbar in an MSTaskSwWClass. Other toolbars, including those
// in folder windows, keep their normal comctl32 message handling.
#include "x86_xp_desktop.inc"
    API_CASE("XPStartNotify") {
        char host[64] = {};
        User::GetClassName(a[0], host, sizeof host);
        auto unsupported = [&]() {
            // Keep an unavailable namespace command out of the partial XP
            // shell-extension path. Other desktop operations stay live.
            const unsigned title = String("neoXP Standalone");
            const unsigned text = String("This command is unavailable in the standalone preview.");
            const unsigned args[] = {a[0],text,title,0x10040};
            if (title && text) MessageBoxApi("MessageBoxA",args);
            if (title) Free(title);
            if (text) Free(text);
            return 1u;
        };
        if (XpRuntime::standalone && !strcmp(host,"SHELLDLL_DefView")) {
            const unsigned frame = User::Parent(a[0]);
            const bool desktop = XpLuna::Class(frame,"Progman");
            const bool cabinet = XpLuna::Class(frame,"CabinetWClass");
            if (!desktop && !cabinet && !XpLuna::Class(frame,"ExploreWClass")) return 0;
            unsigned notify[4] = {};
            auto read = [&](unsigned p, void *out, unsigned size) {
                return virtual_memory.Access(p,size,false) && Read(p,out,size);
            };
            if (!a[3] || !read(a[3],notify,12) || XpLuna::ListDefView(notify[0]) != a[0]) return 0;
            const int code = int(notify[2]);
            if (code == -109 || code == -111) // LVN_BEGINDRAG or LVN_BEGINRDRAG
                return XpExplorerApi("XPDesktopDrag",a);
            if (code == -155) { // LVN_KEYDOWN
                unsigned short key = 0;
                if (!read(a[3]+12,&key,sizeof key) || key != 0x5d) return 0;
                // Route VK_APPS through the same keyboard WM_CONTEXTMENU as
                // Shift+F10. DefView chooses the selection or the background.
                return User::PostMessage(notify[0],0x7b,notify[0],~0u);
            }
            if (!desktop) return cabinet ? XpExplorerApi("XpFolderNotify",a) : 0;
            // Both NM_DBLCLK and NM_RETURN precede LVN_ITEMACTIVATE.
            // Resolve its actual item once, regardless of the input method.
            if (code == -3 || code == -4) return 1;
            if (code != -114 || !read(a[3]+12,notify+3,4) || notify[3] == ~0u) return 0;
            unsigned item[16] = {4,notify[3]}; // LVIF_PARAM
            const unsigned mem = Allocate(sizeof item + 520);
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
            if (folder==10 || folder==18) {
                // The /idlist launch loses virtual desktop children. Ask
                // Explorer to bind the installed namespace by parsing name.
                const unsigned run = ModuleProcedure(shell,"ShellExecuteA",0);
                const unsigned file = String("C:\\WINDOWS\\explorer.exe");
                const unsigned target = String(folder==10 ? "::{645FF040-5081-101B-9F08-00AA002F954E}" :
                                                           "::{208D2C60-3AEA-1069-A2D7-08002B30309D}");
                const unsigned args[] = {a[0],0,file,target,0,1};
                shown = run && file && target && Call(run,args,6)>32;
                if (file) Free(file);
                if (target) Free(target);
            } else if (ok && open && XpShell::DesktopFile(item[8],read)) {
                const unsigned path = ModuleProcedure(shell,"SHGetPathFromIDListW",0);
                const unsigned resolve[] = {item[8],mem+unsigned(sizeof item)};
                const unsigned info[15] = {60,0x400,a[0],0,mem+unsigned(sizeof item),0,0,1};
                shown = path && Call(path,resolve,2) && Store(mem,info,sizeof info) && Call(open,&mem,1);
            } else if ((folder == 5 || folder == 17) && special && release && open && !Call(special,get,3)) {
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
            // target HWND at the start of its custom-draw item data.
            unsigned draw[12], target = 0;
            if (!a[3] || !virtual_memory.Access(a[3],sizeof draw,false) || !Read(a[3],draw,sizeof draw) ||
                draw[2] != 0xfffffff4 || !draw[4] || User::Parent(draw[0]) != a[0] ||
                !XpLuna::Class(draw[0],"ToolbarWindow32")) return 0; // NM_CUSTOMDRAW
            const unsigned owner = User::WindowFromDC(draw[4]);
            const bool buffered = !owner && XpRuntime::standalone && Gdi::GetObjectType(draw[4]) == 10 &&
                                  FindModule(XpDisplay::controls) != ModuleCapacity; // OBJ_MEMDC
            if (buffered && draw[3] == 1) { // CDDS_PREPAINT
                // A v6 repaint can remove the last task without a FillRect
                // on the toolbar. Forget the covered portion of the band.
                Gdi::RECT clip{};
                if (Gdi::GetClipBox(draw[4],&clip) > 1)
                    XpLuna::tasks.Erase(draw[0],clip.left,clip.right);
            } else if ((owner == draw[0] || buffered) && draw[3] == 0x10001 && // CDDS_ITEMPREPAINT
                draw[11] && virtual_memory.Access(draw[11],4,false) && Read(draw[11],&target,4) &&
                User::IsWindow(target))
                XpLuna::tasks.Prepare(draw[0],draw[4],int(draw[5]),target,buffered);
            return 0;
        }
        // The 9x shell has no context-menu COM servers for XP's namespace
        // commands. Route a real list activation to the shell implementation.
        if (!XpLuna::start_panel || strcmp(host, "DesktopSFTBarHost")) return 0;
        unsigned hdr[4] = {};
        if (!a[3] || !virtual_memory.Access(a[3], 12, false) || !Read(a[3], hdr, 12)) return 0;
        const int code = int(hdr[2]);
        // An accelerator runs a second pass through XP's DV2 host once
        // Explorer has matched the mnemonic and focused its list item.
        // Use that selection, leaving character matching to Explorer.
        const bool accelerator = XpRuntime::standalone && code == 207 &&
            hdr[0] == User::Parent(a[0]) && XpLuna::Class(hdr[0],"DV2ControlHost") &&
            virtual_memory.Access(a[3],32,false) && (Read32(a[3]+28) & 0xffff) == 0x406;
        if (accelerator) hdr[0] = User::GetFocus();
        // NM_CLICK, NM_RETURN or LVN_ITEMACTIVATE
        else if (code != -2 && code != -4 && code != -114) return 0;
        if (User::Parent(hdr[0]) != a[0]) return 0;
        User::GetClassName(hdr[0], host, sizeof host);
        if (strcmp(host, "SysListView32")) return 0;
        if (code == -4 || accelerator) {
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
        // Pinned programs use the shell's own .lnk context-menu handler.
        // Only the special places below need help with activation.
        const auto place = startPlace(item[8]);
        const auto command = place.command;
        if (command == XpStart::Action::Folder) return 0; // Explorer's own namespace handler
        if (command == XpStart::Action::None) return 0;
        if (command == XpStart::Action::ControlPanel || command == XpStart::Action::Printers) {
            if (!XpRuntime::standalone) return 0;
            // The /idlist shared block loses virtual children of Computer.
            // Use the parsing names understood by the installed Explorer,
            // as XP's control.exe does for its bare command.
            const unsigned open = ModuleProcedure(FindModule("SHELL32.DLL"),"ShellExecuteA",0);
            const unsigned file = String("C:\\WINDOWS\\explorer.exe");
            constexpr char panel[] = "::{20D04FE0-3AEA-1069-A2D8-08002B30309D}\\::{21EC2020-3AEA-1069-A2DD-08002B30309D}";
            const std::string path = command == XpStart::Action::ControlPanel ? panel :
                std::string(panel) + "\\::{2227A280-3AEA-1069-A2DE-08002B30309D}";
            const unsigned target = String(path.c_str());
            const unsigned args[] = {0,0,file,target,0,1};
            const bool shown = open && file && target && Call(open,args,6)>32;
            if (file) Free(file);
            if (target) Free(target);
            return shown ? 1 : unsupported();
        }
        const unsigned tray = User::FindWindow("Shell_TrayWnd", nullptr);
        if (!tray || User::WindowProcess(tray) != process_id) return 0;
        if (command == XpStart::Action::Run)
            return User::PostMessage(tray, 0x111, 0x191, 0); // The classic shell's Run command.
        if (XpRuntime::standalone) {
            const unsigned worker = XpExplorerImport("NEOXP.EXPLORER","XPStartWorker",0);
            const unsigned request[] = {0,0,worker,unsigned(command),0,0};
            const unsigned thread = worker ? CreateThread(request) : 0;
            if (!thread) return unsupported();
            ThreadApi("CloseHandle",&thread);
            return 1;
        }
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
        // XP's v6 tiles paint the Luna panel through the transparent
        // rows and own the item spacing, group separators and hover.
        if (((a[1] == 0x108e && a[2] == 4) || (a[1] == 0x1003 && !a[2] && a[3])) &&
            (!XpRuntime::standalone || !XpLuna::start_panel || FindModule(XpDisplay::controls) == ModuleCapacity)) {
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
            // The guest can return the same folder icon for Recent,
            // Pictures and Music. Restore the XP namespace resources in
            // this private list only. Pinned programs use Shell Link.
            char host[64] = {};
            User::GetClassName(User::Parent(a[0]), host, sizeof host);
            unsigned item[9] = {};
            if (!strcmp(host, "DesktopSFTBarHost") && Read(a[3], item, sizeof item) &&
                (item[0] & 6) == 6 && item[7] < 256) {
                const auto place = startPlace(item[8]);
                const char *file = place.module;
                const unsigned id = place.icon;
                if (id) {
                    const unsigned get[] = {a[0], 0x1002, 0, 0}; // LVM_GETIMAGELIST
                    const unsigned list = Api("SendMessageA", get);
                    const auto controls = FindModule("COMCTL32.DLL");
                    const unsigned replace = ModuleProcedure(controls,"ImageList_ReplaceIcon",0);
                    const unsigned size = ModuleProcedure(controls,"ImageList_GetIconSize",0);
                    const unsigned dimensions = list && replace && size ? Allocate(8) : 0;
                    if (dimensions) {
                        const unsigned query[] = {list,dimensions,dimensions+4};
                        const bool measured = Call(size,query,3);
                        const unsigned width = measured ? Read32(dimensions) : 0;
                        const unsigned height = measured ? Read32(dimensions+4) : 0;
                        Free(dimensions);
                        // Use group icons from the installed XP files as
                        // resources only. Never execute the NT DLLs here.
                        const bool valid = width && width <= 64 && height && height <= 64;
                        const unsigned module = !valid ? 0 : file ? LoadDatafileModule(file) : modules[0].handle;
                        const unsigned load[] = {module,id,1,width,height,0};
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
