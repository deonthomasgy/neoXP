// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone XP Explorer uses its own system32 shell and browser controls.
// The guest still needs a process-local COM service and user environment.
// This file is included in XpExplorerApi and entered only through the
// XP-only import table in x86_xp_boot_imports.inc.
#include "x86_xp_stream.inc"
#include "x86_xp_folder.inc"
#include "x86_xp_descriptor.inc"
#include "x86_xp_station.inc"
#include "x86_xp_devices.inc"
    API_CASE("GetFileSizeEx") {
        unsigned size[2] = {};
        const unsigned error = files.Size(a[0],size[0]);
        if (error) { last_error = error; return 0; }
        if (!a[1] || !virtual_memory.Access(a[1],sizeof size,true) || !Store(a[1],size,sizeof size)) {
            last_error = 87;
            return 0;
        }
        return 1;
    }
    API_CASE("SetGraphicsMode") {
        const unsigned previous = Gdi::SetGraphicsMode(a[0],a[1]);
        if (!previous) last_error = 87;
        return previous;
    }
    API_CASE("GetWorldTransform")
    API_CASE("SetWorldTransform")
    API_CASE("ModifyWorldTransform") {
        Gdi::WorldTransform matrix;
        if (API_IS(name,"GetWorldTransform")) {
            if (Gdi::GetWorldTransform(a[0],matrix) && a[1] && Store(a[1],&matrix,sizeof matrix)) return 1;
        } else {
            const unsigned operation = API_IS(name,"ModifyWorldTransform") ? a[2] : 4;
            if ((operation == 1 || (a[1] && Read(a[1],&matrix,sizeof matrix))) &&
                Gdi::ModifyWorldTransform(a[0],matrix,operation)) return 1;
        }
        last_error = 87;
        return 0;
    }
    // XP installs one message pump per process, enabled on each thread
    // that registers. DUSER releases its shared table on the last detach.
    API_CASE("UnregisterMessagePumpHook") {
        auto &pump = threads[current_thread].xp_pump;
        const unsigned owner = pump.owner;
        if (!owner) return 0;
        pump = {};
        for (const auto &thread : threads)
            if (!thread.done && thread.xp_pump.owner == owner) return 1;
        const unsigned shutdown[] = {1,0};
        return Call(owner,shutdown,2);
    }
    API_CASE("RegisterMessagePumpHook") {
        auto &pump = threads[current_thread].xp_pump;
        if (!a[0] || pump.owner) return 0;
        for (const auto &thread : threads) {
            if (thread.done || !thread.xp_pump.owner) continue;
            if (thread.xp_pump.owner != a[0]) return 0;
            pump = thread.xp_pump;
            return 1;
        }
        unsigned table[] = {20, XpExplorerImport("NEOXP.EXPLORER","XPPumpPeek",0),
            XpExplorerImport("NEOXP.EXPLORER","XPPumpWait",0),0,0};
        if (!table[1] || !table[2]) return 0;
        const unsigned slot = Allocate(sizeof table);
        if (!slot) return 0;
        const unsigned init[] = {0,slot};
        const bool ok = Store(slot,table,sizeof table) && Call(a[0],init,2) &&
            Read(slot,table,sizeof table) && table[0] == sizeof table && table[1];
        Free(slot);
        if (ok) pump = {a[0],table[1],table[2]};
        return ok;
    }
    API_CASE("WaitMessage") {
        // DUSER advances DirectUI animations during its queue wait. A plain
        // USER wait leaves the current frame frozen until unrelated input.
        const unsigned wait = threads[current_thread].xp_pump.wait;
        if (!wait) return MultiwaitApi(name,a);
        const unsigned queue[] = {0x4ff,0}; // QS_ALLINPUT, no timeout
        return Call(wait,queue,2);
    }
    API_CASE("XPPumpPeek") return Api(a[5] ? "GetMessageA" : "PeekMessageA",a);
    API_CASE("XPPumpWait") {
        const unsigned wait[] = {0,0,a[1] ? a[1] : ~0u,a[0],0};
        return MultiwaitApi("MsgWaitForMultipleObjectsEx",wait) == 0;
    }
    API_CASE("GetRoleTextW") {
        // XP keeps the localized MSAA role names in OLEACCRC's string
        // table. Load it as data, without bringing up a COM server.
        if (a[0] > 0x40 || (a[1] && !a[2])) return 0;
        const unsigned module = LoadDatafileModule("C:\\WINDOWS\\system32\\oleaccrc.dll");
        if (!module) return 0;
        const unsigned scratch = a[1] ? 0 : Allocate(512);
        const unsigned text[16] = {module,1100+a[0],a[1] ? a[1] : scratch,a[1] ? a[2] : 256};
        unsigned result = 0;
        const bool loaded = text[2] && XpUnicodeApi("LoadStringW",text,result);
        if (scratch) Free(scratch);
        FreeDatafileModule(module);
        return loaded ? result : 0;
    }
    API_CASE("SaferGetPolicyInformation") {
        // No NT software restriction policy service is mounted. Report
        // an unsupported query without supplying a guest policy value.
        last_error = 120; // ERROR_CALL_NOT_IMPLEMENTED
        return 0;
    }
    API_CASE("ShellDDEInit") {
        // Standalone has no shell DDE clients or external broker.
        last_error = 120;
        return 0;
    }
    // Only in-process COM servers are available on the XP-only desktop.
    API_CASE("CoInitializeSecurity") return 0x80004001; // E_NOTIMPL
    API_CASE("CoEnableCallCancellation")
    API_CASE("CoDisableCallCancellation")
    API_CASE("CoCancelCall") {
        // SHELL32 brackets its clipboard queries with a cancellable call.
        // Eligibility nests on the calling thread and expires with its
        // COM apartment. The timer can query a different thread by ID.
        const bool cancel = API_IS(name,"CoCancelCall");
        if (!cancel && a[0]) return 0x80070057; // reserved
        const unsigned thread = cancel && a[0] ? a[0] : ThreadId();
        constexpr unsigned disabled = 0x80010140; // CO_E_CANCEL_DISABLED
        for (auto &entry : xp_explorer_objects.apartments) {
            if (!entry.refs || entry.thread != thread) continue;
            auto &depth = entry.cancellation_depth;
            // No outbound DCOM call or cancel object exists for a direct
            // in-process invocation. Do not report a successful cancellation.
            if (cancel) return depth ? 0x80004002 : disabled; // E_NOINTERFACE
            if (API_IS(name,"CoEnableCallCancellation")) {
                if (depth == ~0u) return 0x8007000e;
                ++depth;
                return 0;
            }
            if (!depth) return 0x8000ffff; // E_UNEXPECTED
            return --depth ? disabled : 0;
        }
        return cancel ? 0x80004002 : 0x800401f0; // CO_E_NOTINITIALIZED
    }
    API_CASE("CoInitializeEx")
    API_CASE("CoUninitialize")
    API_CASE("OleInitialize")
    API_CASE("OleUninitialize")
    API_CASE("CoFreeUnusedLibraries") {
        if (API_IS(name, "CoFreeUnusedLibraries")) return 0;
        XpApartment *slot = nullptr;
        for (auto &entry : xp_explorer_objects.apartments) {
            if (entry.refs && entry.thread == ThreadId()) { slot = &entry; break; }
            if (!slot && !entry.refs) slot = &entry;
        }
        if (!slot) return 0x8007000e;
        if (API_IS(name,"CoUninitialize") || API_IS(name,"OleUninitialize")) {
            if (slot->refs && !--slot->refs) *slot = {};
            return 0;
        }
        const unsigned flags = API_IS(name,"OleInitialize") ? 2 : a[1];
        if (a[0] || (flags & ~14u)) return 0x80070057;
        if (slot->refs && (flags & 2) != slot->mode) return 0x80010106;
        if (!slot->refs) *slot = {ThreadId(), flags & 2, 1, 0};
        else ++slot->refs;
        return slot->refs > 1;
    }
    API_CASE("RunInstallUninstallStubs")
        // This profile does not run Active Setup or queued installers.
        return 0;
    API_CASE("WinList_Init")
    API_CASE("WinList_Terminate")
        // No Internet Explorer out-of-process window broker is present.
        last_error = 120;
        return 0;
