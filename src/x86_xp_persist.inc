// SPDX-License-Identifier: GPL-2.0-or-later
    API_CASE("OleLoadFromStream")
    API_CASE("OleSaveToStream") {
        // MenuBand saves its IPersistStream through OLE. Write the CLSID
        // before the object data and propagate short writes and HRESULTs.
        auto method = [&](unsigned object, unsigned slot) {
            unsigned table = 0, proc = 0;
            if (!object || !virtual_memory.Access(object,4,false) || !Read(object,&table,4) ||
                !table || table > ~0u - 4*slot || !virtual_memory.Access(table+4*slot,4,false) ||
                !Read(table+4*slot,&proc,4)) return 0u;
            return proc;
        };
        if (API_IS(name,"OleLoadFromStream")) {
            const auto read = method(a[0],3);
            if (!read || !a[1] || !a[2] || !virtual_memory.Access(a[1],16,false) ||
                !virtual_memory.Access(a[2],4,true)) return 0x80070057;
            Write32(a[2],0);
            const unsigned mem = Allocate(40);
            if (!mem) return 0x8007000e;
            const unsigned input[] = {a[0],mem,16,mem+16};
            Write32(mem+16,0);
            unsigned hr = Call(read,input,4);
            if (!(hr&0x80000000) && Read32(mem+16) != 16) hr = 0x8003001e; // STG_E_READFAULT
            constexpr unsigned persist[] = {0x109,0,0xc0,0x46000000}; // IPersistStream
            Store(mem+20,persist,16);
            const unsigned create[16] = {mem,0,1,mem+20,mem+36};
            if (!hr) hr = XpExplorerApi("CoCreateInstance",create);
            if (!hr) {
                const unsigned obj = Read32(mem+36);
                const auto load = method(obj,5), query = method(obj,0), release = method(obj,2);
                const unsigned restore[] = {obj,a[0]}, request[] = {obj,a[1],a[2]};
                hr = load && query && release ? Call(load,restore,2) : 0x80004002;
                if (!hr) hr = Call(query,request,3);
                if (release) Call(release,&obj,1);
            }
            Free(mem);
            return hr;
        }
        const auto get = method(a[0],3), save = method(a[0],6), write = method(a[1],4);
        if (!get || !save || !write) return 0x80070057;
        const unsigned mem = Allocate(20);
        if (!mem) return 0x8007000e;
        const unsigned clsid[] = {a[0],mem}, out[] = {a[1],mem,16,mem+16}, args[] = {a[0],a[1],1};
        Write32(mem+16,0);
        unsigned hr = Call(get,clsid,2);
        if (!hr) hr = Call(write,out,4);
        if (!hr && Read32(mem+16) != 16) hr = 0x8003001d; // STG_E_WRITEFAULT
        Free(mem);
        return hr ? hr : Call(save,args,3);
    }
