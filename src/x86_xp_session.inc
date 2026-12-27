// SPDX-License-Identifier: GPL-2.0-or-later
// XP's shell normally asks Winlogon for the set of shutdown operations.
// Standalone has one guest session and no suspend or hibernation provider.
// Use SHELL32's installed classic session dialog and strings. Only an OK
// with a supported selection can enter USER's guest end-session protocol.
    API_CASE("XPExitWindowsDialog") {
        const unsigned shell = FindModule("SHELL32.DLL");
        const unsigned proc = XpExplorerImport("NEOXP.EXPLORER","XPSessionDialog",0);
        if (shell == ModuleCapacity || !proc) return 0;
        const unsigned dialog = CreateDialog(modules[shell].handle,8226,a[0],proc,0,true);
        if (!dialog) return 0;
        const unsigned action = RunModal(dialog);
        if (action != 10 && action != 11) return 0;
        const unsigned request[] = {action == 11 ? 2u : 1u,0};
        return UserSessionApi("ExitWindowsEx",request);
    }
    API_CASE("XPSessionDialog") {
        const unsigned hwnd = a[0], message = a[1], id = a[2] & 0xffff;
        const unsigned choice = User::GetDlgItem(hwnd,8224);
        if (message == 0x10 || (message == 0x111 && id == 2)) {
            EndDialog(hwnd,0);
            return 1;
        }
        if (message != 0x110 && message != 0x111) return 0;
        if (message == 0x111 && id == 9) {
            MessageBox(hwnd,"Shut down closes this Windows XP session. Restart opens it again. "
                       "Both options leave the Mac running.","Shut Down Windows",0x40);
            return 1;
        }
        if (message == 0x111 && id == 1) {
            const unsigned selected = Send(choice,0x147,0,0); // CB_GETCURSEL
            if (selected < 2) EndDialog(hwnd,10+selected);
            return 1;
        }
        if (message == 0x111 && (id != 8224 || (a[2] >> 16) != 1)) return 0;
        const unsigned shell = FindModule("SHELL32.DLL");
        if (!choice || shell == ModuleCapacity) { EndDialog(hwnd,0); return 1; }
        const unsigned text = Allocate(512);
        auto load = [&](unsigned string) {
            const unsigned args[] = {modules[shell].handle,string,text,512};
            return text && Api("LoadStringA",args);
        };
        bool ok = true;
        if (message == 0x110) {
            for (unsigned i=0; i<2; ++i)
                ok = ok && load(8192+2*i) && Send(choice,0x143,0,text) == i; // CB_ADDSTRING
            if (ok) Send(choice,0x14e,0,0); // CB_SETCURSEL
        }
        const unsigned selected = Send(choice,0x147,0,0);
        if (ok && selected < 2 && load(8193+2*selected))
            Send(User::GetDlgItem(hwnd,8225),0x0c,0,text);
        if (text) Free(text);
        if (!ok) EndDialog(hwnd,0);
        return 1;
    }

    API_CASE("Shell_NotifyIconA")
    API_CASE("Shell_NotifyIconW") {
        const unsigned tray = User::FindWindow("Shell_TrayWnd",nullptr);
        if (!tray || !a[1] || !virtual_memory.Access(a[1],4,false)) return 0;
        const unsigned size = Read32(a[1]);
        auto read = [&](void *out,unsigned bytes) {
            return virtual_memory.Access(a[1],bytes,false) && Read(a[1],out,bytes);
        };
        auto wide = [&](unsigned ch) { return AnsiWide(ch); };
        XpNotify::Packet packet;
        const bool ok = API_IS(name,"Shell_NotifyIconW") ?
            XpNotify::Encode<unsigned short>(packet,a[0],size,read,wide) :
            XpNotify::Encode<unsigned char>(packet,a[0],size,read,wide);
        if (!ok) { last_error = 87; return 0; }
        const unsigned block = Allocate(12+sizeof packet);
        if (!block) return 0;
        const unsigned data[] = {1,sizeof packet,block+12};
        unsigned result = 0;
        if (Store(block,data,12) && Store(block+12,&packet,sizeof packet)) {
            bool completed = false;
            result = User::WindowProcess(tray) == process_id ? Send(tray,0x4a,packet.data.window,block) :
                SendCrossProcess(tray,0x4a,packet.data.window,block,4000,0,&completed);
        }
        Free(block);
        return result;
    }
