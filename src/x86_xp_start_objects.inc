// SPDX-License-Identifier: GPL-2.0-or-later
// XP's two-column Start panel consumes an IPinnedList and a query-
// associations object before creating its list controls. The 9x shell
// has neither this pinned-items interface nor a working AssocCreate.
// Each COM object and its vtable live entirely in guest memory.
    API_CASE("SHGetUserDisplayName") {
        unsigned ok = 0;
        return XpUnicodeApi("GetUserNameW", a, ok) && ok ? 0 : 0x80004005;
    }
    API_CASE("CoCreateInstance")
    API_CASE("AssocCreate")
    API_CASE("XPQueryInterface")
    API_CASE("XPAddRef")
    API_CASE("XPRelease")
    API_CASE("PinsEnum")
    API_CASE("PinsModify")
    API_CASE("PinsCount")
    API_CASE("PinsCanPin")
    API_CASE("PinsResolve")
    API_CASE("PinsCheck")
    API_CASE("PinsNext")
    API_CASE("PinsSkip")
    API_CASE("PinsReset")
    API_CASE("PinsClone")
    API_CASE("AssocInit")
    API_CASE("AssocString")
    API_CASE("AssocKey")
    API_CASE("AssocData")
    API_CASE("AssocEnum") {
        constexpr unsigned invalid = 0x80070057, unsupported = 0x80004001, noMemory = 0x8007000e;
        constexpr unsigned clsidPin[] = {0xa2a9545d,0x42b4a0c2,0xb2a00897,0xc877ddba};
        constexpr unsigned clsidAssoc[] = {0xa07034fd,0x49546caa,0xa2973fac,0x8af91672};
        enum Kind { Unknown, PinList, Enumerator, Association };
        constexpr unsigned interfaces[][4] = {
            {0,0,0xc0,0x46000000},                           // IUnknown
            {0xec35e37a,0x4f3c6579,0x626ecd93,0x3676efc4}, // IPinnedList (XP)
            {0x000214f2,0,0xc0,0x46000000},                 // IEnumIDList
            {0xc46ca590,0x11d23c3f,0x0000e6be,0x57ca05f8}  // IQueryAssociations
        };
        auto guid = [&](unsigned p, const unsigned *id) {
            unsigned value[4];
            return p && Read(p, value, sizeof value) && !memcmp(value, id, sizeof value);
        };
        struct Header {
            unsigned table, refs, kind, position;
        };
        auto create = [&](unsigned kind, unsigned destination, unsigned position = 0) {
            if (!destination || !virtual_memory.Access(destination, 4, true)) return invalid;
            Write32(destination, 0);
            auto method = [&](const char *symbol, unsigned count) {
                const auto slot = FindImport("NEOXP.EXPLORER", symbol);
                return slot ? GateBase + 16 * (slot - 1) : NewImport("NEOXP.EXPLORER", symbol, count);
            };
            unsigned table[9] = {method("XPQueryInterface", 3), method("XPAddRef", 1), method("XPRelease", 1)};
            if (kind == PinList) {
                table[3] = method("PinsEnum", 2);
                table[4] = method("PinsModify", 3);
                table[5] = method("PinsCount", 2);
                table[6] = method("PinsCanPin", 4);
                table[7] = method("PinsResolve", 5);
                table[8] = method("PinsCheck", 2);
            } else if (kind == Enumerator) {
                table[3] = method("PinsNext", 4);
                table[4] = method("PinsSkip", 2);
                table[5] = method("PinsReset", 1);
                table[6] = method("PinsClone", 2);
            } else {
                table[3] = method("AssocInit", 5);
                table[4] = method("AssocString", 6);
                table[5] = method("AssocKey", 5);
                table[6] = method("AssocData", 6);
                table[7] = method("AssocEnum", 6);
            }
            const unsigned slots = kind == Enumerator ? 7 : kind == Association ? 8 : 9;
            for (unsigned i = 0; i < slots; ++i) if (!table[i]) return noMemory;
            const auto p = Allocate(64 + (kind == Association ? 520 : 0));
            if (!p) return noMemory;
            Header h{p + 16, 1, kind, position};
            if (!Store(p, &h, sizeof h) || !Store(h.table, table, sizeof table)) {
                Free(p);
                return noMemory;
            }
            if (kind == Association) Write32(p + 64, 0);
            Write32(destination, p);
            return 0u;
        };
        if (API_IS(name, "CoCreateInstance")) {
            if (XpLuna::start_panel && !a[1] && (a[2] & 1) && guid(a[0], clsidPin) && guid(a[3], interfaces[PinList]))
                return create(PinList, a[4]);
            const auto proc = XpRuntime::standalone ? 0 : ModuleProcedure(FindModule("OLE32.DLL"), "CoCreateInstance", 0);
            // CLSID_PersonalStartMenu is new in XP. For IShellMenu, bind
            // a standard MenuBand to the profile's CSIDL_PROGRAMS folder.
            // The native deskbar will own positioning, navigation and launch.
            constexpr unsigned personal[] = {0x3f6953f0,0x47fc5359,0x2c9f99bd,0xfd625ab9};
            constexpr unsigned shellMenu[] = {0xee1f7637,0x11d1e138,0xc0007983,0xd018d94f};
            if (proc && XpLuna::start_panel && !a[1] && (a[2] & 1) &&
                guid(a[0], personal) && guid(a[3], shellMenu)) {
                constexpr unsigned menuBand[] = {0x5b4dae26,0x11d0b807,0xc0001598,0x7219d94f};
                constexpr unsigned shellFolder[] = {0x000214e6,0,0xc0,0x46000000};
                const unsigned shell = FindModule("SHELL32.DLL");
                const unsigned special = ModuleProcedure(shell, "SHGetSpecialFolderLocation", 0);
                const unsigned desktop = ModuleProcedure(shell, "SHGetDesktopFolder", 0);
                const unsigned ilFree = ModuleProcedure(shell, nullptr, 155);
                if (!special || !desktop || !ilFree) return unsupported;
                if (!a[4] || !virtual_memory.Access(a[4], 4, true)) return invalid;
                Write32(a[4], 0);
                // Two GUIDs followed by four output pointers in guest memory.
                const unsigned mem = Allocate(48);
                if (!mem) return noMemory;
                Store(mem, menuBand, 16);
                Store(mem + 16, shellFolder, 16);
                const unsigned args[] = {mem, 0, a[2], a[3], mem + 32};
                const unsigned path[] = {0, 2, mem + 36};
                const unsigned out = mem + 40;
                unsigned status = Call(proc, args, 5);
                const unsigned menu = status ? 0 : Read32(mem + 32);
                if (!status) status = Call(special, path, 3);
                const unsigned pidl = status ? 0 : Read32(mem + 36);
                if (!status) status = Call(desktop, &out, 1);
                const unsigned root = status ? 0 : Read32(out);
                auto send = [&](unsigned object, unsigned slot, const unsigned *values, unsigned count) {
                    const unsigned table = object ? Read32(object) : 0;
                    const unsigned method = table && table <= ~0u - 4 * slot ? Read32(table + 4 * slot) : 0;
                    return method ? Call(method, values, count) : invalid;
                };
                // IShellFolder::BindToObject(IID_IShellFolder)
                const unsigned bind[] = {root, pidl, 0, mem + 16, mem + 44};
                if (!status) status = send(root, 5, bind, 5);
                const unsigned folder = status ? 0 : Read32(mem + 44);
                // IShellMenu::Initialize(vertical, top level, cached) and
                // SetShellFolder(SMSET_TOP) must precede the first popup.
                const unsigned init[] = {menu, 0, ~0u, 0, 0x10000014};
                if (!status) status = send(menu, 3, init, 5);
                const unsigned set[] = {menu, folder, pidl, 0, 0x10000000};
                if (!status) status = send(menu, 5, set, 5);
                if (folder) send(folder, 2, &folder, 1);
                if (root) send(root, 2, &root, 1);
                if (pidl) Call(ilFree, &pidl, 1);
                if (status && menu) send(menu, 2, &menu, 1);
                if (!status) Write32(a[4], menu);
                Free(mem);
                return status;
            }
            if (!proc && XpRuntime::standalone) return XpExplorerApi("XPCreateLocalClass", a);
            return proc ? Call(proc, a, 5) : 0x80040154;
        }
        if (API_IS(name, "AssocCreate")) {
            // CLSID is passed by value in this SHLWAPI export.
            if (XpLuna::start_panel && !memcmp(a, clsidAssoc, sizeof clsidAssoc) && guid(a[4], interfaces[Association]))
                return create(Association, a[5]);
            const auto proc = ModuleProcedure(FindModule("SHLWAPI.DLL"), "AssocCreate", 0);
            return proc ? Call(proc, a, 6) : unsupported;
        }
        const unsigned p = a[0];
        Header h{};
        if (!p || !Read(p, &h, sizeof h) || h.table != p + 16 || !h.refs ||
            h.kind < PinList || h.kind > Association) return invalid;
        if (API_IS(name, "XPQueryInterface")) {
            const bool supported = guid(a[1], interfaces[Unknown]) || guid(a[1], interfaces[h.kind]);
            if (!a[2] || !virtual_memory.Access(a[2], 4, true)) return invalid;
            Write32(a[2], supported ? p : 0);
            if (!supported) return 0x80004002;
            Write32(p + 4, h.refs + 1);
            return 0;
        }
        if (API_IS(name, "XPAddRef")) {
            Write32(p + 4, h.refs + 1);
            return h.refs + 1;
        }
        if (API_IS(name, "XPRelease")) {
            if (h.refs == 1) Free(p);
            else Write32(p + 4, h.refs - 1);
            return h.refs - 1;
        }
        if (h.kind == Association) {
            if (API_IS(name, "AssocInit")) {
                unsigned short association[260] = {};
                if (!a[2] || a[2] > ~0u - sizeof association) return invalid;
                for (unsigned i = 0; i < 260; ++i) {
                    if (!Read(a[2] + 2 * i, &association[i], 2)) return invalid;
                    if (!association[i]) return Store(p + 64, association, sizeof association) ? 0 : invalid;
                }
                return invalid;
            }
            const bool key = API_IS(name, "AssocKey");
            if (!key && !API_IS(name, "AssocString")) return unsupported;
            const auto proc = ModuleProcedure(FindModule("SHLWAPI.DLL"),
                                             key ? "AssocQueryKeyW" : "AssocQueryStringW", 0);
            const unsigned args[] = {a[1], a[2], p + 64, a[3], a[4], key ? 0u : a[5]};
            return proc ? Call(proc, args, key ? 5 : 6) : unsupported;
        }
        if (h.kind == PinList) {
            if (API_IS(name, "PinsEnum")) return create(Enumerator, a[1]);
            if (API_IS(name, "PinsCount")) {
                constexpr unsigned generation = 1;
                return Store(a[1], &generation, 4) ? 0 : invalid;
            }
            if (API_IS(name, "PinsCheck")) return 1;
            return unsupported;
        }
        if (API_IS(name, "PinsReset")) { Write32(p + 12, 0); return 0; }
        if (API_IS(name, "PinsClone")) return create(Enumerator, a[1], h.position);
        // Advertise only applications present in the imported profile.
        // SHELL32 creates the PIDLs, so the normal shell release and launch
        // paths work identically to opening a link from the Start menu.
        static const char *const programs[] = {
            "C:\\WINDOWS\\Start Menu\\Programs\\Accessories\\Calculator.lnk",
            "C:\\WINDOWS\\Start Menu\\Programs\\Games\\Minesweeper.lnk",
            "C:\\WINDOWS\\Start Menu\\Programs\\Games\\Pinball.lnk",
            "C:\\WINDOWS\\Start Menu\\Programs\\Accessories\\Notepad.lnk"
        };
        constexpr unsigned count = sizeof programs / sizeof programs[0];
        static_assert(XpShortcut::Count == count);
        const bool skip = API_IS(name, "PinsSkip");
        if (!skip && (!API_IS(name, "PinsNext") || (!a[3] && a[1] != 1) ||
                      (a[1] && (!a[2] || !virtual_memory.Access(a[2], 4 * (a[1] < count ? a[1] : count), true))) ||
                      (a[3] && !virtual_memory.Access(a[3], 4, true)))) return invalid;
        const auto toPidl = ModuleProcedure(FindModule("SHELL32.DLL"), nullptr, 189);
        if (!toPidl) return unsupported;
        unsigned fetched = 0;
        while (h.position < count && fetched < a[1]) {
            const unsigned index = h.position++;
            const char *path = programs[index];
            if (XpRuntime::standalone) {
                const auto &pin = XpShortcut::Installed[index];
                if (!XpShortcut::Resolve(files,pin)) continue;
                path = pin.link;
            }
            unsigned node = 0;
            if (files.store.Lookup(path, node)) continue;
            if (!skip) {
                const unsigned text = String(path);
                if (!text) return noMemory;
                const auto item = Call(toPidl, &text, 1);
                Free(text);
                if (!item) continue;
                if (XpRuntime::standalone)
                    xp_explorer_objects.pins[index].Read(item,[&](unsigned p, void *out, unsigned bytes) {
                        return virtual_memory.Access(p,bytes,false) && Read(p,out,bytes);
                    });
                Write32(a[2] + 4 * fetched, item);
            }
            ++fetched;
        }
        Write32(p + 12, h.position);
        if (!skip && a[3]) Write32(a[3], fetched);
        return fetched == a[1] ? 0 : 1;
    }
