// SPDX-License-Identifier: GPL-2.0-or-later
// Explorer dispatches a delete to a worker apartment. Render only its
// shell formats into an owned IStream on the source thread. Copying the
// data avoids invoking an apartment-bound object on the worker or changing
// the clipboard while a drag, paste or delete is outstanding.
        if (API_IS(name,"CoMarshalInterThreadInterfaceInStream") ||
            API_IS(name,"CoGetInterfaceAndReleaseStream")) {
            const bool send = API_IS(name,"CoMarshalInterThreadInterfaceInStream");
            const unsigned riid = a[send ? 0 : 1];
            unsigned iid[4]{}, stream = send ? 0 : a[0];
            constexpr unsigned data[] = {dataIid,0,0xc0,0x46000000};
            const unsigned supported[] = {15,RegisterMessage("Preferred DropEffect"),
                                            RegisterMessage("Shell IDList Array")};
            const unsigned mem = Allocate(64);
            unsigned status = 0;
            if (!a[2] || !virtual_memory.Access(a[2],4,true) || !a[0] || !a[1] ||
                !Read(riid,iid,sizeof iid)) status = invalid;
            else {
                Write32(a[2],0);
                if (memcmp(iid,data,sizeof iid)) status = 0x80004002;
                else if (!mem) status = noMemory;
            }
            auto transfer = [&](unsigned buffer, unsigned bytes) {
                const unsigned args[] = {stream,buffer,bytes,0};
                return XpExplorerApi(send ? "XpStreamWrite" : "XpStreamRead",args) == 0;
            };
            if (send) {
                const unsigned createStream[] = {0,1,mem};
                if (!status) status = XpExplorerApi("CreateStreamOnHGlobal",createStream);
                if (!status) stream = Read32(mem);
                unsigned table = 0, query = 0, object = 0;
                if (!status && (!Read(a[1],&table,4) || !table || !Read(table,&query,4) || !query))
                    status = invalid;
                if (!status) {
                    const unsigned args[] = {a[1],riid,mem};
                    status = Call(query,args,3);
                    if (!status) object = Read32(mem);
                }
                unsigned get = 0, release = 0;
                if (!status && (!object || !Read(object,&table,4) || !table || table > ~0u-16 ||
                        !Read(table+8,&release,4) || !release || !Read(table+12,&get,4) || !get))
                    status = invalid;
                unsigned count = 0;
                for (unsigned format : supported) {
                    if (status || !format) continue;
                    const Format request{format,0,1,~0u,1};
                    const unsigned medium = mem+sizeof request, args[] = {object,mem,medium};
                    Medium result{};
                    if (!Store(mem,&request,sizeof request) || !Store(medium,&result,sizeof result)) {
                        status = invalid;
                        break;
                    }
                    if (Call(get,args,3)) continue;
                    if (!Read(medium,&result,sizeof result) || result.type!=1 || !result.handle)
                        status = badMedium;
                    else {
                        const unsigned block = result.handle;
                        const unsigned bytes = LocalMemoryApi("GlobalSize",&block);
                        const unsigned ptr = LocalMemoryApi("GlobalLock",&block);
                        const unsigned record[] = {format,bytes};
                        if (!ptr || !bytes || bytes > 8*1024*1024 ||
                            !Store(mem,record,sizeof record) || !transfer(mem,sizeof record) ||
                            !transfer(ptr,bytes)) status = badMedium;
                        else ++count;
                        if (ptr) LocalMemoryApi("GlobalUnlock",&block);
                    }
                    XpExplorerApi("ReleaseStgMedium",&medium);
                }
                if (release) Call(release,&object,1);
                const unsigned end[2]{}, seek[] = {stream,0,0,0,0};
                if (!status && !count) status = badFormat;
                if (!status && (!Store(mem,end,sizeof end) || !transfer(mem,sizeof end) ||
                    XpExplorerApi("XpStreamSeek",seek))) status = noMemory;
                if (!status) {
                    Write32(a[2],stream);
                    stream = 0;
                }
            } else {
                Object obj{};
                obj.iid = dataIid;
                while (!status) {
                    unsigned record[2]{};
                    if (!transfer(mem,sizeof record) || !Read(mem,record,sizeof record)) {
                        status = badFormat;
                        break;
                    }
                    const unsigned id=record[0], size=record[1];
                    if (!id && !size && obj.count) break;
                    bool supportedId = false;
                    for (auto f : supported) if (f && f==id) supportedId = true;
                    for (unsigned i=0; i<obj.count; ++i) if (obj.formats[i]==id) supportedId = false;
                    if (!supportedId || !size || size>8*1024*1024 || obj.count>=8) {
                        status = badFormat;
                        break;
                    }
                    const unsigned args[] = {0x42,size};
                    const unsigned block = LocalMemoryApi("GlobalAlloc",args);
                    const unsigned ptr = block ? LocalMemoryApi("GlobalLock",&block) : 0;
                    if (!ptr) status = noMemory;
                    else if (!transfer(ptr,size)) status = badFormat;
                    if (ptr) LocalMemoryApi("GlobalUnlock",&block);
                    obj.formats[obj.count] = id;
                    obj.copies[obj.count++] = block;
                }
                if (!status) status = create(obj,a[2]);
                if (status)
                    for (unsigned block : obj.copies) if (block) LocalMemoryApi("GlobalFree",&block);
            }
            if (stream) XpExplorerApi("XpStreamRelease",&stream);
            if (mem) Free(mem);
            return status;
        }
