// SPDX-License-Identifier: GPL-2.0-or-later
// The XP shell passes its shortcut execution context to a worker through
// IBindCtx. Keep names and owned IUnknown pointers in this guest object.
// The vtable and BIND_OPTS2 block keep their normal x86 layout.
    API_CASE("CreateBindCtx")
    API_CASE("BindQueryInterface")
    API_CASE("BindAddRef")
    API_CASE("BindRelease")
    API_CASE("BindRegisterBound")
    API_CASE("BindRevokeBound")
    API_CASE("BindReleaseBound")
    API_CASE("BindSetOptions")
    API_CASE("BindGetOptions")
    API_CASE("BindGetROT")
    API_CASE("BindRegisterParam")
    API_CASE("BindGetParam")
    API_CASE("BindEnumParams")
    API_CASE("BindRevokeParam") {
        constexpr unsigned invalid = 0x80070057, noMemory = 0x8007000e, missing = 0x80004005;
        struct Parameter { unsigned object; char16_t key[128]; };
        struct Context {
            unsigned table, refs, methods[13], options[8];
            Parameter params[8];
        };
        constexpr unsigned options = offsetof(Context,options), params = offsetof(Context,params);
        static_assert(options == 60 && params == 92);
        if (API_IS(name,"CreateBindCtx")) {
            if (a[0] || !a[1] || !virtual_memory.Access(a[1],4,true)) return invalid;
            Write32(a[1],0);
            struct Slot { const char *name; unsigned count; };
            constexpr Slot slots[] = {
                {"BindQueryInterface",3}, {"BindAddRef",1}, {"BindRelease",1},
                {"BindRegisterBound",2}, {"BindRevokeBound",2}, {"BindReleaseBound",1},
                {"BindSetOptions",2}, {"BindGetOptions",2}, {"BindGetROT",2},
                {"BindRegisterParam",3}, {"BindGetParam",3}, {"BindEnumParams",2}, {"BindRevokeParam",2}
            };
            Context init{};
            for (unsigned i=0; i<13; ++i) {
                const unsigned prev = FindImport("NEOXP.EXPLORER",slots[i].name);
                init.methods[i] = prev ? GateBase+16*(prev-1) :
                    NewImport("NEOXP.EXPLORER",slots[i].name,slots[i].count);
                if (!init.methods[i]) return noMemory;
            }
            const unsigned p = Allocate(sizeof init);
            if (!p) return noMemory;
            init.table = p+8;
            init.refs = 1;
            init.options[0] = 32;
            init.options[2] = 2;
            init.options[5] = 0x15;
            init.options[6] = 0x409;
            if (!Store(p,&init,sizeof init)) { Free(p); return invalid; }
            Write32(a[1],p);
            return 0;
        }
        const unsigned p = a[0];
        if (!p || !virtual_memory.Access(p,sizeof(Context),true) || Read32(p) != p+8) return invalid;
        const unsigned refs = Read32(p+4);
        if (!refs) return invalid;
        if (API_IS(name,"BindQueryInterface")) {
            unsigned id[4]{};
            if (!a[2] || !virtual_memory.Access(a[2],4,true) || !Read(a[1],id,sizeof id)) return invalid;
            Write32(a[2],0);
            if ((id[0] && id[0]!=0xe) || id[1] || id[2]!=0xc0 || id[3]!=0x46000000) return 0x80004002;
            if (refs == ~0u) return noMemory;
            Write32(p+4,refs+1);
            Write32(a[2],p);
            return 0;
        }
        if (API_IS(name,"BindAddRef")) {
            if (refs != ~0u) Write32(p+4,refs+1);
            return Read32(p+4);
        }
        auto reference = [&](unsigned obj, unsigned slot) {
            unsigned table = 0, procedure = 0;
            if (!obj || !Read(obj,&table,4) || !table || table > ~0u-12 ||
                !Read(table+4*slot,&procedure,4) || !procedure) return false;
            Call(procedure,&obj,1);
            return true;
        };
        if (API_IS(name,"BindRelease")) {
            Write32(p+4,refs-1);
            if (refs == 1) {
                for (unsigned i=0; i<8; ++i) {
                    const unsigned obj = Read32(p+params+i*sizeof(Parameter));
                    if (obj) reference(obj,2);
                }
                Free(p);
            }
            return refs-1;
        }
        if (API_IS(name,"BindSetOptions") || API_IS(name,"BindGetOptions")) {
            const unsigned size = a[1] ? Read32(a[1]) : 0;
            if (size < 16 || size > 32) return invalid;
            const bool set = API_IS(name,"BindSetOptions");
            unsigned temp[8]{};
            if (!Read(set ? a[1] : p+options,temp,size)) return invalid;
            temp[0] = set ? 32 : size;
            return Store(set ? p+options : a[1],temp,size) ? 0 : invalid;
        }
        if (API_IS(name,"BindRevokeBound")) return 0x800401e5;
        if (API_IS(name,"BindReleaseBound")) return 0;
        const bool put = API_IS(name,"BindRegisterParam"), get = API_IS(name,"BindGetParam");
        if (!put && !get && !API_IS(name,"BindRevokeParam")) return 0x80004001;
        if (get) {
            if (!a[2] || !virtual_memory.Access(a[2],4,true)) return invalid;
            Write32(a[2],0);
        }
        Parameter value{};
        if (!a[1] || a[1] > ~0u-sizeof value.key) return invalid;
        for (unsigned i=0; i<128; ++i) {
            if (!Read(a[1]+2*i,value.key+i,2)) return invalid;
            if (!value.key[i]) break;
            if (i == 127) return invalid;
        }
        unsigned pos = 0, previous = 0;
        for (unsigned i=0; i<8; ++i) {
            const unsigned at = p+params+i*sizeof(Parameter);
            Parameter item;
            if (!Read(at,&item,sizeof item)) return invalid;
            if (!item.object) {
                if (!pos) pos = at;
            } else if (!memcmp(item.key,value.key,sizeof item.key)) {
                pos = at;
                previous = item.object;
                break;
            }
        }
        if (get) {
            if (!previous || !reference(previous,1)) return missing;
            Write32(a[2],previous);
        } else if (put) {
            if (!pos) return noMemory;
            if (!reference(a[2],1)) return invalid;
            value.object = a[2];
            if (!Store(pos,&value,sizeof value)) { reference(a[2],2); return invalid; }
            if (previous) reference(previous,2);
        } else {
            if (!previous) return 1; // S_FALSE
            Write32(pos,0);
            reference(previous,2);
        }
        return 0;
    }