#include "x86_xp_image.inc"
    API_CASE("CoRegisterClassObject")
    API_CASE("CoRevokeClassObject")
    API_CASE("CoGetClassObject")
    API_CASE("XPCreateLocalClass") {
        auto &classes = xp_explorer_objects.factories;
        auto &next = xp_explorer_objects.next_cookie;
        unsigned id[4] = {};
        auto method = [&](unsigned object, unsigned n) {
            const unsigned table = object ? Read32(object) : 0;
            return table && table < ~0u - 4*n ? Read32(table + n*4) : 0u;
        };
        if (API_IS(name, "CoRevokeClassObject")) {
            for (auto &f : classes) {
                if (!f.cookie || f.cookie != a[0]) continue;
                const unsigned object = f.object, release = method(object,2);
                f = {};
                if (release) Call(release, &object, 1);
                return 0;
            }
            return 0x80070057;
        }
        if (!Read(a[0],id,sizeof id) || !a[4] || !virtual_memory.Access(a[4],4,true)) return 0x80070057;
        Write32(a[4],0);
        if (API_IS(name,"CoRegisterClassObject")) {
            const unsigned retain = method(a[1],1);
            if (!retain || !a[2]) return 0x80070057;
            for (auto &f : classes) if (!f.cookie) {
                if (!next) return 0x8007000e;
                f = {{id[0],id[1],id[2],id[3]}, a[1],a[2],next++};
                Call(retain, a+1, 1);
                Write32(a[4],f.cookie);
                return 0;
            }
            return 0x8007000e;
        }
        const bool getClass = API_IS(name,"CoGetClassObject");
        const unsigned context = getClass ? a[1] : a[2];
        if (getClass && (!virtual_memory.Access(a[3],16,false) || a[2])) return 0x80070057;
        for (auto &f : classes) {
            if (!f.cookie || !(f.context&context) || memcmp(f.id,id,sizeof id)) continue;
            if (getClass) {
                const unsigned query = method(f.object,0);
                const unsigned args[] = {f.object,a[3],a[4]};
                return query ? Call(query,args,3) : 0x80004002;
            }
            const unsigned create = method(f.object,3);
            if (!create) return 0x80004002;
            const unsigned args[16] = {f.object,a[1],a[3],a[4]};
            return Call(create,args,4);
        }
        bool thumbnail = false;
        const auto *path = (context & 1) ? XpShell::Server(id) : nullptr;
        // The applet's list worker activates its own installed AppMgr
        // class to enumerate programs in the guest registry.
        static constexpr XpShell::Class manager(u"{352ec2b7-8b9a-11d1-b8ae-006008059382}",XpCompat::AppWiz);
        if (!path && (context & 1) && !memcmp(id,manager.id,sizeof id) &&
            FindModule(manager.path)!=ModuleCapacity) path = manager.path;
        if (!path && (context & 1) && XpDisplay::available && FindModule(XpDisplay::panel) != Missing) {
            char16_t cls[39] = {};
            XpShell::Format(id,cls);
            constexpr char16_t servers[][39] = {
                u"{3FC0B520-68A9-11D0-8D77-00C04FD70822}", // Display Background page
                u"{7487CD30-F71A-11D0-9EA7-00805F714772}", // Background Thumbnail Generator
                u"{75048700-EF1F-11D0-9888-006097DEACF9}"  // ActiveDesktop
            };
            for (auto &key : servers) if (!memcmp(cls,key,sizeof cls)) path = XpShell::Shell;
            constexpr char16_t preview[] = u"{B7BBD408-F09C-4AA8-B65E-A00B8FE0F0B9}";
            if (!memcmp(cls,preview,sizeof cls)) path = XpDisplay::theme;
            // The XP Desktop preview asks for an IPersistFile thumbnail
            // extractor. Use XP's own GDI+ extractor for static pictures.
            constexpr char16_t html[] = u"{EAB841A0-9550-11CF-8C16-00805F1408F3}";
            constexpr unsigned persist[] = {0x10b,0,0xc0,0x46000000};
            unsigned iid[4] = {};
            if (!memcmp(cls,html,sizeof cls) && Read(a[3],iid,sizeof iid) &&
                !memcmp(iid,persist,sizeof iid) &&
                XpShell::Parse(u"{3F30C968-480A-4C6C-862D-EFC0897BB84B}",id)) {
                path = XpDisplay::viewer;
                thumbnail = true;
            }
            for (auto key : XpDisplay::classes) {
                unsigned i=0;
                while (i<38 && cls[i] == key[i]) ++i;
                if (i==38) path=XpDisplay::theme;
            }
        }
        if (path) {
            const unsigned mem = Allocate(64);
            if (!mem) return 0x8007000e;
            Store(mem,path,strlen(path)+1);
            const unsigned load[16] = {mem};
            unsigned module = FindModule(path);
            if (module == Missing && Api("LoadLibraryA",load)) module = FindModule(path);
            const auto get = ModuleProcedure(module,"DllGetClassObject",0);
            if (!get) { Free(mem); return 0x80040154; }
            if (getClass) {
                // SHLWAPI requests the factory itself before constructing a
                // context menu. DllGetClassObject returns an owned reference.
                const unsigned args[] = {a[0],a[3],a[4]};
                Free(mem);
                return Call(get,args,3);
            }
            const unsigned factoryID[] = {1,0,0xc0,0x46000000};
            Store(mem,factoryID,16);
            Write32(mem+16,0);
            Store(mem+20,id,sizeof id);
            const unsigned getArgs[] = {mem+20,mem,mem+16};
            unsigned status = Call(get,getArgs,3);
            const unsigned factory = Read32(mem+16);
            Free(mem);
            if (status || !factory) return status ? status : 0x80040154;
            const unsigned create = method(factory,3), release = method(factory,2);
            const unsigned makeArgs[] = {factory,a[1],a[3],a[4]};
            status = create ? Call(create,makeArgs,4) : 0x80004002;
            if (release) Call(release,&factory,1);
            if (thumbnail && !status) {
                unsigned args[16] = {Read32(a[4]),a[4]};
                return XpExplorerApi("XpPreviewWrap",args);
            }
            return status;
        }
        return 0x80040154;
    }
    API_CASE("RtlNtStatusToDosError") return Api("K32_RtlNtStatusToDosError",a);

    API_CASE("IsUserAnAdmin") return 0; // No administrative token in the guest session.
    API_CASE("GetUserProfileDirectoryW")
    API_CASE("GetProfilesDirectoryW")
    API_CASE("GetDefaultUserProfileDirectoryW")
    API_CASE("GetAllUsersProfileDirectoryW") {
        const bool user = API_IS(name, "GetUserProfileDirectoryW");
        const unsigned out = a[user ? 1 : 0], size = a[user ? 2 : 1];
        const char16_t *path = user ? u"C:\\Documents and Settings\\Administrator" :
            API_IS(name,"GetDefaultUserProfileDirectoryW") ? u"C:\\Documents and Settings\\Default User" :
            API_IS(name,"GetAllUsersProfileDirectoryW") ? u"C:\\Documents and Settings\\All Users" :
            u"C:\\Documents and Settings";
        if (!size || !virtual_memory.Access(size,4,true)) { last_error = 87; return 0; }
        const unsigned capacity = Read32(size);
        unsigned count = 1;
        while (path[count-1]) ++count;
        Write32(size,count);
        if (!out || capacity < count) { last_error = 122; return 0; }
        if (!Store(out,path,2*count)) { last_error = 87; return 0; }
        return 1;
    }
    API_CASE("GetSystemDefaultUILanguage") return Api("GetSystemDefaultLangID",a);
    API_CASE("PrivateExtractIconsW") return ShellIconApi(name,a);
    API_CASE("PrivateExtractIconExW") {
        unsigned result = 0;
        if (!XpUnicodeApi(name,a,result)) { last_error = 87; return 0; }
        return result;
    }
    API_CASE("CoTaskMemAlloc")
    API_CASE("CoTaskMemRealloc")
    API_CASE("CoTaskMemFree") {
        const bool realloc = API_IS(name,"CoTaskMemRealloc");
        const bool free = API_IS(name,"CoTaskMemFree");
        unsigned op[16] = {Api("GetProcessHeap",a),0,a[0],realloc ? a[1] : 0};
        if (free || (realloc && a[0] && !a[1])) {
            if (a[0]) Api("HeapFree",op);
            return 0;
        }
        if (realloc && a[0]) return Api("HeapReAlloc",op);
        if (realloc) op[2] = a[1];
        return Api("HeapAlloc",op);
    }
