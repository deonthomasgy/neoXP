// SPDX-License-Identifier: GPL-2.0-or-later
    API_CASE("XPRecentDocument") {
        // The installed Notepad uses a single command-line document.
        // Let XP handle the history policy, shortcuts and MRU ordering.
        const std::string command = ReadString(a[1]);
        const char *folder = a[7] ? ReadString(a[7]) : "";
        char path[260]{};
        if (!XpStart::RecentDocument(files,command,folder,path)) return 0;
        const unsigned add = ModuleProcedure(FindModule("SHELL32.DLL"),"SHAddToRecentDocs",0);
        if (!add) return 0;
        const unsigned text = String(path);
        if (text) {
            const unsigned doc[] = {2,text}; // SHARD_PATHA
            Call(add,doc,2);
            Free(text);
        }
        return 0;
    }
// XP's ShellExecute supplies the shortcut name in STARTUPINFO, but Run's
// current folder may replace the link's working folder during invocation.
// Ask the installed Shell Link to read a local file, retaining the resolved
// executable and command line from ShellExecute.
    API_CASE("XPLinkDirectory") {
        const char *title = ReadString(a[1]);
        const auto length = strlen(title);
        if (length <= 7 || length >= 260 || strncasecmp(title,"C:\\",3) ||
            strcasecmp(title+length-4,".lnk")) return 0;
        constexpr unsigned ids[] = {
            0x21401,0,0xc0,0x46000000, // CLSID_ShellLink
            0x10b,0,0xc0,0x46000000,   // IPersistFile
            0x214ee,0,0xc0,0x46000000  // IShellLinkA
        };
        const unsigned buf = Allocate(56+260);
        if (!buf) return 0;
        Store(buf,ids,sizeof ids);
        const unsigned create[16] = {buf,0,1,buf+16,buf+48};
        const unsigned persist = XpExplorerApi("CoCreateInstance",create) ? 0 : Read32(buf+48);
        auto invoke = [&](unsigned slot, const unsigned *params, unsigned count) {
            const auto object = params[0];
            unsigned table = 0, proc = 0;
            if (!object || !virtual_memory.Access(object,4,false) || !Read(object,&table,4) ||
                !table || table > ~0u-slot*4 || !virtual_memory.Access(table+slot*4,4,false) ||
                !Read(table+slot*4,&proc,4) || !proc) return 0x80004002u;
            return Call(proc,params,count);
        };
        unsigned link = 0;
        if (persist) {
            const unsigned load[] = {persist,a[0],0}, query[] = {persist,buf+32,buf+52};
            if (!invoke(5,load,3) && !invoke(0,query,3)) link = Read32(buf+52);
            invoke(2,&persist,1);
        }
        bool found = false;
        if (link) {
            const unsigned path[] = {link,buf+56,260,0,0}, folder[] = {link,a[3],260};
            char target[260]{}, directory[260]{};
            unsigned node = 0;
            if (!invoke(3,path,5) && Read(buf+56,target,sizeof target) && memchr(target,0,sizeof target) &&
                !strcasecmp(target,ReadString(a[2])) && !invoke(8,folder,3) &&
                Read(a[3],directory,sizeof directory) && memchr(directory,0,sizeof directory) && !strncasecmp(directory,"C:\\",3) &&
                !files.store.Lookup(directory,node) && (files.store.Get(node)->attributes & 16))
                found = true;
            invoke(2,&link,1);
        }
        Free(buf);
        return found;
    }
