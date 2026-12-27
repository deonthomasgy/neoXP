// SPDX-License-Identifier: GPL-2.0-or-later
    API_CASE("SystemTimeToVariantTime") {
        Win98Time::SystemTime time{};
        double date = 0;
        return a[0] && a[1] && virtual_memory.Access(a[0],sizeof time,false) &&
            virtual_memory.Access(a[1],sizeof date,true) && Read(a[0],&time,sizeof time) &&
            XpAutomation::Date(time,date) && Store(a[1],&date,sizeof date);
    }
    API_CASE("VariantTimeToSystemTime")
    API_CASE("VariantTimeToDosDateTime") {
        double date;
        memcpy(&date,a,sizeof date);
        if (API_IS(name,"VariantTimeToSystemTime")) {
            Win98Time::SystemTime time{};
            return a[2] && virtual_memory.Access(a[2],sizeof time,true) &&
                   XpAutomation::System(date,time) && Store(a[2],&time,sizeof time);
        }
        Win98Time::W day, clock;
        return a[2] && a[3] && virtual_memory.Access(a[2],2,true) && virtual_memory.Access(a[3],2,true) &&
               XpAutomation::Dos(date,day,clock) && Store(a[2],&day,2) && Store(a[3],&clock,2);
    }
    API_CASE("DosDateTimeToVariantTime") {
        double date = 0;
        return a[2] && virtual_memory.Access(a[2],sizeof date,true) &&
               XpAutomation::FromDos(a[0],a[1],date) && Store(a[2],&date,sizeof date);
    }

// The Control Panel shell folder copies Automation values as it displays
// each installed applet. An owned BSTR or interface needs its own reference.
    API_CASE("VariantChangeType") {
        // SHELL32 queries a mixture of VT_UI4, VT_I4 and VT_BOOL
        // properties for the task pane. Validate and convert the source
        // before releasing a destination which may alias it.
        constexpr unsigned invalid = 0x80070057, mismatch = 0x80020005, overflow = 0x8002000a;
        unsigned src[4]{};
        if (!a[0] || !a[1] || !virtual_memory.Access(a[0],16,true) ||
            !virtual_memory.Access(a[1],16,false) || !Read(a[1],src,16)) return invalid;
        const unsigned type = src[0] & 0xffff, target = a[3] & 0xffff;
        if (type == target) return XpExplorerApi("VariantCopy",a);
        unsigned dest[4] = {target};
        if (target != 0 && target != 1) {
            if (target != 19 && target != 23 && target != 3 && target != 22 && target != 11)
                return mismatch;
            const bool sign = target == 3 || target == 22;
            switch (type) {
            case 0: break; // VT_EMPTY
            case 11: dest[2] = (src[2] & 0xffff) ? ~0u : 0; break;
            case 3: case 22:
                if (!sign && target != 11 && src[2] > 0x7fffffff) return overflow;
                dest[2] = src[2];
                break;
            case 19: case 23:
                if (sign && src[2] > 0x7fffffff) return overflow;
                dest[2] = src[2];
                break;
            case 17: dest[2] = src[2] & 0xff; break;
            case 18: dest[2] = src[2] & 0xffff; break;
            default: return mismatch; // Includes VT_NULL to a value type.
            }
            if (target == 11) dest[2] = dest[2] ? 0xffff : 0;
        }
        const unsigned status = XpExplorerApi("VariantClear",a);
        if (status) return status;
        return Store(a[0],dest,16) ? 0 : invalid;
    }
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
