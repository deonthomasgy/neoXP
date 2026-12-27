// SPDX-License-Identifier: GPL-2.0-or-later
// The Control Panel shell folder copies Automation values as it displays
// each installed applet. An owned BSTR or interface needs its own reference.
    API_CASE("VariantCopy") {
        constexpr unsigned badType = 0x80020008, badArgument = 0x80070057;
        unsigned value[4] = {};
        if (!a[0] || !a[1] || !virtual_memory.Access(a[0],16,true) ||
            !virtual_memory.Access(a[1],16,false) || !Read(a[1],value,16)) return badArgument;
        const unsigned type = value[0]&0xffff;
        if (a[0] == a[1]) return 0;
        if (type & (0x8000|0x1000)) return badType;
        if ((type&0x2000) && !(type&0x4000)) return 0x80004001; // no SafeArrayCopy
        const unsigned data = value[2];
        const bool string = data && type == 8, object = data && (type == 9 || type == 13);
        unsigned release = 0;
        if (string) {
            unsigned bytes = 0;
            if (data<4 || !virtual_memory.Access(data-4,4,false) || !Read(data-4,&bytes,4) ||
                bytes>0x100000 || (bytes&1) || (bytes && !virtual_memory.Access(data,bytes,false)))
                return badArgument;
            const unsigned args[16] = {data,bytes/2};
            value[2] = XpExplorerApi("SysAllocStringLen",args);
            if (!value[2]) return 0x8007000e;
        } else if (object) {
            unsigned table = 0, add = 0;
            if (!virtual_memory.Access(data,4,false) || !Read(data,&table,4) || !table ||
                !virtual_memory.Access(table,12,false) || !Read(table+4,&add,4) || !add ||
                !Read(table+8,&release,4) || !release) return badArgument;
            Call(add,&data,1);
        } else if (!(type&0x4000) && (type == 15 || type > 23)) return badType;
        const unsigned clear[16] = {a[0]};
        unsigned status = XpExplorerApi("VariantClear",clear);
        if (!status && !Store(a[0],value,16)) status = badArgument;
        if (status) {
            if (string) Free(value[2]-4);
            if (object) Call(release,&data,1);
        }
        return status;
    }
