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
    API_CASE("XPLayoutSearchPane") {
        const unsigned host=a[0];
        Gdi::RECT rect{};
        if (!XpSearchBand::Bar(host) || !User::GetClientRect(host,&rect) ||
            rect.right<64 || rect.bottom<2) return 0;
        auto pane=XpSearchBand::Pane(host);
        if (!pane) {
            const auto proc=XpExplorerImport("NEOXP.EXPLORER","XPSearchPane",0);
            if (!proc) return 0;
            const auto data=XpStart::DialogTemplate(false,true);
            pane=CreateDialogTemplate(data.data(),unsigned(data.size()),host,proc,0,false);
            if (!pane) return 0;
        }
        User::MoveWindow(pane,0,0,rect.right,rect.bottom);
        const auto *dialog=FindDialog(pane);
        if (!dialog) return 0;
        const int unit=int(dialog->yunit);
        const int pad=(unit+1)/2, full=rect.right-2*pad, half=(full-pad)/2;
        const int edit=unit+8, button=unit+11;
        int y=pad;
        auto row=[&](unsigned id,int height){
            User::MoveWindow(User::GetDlgItem(pane,id),pad,y,full,height);
            y+=height+pad;
        };
        row(XpStart::QueryLabel,unit+1);
        row(XpStart::Query,edit);
        row(XpStart::DirectoryLabel,unit+1);
        row(XpStart::Directory,edit);
        if (User::Style(User::GetDlgItem(pane,XpStart::Subfolders)) & 0x10000000)
            row(XpStart::Subfolders,unit+4);
        User::MoveWindow(User::GetDlgItem(pane,XpStart::SearchButton),pad,y,half,button);
        User::MoveWindow(User::GetDlgItem(pane,XpStart::OpenButton),2*pad+half,y,full-half-pad,button);
        y+=button+pad;
        row(XpStart::Status,2*unit);
        row(XpStart::List,rect.bottom-y-pad > unit ? rect.bottom-y-pad : unit);
        // Repaint the exposed parts of the old rows after the user
        // expands or collapses options and after a splitter move.
        User::RedrawWindow(pane,nullptr,0,0x485);
        return 1;
    }
    API_CASE("XPSearchPane")
    API_CASE("XPHelpDialog")
    API_CASE("XPSearchDialog") {
        const unsigned hwnd = a[0], message = a[1], id = a[2]&0xffff, event = a[2]>>16;
        const bool pane=API_IS(name,"XPSearchPane");
        if (pane && message==2) {
            if (auto *dialog = FindDialog(hwnd); dialog && dialog->find_data) {
                Free(dialog->find_data);
                dialog->find_data=0;
            }
            return 0;
        }
        const bool cancel = message == 0x10 || (message == 0x111 && id == XpStart::CloseButton);
        if (!pane && cancel) {
            EndDialog(hwnd,0);
            return 1;
        }
        constexpr unsigned resume = 0x8000+17; // continue a bounded walk
        if (message != 0x110 && message != 0x111 && message != resume &&
            !(pane && (cancel || message == XpSearchBand::New || message == XpSearchBand::Customize))) return 0;
        const unsigned list = User::GetDlgItem(hwnd,XpStart::List);
        const unsigned status = User::GetDlgItem(hwnd,XpStart::Status);
        const auto add = [&](const char *name) {
            const unsigned p = String(name);
            if (!p) return ~0u;
            const unsigned row = Send(list,0x180,0,p); // LB_ADDSTRING
            Free(p);
            if (pane && row < XpStart::Search::MaxMatches) {
                const auto dc = User::GetDC(list);
                if (dc) {
                    const auto previous = Gdi::SelectObject(dc,Send(list,0x31,0,0));
                    Gdi::SIZE size{};
                    const bool valid = Gdi::GetTextExtentPoint32A(dc,name,int(strlen(name)),&size);
                    if (previous) Gdi::SelectObject(dc,previous);
                    User::ReleaseDC(list,dc);
                    if (valid && size.cx > 0 && unsigned(size.cx+6) > Send(list,0x193,0,0))
                        Send(list,0x194,size.cx+6,0); // LB_SETHORIZONTALEXTENT
                }
            }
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
        const unsigned options = pane ? User::GetDlgItem(hwnd,XpStart::Subfolders) : 0;
        // The modeless pane owns its walk state. A Start window borrows
        // the worker's allocation until its modal message loop returns.
        auto *dialog = FindDialog(hwnd);
        if (!dialog) return 0;
        XpStart::Search search{};
        if (message == 0x110) {
            if (dialog->find_data) return 0;
            dialog->find_data = pane ? Allocate(sizeof search) : a[3];
            if (!dialog->find_data) return 0;
            Store(dialog->find_data,&search,sizeof search);
            Send(query,0xc5,257,0);
            Send(directory,0xc5,259,0);
            if (options) {
                Send(options,0xf1,1,0);
                User::ShowWindow(options,0);
            }
            const unsigned disable[] = {open,0};
            Api("EnableWindow",disable);
            return 1;
        }
        const auto context=dialog->find_data;
        if (!context ||
            !virtual_memory.Access(context,sizeof search,true) || !Read(context,&search,sizeof search) ||
            !search.Valid()) return 0;
        if (pane && cancel && !search.depth) {
            const unsigned bar=XpSearchBand::Bar(User::Parent(hwnd));
            if (bar) User::PostMessage(bar,0x111,17,User::FindWindowEx(bar,0,"ToolbarWindow32",nullptr));
            return 1;
        }
        if (pane && message == XpSearchBand::Customize) {
            User::ShowWindow(options,User::Style(options)&0x10000000 ? 0 : 8);
            User::PostMessage(User::Parent(hwnd),XpSearchBand::Layout,0,0);
            return 1;
        }
        if (pane && message == XpSearchBand::New) {
            search = {};
            Store(context,&search,sizeof search);
            set(query,"");
            set(directory,"C:\\");
            set(button,"&Search");
            set(status,"");
            Send(list,0x184,0,0);
            Send(list,0x194,0,0);
            const unsigned disable[] = {open,0};
            Api("EnableWindow",disable);
            Send(hwnd,0x28,query,1);
            return 1;
        }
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
        if (cancel || (message == 0x111 && id == XpStart::SearchButton)) {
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
            if (!search.Begin(files,root,pattern,!options || Send(options,0xf0,0,0)==1)) {
                set(status,"Enter a valid file name and a folder on drive C.");
                return 1;
            }
            Send(list,0x184,0,0); // LB_RESETCONTENT
            if (pane) Send(list,0x194,0,0);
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
