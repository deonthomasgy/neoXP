// SPDX-License-Identifier: GPL-2.0-or-later
// A separate guest thread pumps each independent window. The Start panel
// must finish its list notification and release capture before it opens.
    API_CASE("XPStartWorker") {
        const bool help = a[0] == unsigned(XpStart::Action::Help);
        const char *title = help ? XpStart::HelpTitle : XpStart::SearchTitle;
        if (const unsigned hwnd = User::FindWindow("#32770",title)) {
            if (User::WindowProcess(hwnd) == process_id) {
                if (User::Style(hwnd) & 0x20000000) ShowWindow(hwnd,9);
                SetForegroundApi(hwnd);
                return 0;
            }
        }
        const auto proc = XpExplorerImport("NEOXP.EXPLORER",help ? "XPHelpDialog" : "XPSearchDialog",0);
        const unsigned context = help ? 0 : Allocate(sizeof(XpStart::Search));
        const unsigned init[16] = {0,2};
        const bool com = XpExplorerApi("CoInitializeEx",init) <= 1;
        unsigned dialog = 0;
        if (proc && (help || context)) {
            auto data = XpStart::DialogTemplate(help);
            dialog = CreateDialogTemplate(data.data(),unsigned(data.size()),0,proc,context,true);
        }
        if (dialog) RunModal(dialog,false);
        else MessageBox(0,"Windows could not open this window.",title,0x10);
        if (com) XpExplorerApi("CoUninitialize",init);
        if (context) Free(context);
        return 0;
    }
    API_CASE("XPHelpDialog")
    API_CASE("XPSearchDialog") {
        const unsigned hwnd = a[0], message = a[1], id = a[2]&0xffff, event = a[2]>>16;
        if (message == 0x10 || (message == 0x111 && id == XpStart::CloseButton)) {
            EndDialog(hwnd,0);
            return 1;
        }
        constexpr unsigned resume = 0x8000+17; // continue a bounded walk
        if (message != 0x110 && message != 0x111 && message != resume) return 0;
        const unsigned list = User::GetDlgItem(hwnd,XpStart::List);
        const unsigned status = User::GetDlgItem(hwnd,XpStart::Status);
        const auto add = [&](const char *name) {
            const unsigned p = String(name);
            if (!p) return ~0u;
            const unsigned row = Send(list,0x180,0,p); // LB_ADDSTRING
            Free(p);
            return row;
        };
        const auto set = [&](unsigned control, const char *text) {
            const unsigned p = String(text);
            if (p) {
                Send(control,0xc,0,p);
                Free(p);
            }
        };
        if (API_IS(name,"XPHelpDialog")) {
            XpStart::Topic page;
            if (message == 0x110) {
                for (unsigned i=0; i<XpStart::Topic::Count; ++i) {
                    if (!page.Read(files,i)) continue;
                    const auto row = add(page.title.c_str());
                    if (row < XpStart::Topic::Count) Send(list,0x19a,row,i); // LB_SETITEMDATA
                }
                if (Send(list,0x186,0,0) == ~0u) {
                    set(status,"Windows XP Tour files were not found on this drive.");
                    return 1;
                }
            } else if (message != 0x111 || id != XpStart::List || event != 1) return 0;
            const auto row = Send(list,0x188,0,0);
            const auto topic = Send(list,0x199,row,0); // LB_GETITEMDATA
            if (page.Read(files,topic)) {
                set(status,page.title.c_str());
                set(User::GetDlgItem(hwnd,XpStart::Text),page.body.c_str());
            }
            return 1;
        }
        const unsigned query = User::GetDlgItem(hwnd,XpStart::Query);
        const unsigned directory = User::GetDlgItem(hwnd,XpStart::Directory);
        const unsigned button = User::GetDlgItem(hwnd,XpStart::SearchButton);
        const unsigned open = User::GetDlgItem(hwnd,XpStart::OpenButton);
        unsigned context = 0;
        XpStart::Search search{};
        if (message == 0x110) {
            context = a[3];
            User::WindowLong(hwnd,8,context,true); // DWL_USER
            Store(a[3],&search,sizeof search);
            Send(query,0xc5,257,0);
            Send(directory,0xc5,259,0);
            const unsigned disable[] = {open,0};
            Api("EnableWindow",disable);
            return 1;
        }
        if (!User::WindowLong(hwnd,8,context,false) || !context ||
            !virtual_memory.Access(context,sizeof search,true) || !Read(context,&search,sizeof search) ||
            !search.Valid()) return 0;
        const bool selected = id == XpStart::List && event == 2;
        if (message == 0x111 && (selected || id == XpStart::OpenButton ||
                                 (id == XpStart::SearchButton && User::GetFocus() == list))) {
            const unsigned row = Send(list,0x188,0,0);
            if (row >= search.matches || Send(list,0x18a,row,0) >= 260) return 1;
            const unsigned text = Allocate(260);
            const auto execute = ModuleProcedure(FindModule("SHELL32.DLL"),"ShellExecuteA",0);
            if (text && execute && Send(list,0x189,row,text) < 260) {
                const unsigned args[] = {hwnd,0,text,0,0,1};
                Call(execute,args,6);
            }
            if (text) Free(text);
            return 1;
        }
        if (message == 0x111 && id == XpStart::SearchButton) {
            if (search.depth) {
                search.depth = 0;
                Store(context,&search,sizeof search);
                set(button,"&Search");
                set(status,"Search stopped.");
                return 1;
            }
            char root[260]{}, pattern[260]{};
            User::GetWindowText(directory,root,sizeof root);
            User::GetWindowText(query,pattern,sizeof pattern);
            if (!search.Begin(files,root,pattern)) {
                set(status,"Enter a valid file name and a folder on drive C.");
                return 1;
            }
            Send(list,0x184,0,0); // LB_RESETCONTENT
            const unsigned disable[] = {open,0};
            Api("EnableWindow",disable);
            set(button,"&Stop");
            set(status,"Searching...");
        } else if (message != resume || !search.depth) return 0;
        const unsigned before = search.matches;
        search.Next(files.store,[&](const char *path) { return add(path) < XpStart::Search::MaxMatches; });
        Store(context,&search,sizeof search);
        if (!before && search.matches) {
            Send(list,0x186,0,0); // LB_SETCURSEL
            const unsigned enable[] = {open,1};
            Api("EnableWindow",enable);
        }
        if (search.depth) {
            if (User::PostMessage(hwnd,resume,0,0)) return 1;
            search.depth = 0;
            Store(context,&search,sizeof search);
            set(button,"&Search");
            set(status,"Search could not continue.");
            return 1;
        }
        set(button,"&Search");
        char count[100];
        snprintf(count,sizeof count,search.truncated ? "Showing the first %u results. Refine your search." :
                 search.matches == 1 ? "%u item found." : "%u items found.",search.matches);
        set(status,count);
        return 1;
    }