#include "x86_xp_bind.inc"
#include "x86_xp_clipboard.inc"
    API_CASE("GetTaskmanWindow") return User::IsWindow(shell_state.taskman)?shell_state.taskman:0;
    API_CASE("SetTaskmanWindow") {
        if(a[0]&&!User::IsWindow(a[0])){last_error=1400;return 0;}
        shell_state.taskman=a[0];
        return 1;
    }
    API_CASE("SetShellWindowEx") {
        const unsigned result = SetShellWindow(a[0]);
        if (!result || !a[0]) return result;
        const unsigned view = User::FindWindowEx(a[0], 0, "SHELLDLL_DefView", nullptr);
        const unsigned list = view ? User::FindWindowEx(view, 0, "SysListView32", nullptr) : 0;
        Gdi::RECT bounds = {};
        if (!list || User::WindowThread(list) != ThreadId() || !User::GetClientRect(list, &bounds) ||
            bounds.right <= 0 || bounds.bottom <= 0) return result;
        // The XP shell sizes the list for the work area but places one
        // item against the full screen. Restore the default left column
        // only when a label would fall underneath the taskbar.
        const unsigned scratch = Allocate(16);
        if (!scratch) return result;
        const unsigned count = Send(list, 0x1004, 0, 0);
        const int spacing = int(Send(list, 0x1033, 0, 0) >> 16); // LVM_GETITEMSPACING
        for (unsigned i = 0; i < count && i < 1024; ++i) {
            Gdi::RECT item = {};
            Write32(scratch, 0);
            if (Send(list, 0x100e, i, scratch) && Read(scratch, &item, sizeof item) &&
                (item.bottom > bounds.bottom || item.top + spacing > bounds.bottom)) {
                Send(list, 0x1016, 1, 0); // LVM_ARRANGE, LVA_ALIGNLEFT
                break;
            }
        }
        Free(scratch);
        return result;
    }
    API_CASE("RegisterShellHookWindow") {
        if(!User::IsWindow(a[0])){last_error=1400;return 0;}
        return RegisterShell(a[0],a[0]==shell_state.taskman?3:a[0]==ShellWindow()?2:1)!=0;
    }
    API_CASE("DeregisterShellHookWindow") return RegisterShell(a[0],0)!=0;

    API_CASE("CoGetMalloc") {
        if (a[0] != 1 || !a[1] || !virtual_memory.Access(a[1],4,true)) return 0x80070057;
        Write32(a[1],0);
        auto slot=[&](const char *name,unsigned count) {
            const unsigned prev=FindImport("NEOXP.EXPLORER",name);
            return prev ? GateBase+16*(prev-1) : NewImport("NEOXP.EXPLORER",name,count);
        };
        const unsigned p=Allocate(44);
        if (!p) return 0x8007000e;
        const unsigned table[11]={p+8,1,slot("MallocQuery",3),slot("MallocRetain",1),slot("MallocRelease",1),
            slot("MallocAlloc",2),slot("MallocRealloc",3),slot("MallocFree",2),slot("MallocSize",2),
            slot("MallocDidAlloc",2),slot("MallocMinimize",1)};
        Store(p,table,sizeof table);
        Write32(a[1],p);
        return 0;
    }
    API_CASE("MallocQuery")
    API_CASE("MallocRetain")
    API_CASE("MallocRelease") {
        const unsigned p=a[0];
        if(!p||!virtual_memory.Access(p,44,true)||Read32(p)!=p+8)return 0x80070057;
        unsigned refs=Read32(p+4);
        if(API_IS(name,"MallocQuery")) {
            unsigned id[4]={};
            if(!a[2]||!virtual_memory.Access(a[2],4,true)||!Read(a[1],id,sizeof id))return 0x80070057;
            Write32(a[2],0);
            if((id[0]&&id[0]!=2)||id[1]||id[2]!=0xc0||id[3]!=0x46000000)return 0x80004002;
            Write32(p+4,refs+1);Write32(a[2],p);
            return 0;
        }
        if(API_IS(name,"MallocRetain")) { Write32(p+4,++refs); return refs; }
        if(refs && !--refs){Free(p);return 0;}
        Write32(p+4,refs);return refs;
    }
    API_CASE("MallocAlloc") return XpExplorerApi("CoTaskMemAlloc",a+1);
    API_CASE("MallocRealloc") return XpExplorerApi("CoTaskMemRealloc",a+1);
    API_CASE("MallocFree") return XpExplorerApi("CoTaskMemFree",a+1);
    API_CASE("MallocSize")
    API_CASE("MallocDidAlloc") {
        if (!a[1]) return ~0u;
        const unsigned heap[16]={Api("GetProcessHeap",a),0,a[1]};
        return Api(API_IS(name,"MallocSize")?"HeapSize":"HeapValidate",heap);
    }
    API_CASE("MallocMinimize") return 0;

    API_CASE("StringFromCLSID") {
        // Folder Options frees its OLESTR through the COM task allocator.
        if (!a[1] || !virtual_memory.Access(a[1],4,true)) return 0x80070057;
        Write32(a[1],0);
        if (!a[0] || !virtual_memory.Access(a[0],16,false)) return 0x80070057;
        constexpr unsigned size = 39 * sizeof(char16_t);
        const unsigned text = XpExplorerApi("CoTaskMemAlloc",&size);
        if (!text) return 0x8007000e;
        const unsigned format[] = {a[0],text,39};
        if (!XpExplorerApi("StringFromGUID2",format)) {
            XpExplorerApi("CoTaskMemFree",&text);
            return 0x80070057;
        }
        Write32(a[1],text);
        return 0;
    }
    API_CASE("StringFromGUID2") {
        unsigned id[4] = {};
        char16_t text[39] = {};
        if (!a[0] || !a[1] || int(a[2]) < 39 || !virtual_memory.Access(a[0], sizeof id, false) ||
            !virtual_memory.Access(a[1], sizeof text, true) || !Read(a[0], id, sizeof id)) return 0;
        XpShell::Format(id, text);
        return Store(a[1], text, sizeof text) ? 39 : 0;
    }
    API_CASE("GetClassFile") {
        // The XP shell's initial scan classifies local Start menu links.
        // Only the installed Shell Link class is available in this host.
        constexpr unsigned invalid = 0x800401e6, cannotOpen = 0x800401ea;
        if (!a[0] || !a[1] || !virtual_memory.Access(a[1],16,true)) return 0x80070057;
        char path[260]{};
        for (unsigned i=0; i<sizeof path; ++i) {
            unsigned short ch = 0;
            if (a[0] > ~0u-2*i-1 || !virtual_memory.Access(a[0]+2*i,2,false) ||
                !Read(a[0]+2*i,&ch,2)) return 0x80070057;
            if (!ch) {
                if (i <= 4 || strcasecmp(path+i-4,".lnk")) return invalid;
                unsigned node = 0;
                char absolute[260];
                if (files.FullPath(path,absolute) || files.store.Lookup(absolute,node)) return cannotOpen;
                constexpr unsigned id[4] = {0x00021401,0,0xc0,0x46000000};
                return Store(a[1],id,sizeof id) ? 0 : 0x80070057;
            }
            path[i] = AnsiNarrow(ch);
            if (AnsiWide(static_cast<unsigned char>(path[i])) != ch) return cannotOpen;
        }
        return cannotOpen;
    }
    API_CASE("CLSIDFromProgID") {
        // Common tasks in Printers and Faxes ask for optional COM
        // providers. Resolve installed ProgIDs from the guest's HKCR.
        // This host has no OLE 1 class registration service.
        constexpr unsigned invalid = 0x80070057, badClass = 0x800401f3, absent = 0x80040154;
        unsigned id[4]{};
        if (!a[0] || !a[1] || !virtual_memory.Access(a[1],sizeof id,true)) return invalid;
        char prog[256]{};
        for (unsigned i=0; i<sizeof prog; ++i) {
            char16_t c = 0;
            if (a[0] > ~0u-2*i-1 || !virtual_memory.Access(a[0]+2*i,2,false) ||
                !Read(a[0]+2*i,&c,2)) return invalid;
            if (!c) break;
            if (i+1==sizeof prog || c<32 || c=='\\' || c=='/') return badClass;
            prog[i] = AnsiNarrow(c);
            if (AnsiWide(static_cast<unsigned char>(prog[i])) != c) return badClass;
        }
        if (!prog[0] || !Store(a[1],id,sizeof id)) return invalid;
        auto &store = registry.store;
        unsigned entry=0, key=0;
        bool created=false;
        const Registry::Value *value = nullptr;
        if (store.Open(store.roots[0],prog,false,entry,created) ||
            store.Open(entry,"CLSID",false,key,created) ||
            store.Query(key,"",value) || !value) return absent;
        if (value->type!=1 || !XpShell::ParseClassValue(value->data,value->size,id)) return badClass;
        return Store(a[1],id,sizeof id) ? 0 : invalid;
    }
    API_CASE("CLSIDFromString")
    API_CASE("IIDFromString") {
        unsigned id[4] = {};
        if (!a[1] || !virtual_memory.Access(a[1], sizeof id, true)) return 0x80070057;
        if (a[0]) {
            char16_t text[39] = {};
            if (!virtual_memory.Access(a[0], sizeof text, false) ||
                !Read(a[0], text, sizeof text) || !XpShell::Parse(text, id)) return 0x800401f3;
        }
        return Store(a[1], id, sizeof id) ? 0 : 0x80070057;
    }
    API_CASE("VariantInit")
    API_CASE("VariantClear") {
        if(!a[0]||!virtual_memory.Access(a[0],16,true))return 0x80070057;
        if(API_IS(name,"VariantClear")) {
            const unsigned vt=Read32(a[0])&0xffff, data=Read32(a[0]+8);
            if(!(vt&0x4000)) {
                if(vt&0x2000) {
                    if(vt!=0x2011)return 0x80004001;
                    const unsigned args[16]={data};
                    const unsigned status=XpExplorerApi("SafeArrayDestroy",args);
                    if(status)return status;
                }
                if(vt==8 && data) { unsigned str[16]={data}; XpExplorerApi("SysFreeString",str); }
                if((vt==9||vt==13)&&data) {
                    const unsigned table=Read32(data), release=table?Read32(table+8):0;
                    if(release) Call(release,&data,1);
                }
            }
        }
        const unsigned empty[4]={};
        return Store(a[0],empty,16)?0:0x80070057;
    }
    API_CASE("SysAllocString")
    API_CASE("SysAllocStringLen") {
        unsigned n=0;
        if(API_IS(name,"SysAllocString")) {
            if(!a[0])return 0;
            for(;;++n) {
                unsigned short ch=0;
                if(n>=0x80000 || a[0]>~0u-2*n-1 || !Read(a[0]+n*2,&ch,2))return 0;
                if(!ch)break;
            }
        } else n=a[1];
        if(n>0x80000)return 0;
        const unsigned p=Allocate(2*n+6);
        if(!p)return 0;
        Write32(p,2*n);
        for(unsigned i=0;i<=n;++i){
            unsigned short ch=0;
            if((a[0]&&i<n&&(a[0]>~0u-i*2-1||!Read(a[0]+2*i,&ch,2)))||!Store(p+4+2*i,&ch,2)){
                Free(p);return 0;
            }
        }
        return p+4;
    }
    API_CASE("SysFreeString") { if(a[0]>=4)Free(a[0]-4); return 0; }
    API_CASE("SysStringLen")
    API_CASE("SysStringByteLen") return a[0]>=4?Read32(a[0]-4)/(API_IS(name,"SysStringLen")?2:1):0;
    API_CASE("SafeArrayCreateVector") {
        // XP Explorer uses native one-dimensional VT_UI1 arrays for PIDLs.
        if(a[0]!=17 || a[2]>1024*1024)return 0;
        const unsigned p=Allocate(28+a[2]);if(!p)return 0;
        const unsigned desc[7]={17,0x00800001,1,0,p+28,a[2],a[1]};
        Store(p,desc,28);
        const unsigned char zero[128]={};
        for(unsigned i=0;i<a[2];i+=128)Store(p+28+i,zero,a[2]-i<128?a[2]-i:128);
        return p+4;
    }
    API_CASE("SafeArrayDestroy")
    API_CASE("SafeArrayGetDim")
    API_CASE("SafeArrayGetElemsize")
    API_CASE("SafeArrayGetUBound")
    API_CASE("SafeArrayGetLBound")
    API_CASE("SafeArrayLock")
    API_CASE("SafeArrayUnlock")
    API_CASE("SafeArrayAccessData")
    API_CASE("SafeArrayUnaccessData") {
        const unsigned p=a[0];
        if(!p&&API_IS(name,"SafeArrayDestroy"))return 0;
        if(p<4||!virtual_memory.Access(p-4,28,true)||Read32(p-4)!=17||Read32(p+12)!=p+24)return 0x80070057;
        const unsigned locks=Read32(p+8);
        if(API_IS(name,"SafeArrayDestroy")) {
            if(locks)return 0x8002000d;
            Free(p-4);return 0;
        }
        if(API_IS(name,"SafeArrayGetDim")||API_IS(name,"SafeArrayGetElemsize"))return 1;
        if(API_IS(name,"SafeArrayGetUBound")||API_IS(name,"SafeArrayGetLBound")) {
            if(!a[2]||!virtual_memory.Access(a[2],4,true))return 0x80070057;
            if(a[1]!=1)return 0x8002000b;
            Write32(a[2],Read32(p+20)+(API_IS(name,"SafeArrayGetUBound")?Read32(p+16)-1:0));
            return 0;
        }
        if(API_IS(name,"SafeArrayUnlock")||API_IS(name,"SafeArrayUnaccessData")) {
            if(!locks)return 0x8000ffff;
            Write32(p+8,locks-1);
        } else {
            if(locks>=0xffff)return 0x8000ffff;
            if(API_IS(name,"SafeArrayAccessData")) {
                if(!a[1]||!virtual_memory.Access(a[1],4,true))return 0x80070057;
                Write32(a[1],p+24);
            }
            Write32(p+8,locks+1);
        }
        return 0;
    }
    API_CASE("WNetGetUserW")
    API_CASE("WNetGetConnectionW") {
        // The offline machine has no mapped network drives.
        last_error=2250;
        return 2250;
    }
    API_CASE("CoInitialize") {
        const unsigned sta[16]={a[0],2};
        return XpExplorerApi("CoInitializeEx",sta);
    }
    API_CASE("GlobalAddAtomW")
    API_CASE("GlobalFindAtomW") {
        const bool add = API_IS(name, "GlobalAddAtomW");
        if (a[0] <= 0xffff) return GlobalAtomSearch(a[0], add);
        char atom[256];
        for (unsigned i = 0; i < sizeof atom; ++i) {
            unsigned short ch = 0;
            if (a[0] > ~0u - 2*i - 1 || !virtual_memory.Access(a[0]+2*i,2,false) || !Read(a[0]+2*i,&ch,2)) {
                last_error = 87;
                return 0;
            }
            if (!ch) {
                atom[i] = 0;
                const unsigned text = String(atom);
                if (!text) { last_error = 8; return 0; }
                const unsigned result = GlobalAtomSearch(text, add);
                Free(text);
                return result;
            }
            atom[i] = char(AnsiNarrow(ch));
            if (AnsiWide(static_cast<unsigned char>(atom[i])) != ch) { last_error = 1113; return 0; }
        }
        last_error = 87;
        return 0;
    }
    API_CASE("GetVolumePathNameW") {
        // Guest volumes have a single drive-letter root. Resolve a relative
        // path against the caller's current directory without host access.
        if (!a[0] || !a[1] || !a[2]) { last_error = 87; return 0; }
        char path[260] = {}, absolute[260] = {};
        for (unsigned i = 0; i < sizeof path; ++i) {
            unsigned short ch = 0;
            if (a[0] > ~0u-2*i-1 || !virtual_memory.Access(a[0]+2*i,2,false) ||
                !Read(a[0]+2*i,&ch,2)) { last_error = 87; return 0; }
            if (!ch) break;
            if (i+1 == sizeof path) { last_error = 206; return 0; }
            const unsigned byte = AnsiNarrow(ch);
            if (AnsiWide(byte) != ch) { last_error = 1113; return 0; }
            path[i] = char(byte);
        }
        const unsigned error = files.FullPath(path,absolute);
        if (error || absolute[1] != ':' || !files.store.Drive(absolute[0])) {
            last_error = error ? error : 3;
            return 0;
        }
        if (a[2] < 4) { last_error = 234; return 0; }
        const char16_t root[] = {char16_t(absolute[0]),':','\\',0};
        if (!virtual_memory.Access(a[1],sizeof root,true) || !Store(a[1],root,sizeof root)) {
            last_error = 87;
            return 0;
        }
        return 1;
    }
    API_CASE("GetVolumeNameForVolumeMountPointW") {
        // Folder Properties probes for a mount-manager volume GUID. The
        // mounted store exposes drive letters but no NT mount points.
        char16_t root[4] = {};
        if (!a[0] || !a[1] || !a[2] || !virtual_memory.Access(a[0],sizeof root,false) ||
            !Read(a[0],root,sizeof root) ||
            !virtual_memory.Access(a[1],2,true)) last_error = 87;
        else if (root[1] != ':' || root[2] != '\\' || root[3] ||
                 (root[0] | 32) < 'a' || (root[0] | 32) > 'z' ||
                 !files.store.Drive(char(root[0]))) last_error = 3;
        else last_error = 50; // ERROR_NOT_SUPPORTED
        return 0;
    }
    API_CASE("GetDriveTypeW") {
        if (!a[0]) return VolumeInformationApi("GetDriveTypeA",a);
        const unsigned path = Allocate(260);
        if (!path) { last_error=8; return 0; }
        const unsigned args[16] = {0,0,a[0],~0u,path,260};
        const unsigned drive[16] = {path};
        const unsigned result = Api("WideCharToMultiByte",args) ? VolumeInformationApi("GetDriveTypeA",drive) : 0;
        Free(path);
        return result;
    }
    API_CASE("CreateFontIndirectW") {
        unsigned result = 0;
        if (!XpUnicodeApi(name,a,result) || result) return result;
        // The standalone host can lack the legacy TrueType driver.
        // XP aborts construction of both Start panes if its arrow font
        // has no metrics. Fall back only for a missing Marlett face.
        unsigned char font[60]={};
        char16_t face[8]={};
        if (!a[0] || a[0]>~0u-44 || !Read(a[0],font,28) || !Read(a[0]+28,face,sizeof face) ||
            memcmp(face,u"Marlett",sizeof face))return 0;
        if (XpRuntime::standalone && font[23] == 2 && Read32(a[0]) == 11 &&
            !Read32(a[0]+4) && !Read32(a[0]+8) && !Read32(a[0]+12))
            return XpMenuArrows();
        memcpy(font+28,"MS Sans Serif",14);
        font[23]=1;
        const unsigned p=Allocate(sizeof font);
        if (!p)return 0;
        if (Store(p,font,sizeof font)) result=FontCreateApi("CreateFontIndirectA",&p);
        Free(p);
        return result;
    }
    API_CASE("FindFirstFileExW") {
        const unsigned args[16] = {a[0],a[1],a[2],a[3],a[4],a[5]};
        unsigned result = 0;
        return XpUnicodeApi(name,args,result) ? result : ~0u;
    }
    API_CASE("MaskBlt") {
        // COMCTL32 uses MAKEROP4(DSTCOPY, SRCCOPY) for image lists.
        // Copy only zero-bit horizontal spans. White mask pixels retain
        // the desktop or list background and native BitBlt clips the span.
        if (a[11] != 0xccaa0000u) { last_error = 120; return 0; }
        unsigned bitmap[6] = {};
        const unsigned x = a[9], y = a[10], w = a[3], h = a[4];
        if (!w || !h || !Gdi::BitmapInfo(a[8],bitmap) || bitmap[4] != 0x10001 ||
            !bitmap[3] || bitmap[3] > 65536 || bitmap[1] > 8*bitmap[3] ||
            bitmap[2] > 1048576/bitmap[3] || w > bitmap[1] || x > bitmap[1]-w ||
            h > bitmap[2] || y > bitmap[2]-h || w > 4096 || h > 4096 ||
            int(a[1]) > 0x7fffffff-int(w) || int(a[2]) > 0x7fffffff-int(h) ||
            int(a[6]) > 0x7fffffff-int(w) || int(a[7]) > 0x7fffffff-int(h)) {
            last_error=87;
            return 0;
        }
        const unsigned bytes = bitmap[3]*(y+h);
        const unsigned buffer = Allocate(bytes);
        if (!buffer) { last_error=8; return 0; }
        const unsigned get[16] = {a[8],bytes,buffer};
        bool ok = Api("GetBitmapBits",get) == bytes;
        unsigned char row[513];
        const unsigned offset=x/8, n=((x&7)+w+7)/8;
        for (unsigned j=0; ok && j<h; ++j) {
            if (!Read(buffer + bitmap[3]*(y+j) + offset,row,n)) { ok=false; break; }
            unsigned first=0;
            for (unsigned i=0;i<=w;++i) {
                const unsigned bit=(x&7)+i;
                if (i<w && !(row[bit/8] & (0x80 >> (bit&7)))) continue;
                if (i>first && !Gdi::BitBlt(a[0],int(a[1])+int(first),int(a[2])+int(j),int(i-first),1,
                                           a[5],int(a[6])+int(first),int(a[7])+int(j),0xcc0020)) {
                    ok=false; break;
                }
                first=i+1;
            }
        }
        Free(buffer);
        if (ok) User::DrawingChanged(a[0]);
        return ok;
    }
    API_CASE("DefWindowProcW") {
        // NF_QUERY selects LVN_GETDISPINFOW and other wide notifications.
        // XP's shell and menu hosts do not fill the ANSI structures.
        if (a[1] == 0x55 && a[3] == 3) return 2; // NFR_UNICODE
        return Api("DefWindowProcA", a);
    }
    API_CASE("ReleaseStgMedium") {
        unsigned medium[3] = {};
        if (!a[0] || !virtual_memory.Access(a[0], sizeof medium, false) ||
            !Read(a[0], medium, sizeof medium)) return 0;
        // A non-null pUnkForRelease owns the data. Otherwise each medium
        // uses its own release convention, including the HGLOBAL CIDA
        // supplied by the shell folder's data object.
        unsigned owner = medium[2];
        if (!owner && medium[1]) {
            switch (medium[0]) {
            case 0: break;
            case 1: Api("GlobalFree", medium + 1); break;
            case 4: case 8: owner = medium[1]; break; // IStream or IStorage
            case 16: Api("DeleteObject", medium + 1); break;
            default: last_error = 120; break;
            }
        }
        if (owner && virtual_memory.Access(owner, 4, false)) {
            const unsigned table = Read32(owner);
            if (table <= ~0u - 12 && virtual_memory.Access(table, 12, false))
                if (const unsigned release = Read32(table + 8)) Call(release, &owner, 1);
        }
        return 0;
    }
    API_CASE("CoRegisterInitializeSpy") {
        // COM initialization observers and cross-apartment notifications
        // are not available in the standalone, process-local COM service.
        const unsigned cookie[2] = {};
        if (!a[0] || !a[1] || !virtual_memory.Access(a[1], sizeof cookie, true) ||
            !Store(a[1], cookie, sizeof cookie)) return 0x80070057;
        return 0x80004001;
    }
    API_CASE("CoRevokeInitializeSpy") return 0x80004001;
    API_CASE("WNetOpenEnumW") {
        // There is no mapped-drive provider in the standalone profile.
        const unsigned none = 0;
        if (!a[4] || !virtual_memory.Access(a[4], 4, true) || !Store(a[4], &none, 4))
            return 87;
        return 1222; // ERROR_NO_NETWORK
    }
    API_CASE("WNetCloseEnum")
    API_CASE("WNetEnumResourceW") return 6; // No enumeration handle was issued.
    // The v6 list view enumerates the primary display on marquee drags.
    // Provide the same adapter and monitor as Display Properties.
    API_CASE("EnumDisplayDevicesW")
    API_CASE("GetCurrentThemeName") return XpNtApi(name, a);
    API_CASE("GetCurrentActCtx") {
        // SP3 common controls capture the current activation context
        // before creating property sheet pages. The process default is
        // selected at load time, with no per-thread activation override.
        if (!a[0] || !virtual_memory.Access(a[0],4,true)) { last_error=87; return 0; }
        Write32(a[0],0);
        return 1;
    }
    API_CASE("SetLayeredWindowAttributes") {
        // The guest desktop paints into a shared screen DC. Decline
        // layered tooltip fades so the shell can hide them immediately.
        last_error=50;
        return 0;
    }
    API_CASE("XPAlignRebar") {
        // At initial layout the band parent still has zero height. Its
        // toolbar stack is top aligned even while the first band is empty.
        const unsigned parent=User::Parent(a[0]);
        if (a[3] && !(a[6]&2) && (User::Style(a[0])&3)==1 &&
            XpLuna::Class(a[0],"ReBarWindow32") && XpLuna::Class(parent,"WorkerW") &&
            XpLuna::Class(User::Parent(parent),"CabinetWClass")) {
            const unsigned move[]={a[0],a[1],a[2],0,a[4],a[5],a[6]};
            return PositionApi("SetWindowPos",move);
        }
        return PositionApi("SetWindowPos",a);
    }
    API_CASE("XPFolderMessage") {
        // The XP folder menu sends WM_SETREDRAW(FALSE) before rebuilding
        // its bands but does not re-enable drawing on the legacy toolbar.
        // Keep just the menu band live for TB_AUTOSIZE.
        if (a[1] == 11 && !a[2] && (User::Style(a[0]) & 0x4000) &&
            XpLuna::Class(a[0],"ToolbarWindow32")) {
            const unsigned bar = User::Parent(a[0]), worker = User::Parent(bar);
            if (XpLuna::Class(bar,"ReBarWindow32") && XpLuna::Class(worker,"WorkerW") &&
                XpLuna::Class(User::Parent(worker),"CabinetWClass")) return 0;
        }
        // For the initial TB_SETIMAGELIST of each Programs menu use
        // the shell's small icons. Leave later changes to the toolbar.
        const bool menu = a[1] == 0x430 && !a[2] && !a[3] &&
            XpLuna::Class(a[0],"ToolbarWindow32") && XpLuna::Class(User::Parent(a[0]),"MenuSite") &&
            !Send(a[0],0x418,0,0); // TB_BUTTONCOUNT
        // System32 COMCTL32 v5 ignores LVM_SETVIEW. Its LVS_TYPEMASK
        // values match the four standard modes. Use the existing large
        // icon representation for LV_VIEW_TILE and restore the image lists
        // after leaving a folder's private thumbnail view.
        const bool view = (a[1] == 0x108e || a[1] == 0x108f) &&
            FindModule(XpDisplay::controls)==ModuleCapacity && XpLuna::Class(a[0],"SysListView32") &&
            XpLuna::Class(User::Parent(a[0]),"SHELLDLL_DefView") &&
            XpLuna::Class(User::Parent(User::Parent(a[0])),"CabinetWClass");
        const bool tiles = view && a[1] == 0x108e && a[2] == 4;
        if (view) {
            const unsigned style = User::Style(a[0]);
            if (a[1] == 0x108f) return style & 3;
            if (a[2] > 4) return ~0u;
            const unsigned flags[] = {a[0],unsigned(-16),(style & ~3u) | (tiles ? 0u : a[2])};
            if (style != flags[2]) Api("SetWindowLongA",flags);
            if (!tiles) return (User::Style(a[0]) & 3) == a[2] ? 1 : ~0u;
        }
        if (menu || tiles) {
            const unsigned get = ModuleProcedure(FindModule("SHELL32.DLL"),"Shell_GetImageLists",0);
            const unsigned out = get ? Allocate(8) : 0;
            if (!out) return menu ? 0 : ~0u;
            const unsigned lists[] = {out, out+4};
            const bool ok = Call(get,lists,2) && Read32(out) && Read32(out+4);
            unsigned result = 0;
            if (menu) {
                result = Send(a[0],a[1],0,ok ? Read32(out+4) : 0);
            } else if (ok) {
                Send(a[0],0x1003,0,Read32(out));
                Send(a[0],0x1003,1,Read32(out+4));
            }
            Free(out);
            return menu ? result : ok ? 1 : ~0u;
        }
        unsigned result = 0;
        return XpUnicodeApi("SendMessageW",a,result) ? result : 0;
    }
    API_CASE("CM_Get_Device_Interface_List_Size_ExW")
    API_CASE("CM_Get_Device_Interface_List_ExW") {
        // The mounted C tree is a virtual volume with no underlying NT
        // device interface. Expose an empty local MULTI_SZ to Explorer.
        const bool size = API_IS(name,"CM_Get_Device_Interface_List_Size_ExW");
        if (a[size ? 4 : 5]) return 19; // CR_FAILURE: no remote machine
        const unsigned guid = a[size ? 1 : 0];
        if (!guid || !virtual_memory.Access(guid,16,false)) return 3;
        if (!size && !a[3]) return 26; // CR_BUFFER_SMALL
        const unsigned value = size ? 1 : 0;
        const unsigned target = a[size ? 0 : 2], bytes = size ? 4 : 2;
        return target && virtual_memory.Access(target,bytes,true) && Store(target,&value,bytes) ? 0 : 3;
    }

    API_CASE("XPImageListCreate") {
        const unsigned create = ModuleProcedure(FindModule("COMCTL32.DLL"),"ImageList_Create",0);
        // The 5.x control rejects ILC_MIRROR | ILC_PERITEMMIRROR. Keep the
        // original pixel format, mask and allocation sizes for the LTR bar.
        const unsigned flags = a[2] == 0xa021 ? 0x21u : a[2];
        const unsigned args[] = {a[0],a[1],flags,a[3],a[4]};
        return create ? Call(create,args,5) : 0;
    }
    API_CASE("XPImageListAdd") {
        const unsigned add = ModuleProcedure(FindModule("COMCTL32.DLL"),"ImageList_AddMasked",0);
        if (!add) return ~0u;
        // XP's 32-bit toolbar strips use alpha. The v5 list builds a
        // monochrome mask by colour instead. Convert transparent pixels to
        // the requested key on this writable input bitmap, retaining opaque
        // black outlines. ImageList_AddMasked also modifies its input.
        if (a[2] == 0xff00ff && Gdi::HasDibBitmap(a[1])) {
            unsigned bm[6] = {};
            const unsigned info = Allocate(sizeof bm);
            const unsigned query[16] = {a[1],sizeof bm,info};
            const bool ok = info && Api("GetObjectA",query) == sizeof bm && Read(info,bm,sizeof bm);
            if (info) Free(info);
            if (ok && bm[4] == 0x200001 && bm[5] && bm[2] && bm[2] <= 64 &&
                bm[1] >= bm[2] && bm[1] <= 4096 && !(bm[1] % bm[2]) && bm[3] == 4*bm[1]) {
                const unsigned n = bm[1]*bm[2], bytes = n*4;
                if (virtual_memory.Access(bm[5],bytes,true)) {
                    std::vector<unsigned> pixels(n);
                    if (Read(bm[5],pixels.data(),bytes)) {
                        bool alpha = false;
                        for (unsigned &p : pixels) {
                            if (p >> 24) alpha = true;
                            else p = a[2];
                        }
                        if (alpha) Store(bm[5],pixels.data(),bytes);
                    }
                }
            }
        }
        return Call(add,a,3);
    }
    API_CASE("CreateFontW") {
        unsigned result = 0;
        if (!a[13]) return FontCreateApi("CreateFontA",a);
        const unsigned p = Allocate(32);
        if (!p) return 0;
        const unsigned cvt[16] = {0,0,a[13],~0u,p,32,0,0};
        if (Api("WideCharToMultiByte",cvt)) {
            unsigned args[14] = {};
            memcpy(args,a,sizeof args);
            args[13] = p;
            result = FontCreateApi("CreateFontA",args);
            if (!result && a[0] == 11 && !a[1] && !a[2] && !a[3] && a[8] == 2 &&
                !strcasecmp(ReadString(p),"Marlett")) {
                result = XpMenuArrows();
            }
        }
        Free(p);
        return result;
    }
