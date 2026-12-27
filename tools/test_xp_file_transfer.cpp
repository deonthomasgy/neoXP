// SPDX-License-Identifier: GPL-2.0-or-later
#include "xp_file_transfer.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main() {
    Files::Store drive;
    Files::Session fs(drive);
    assert(!drive.MakeDirectory("C:\\My Documents"));
    const char src[] = "C:\\transfer.bin", target[] = "C:\\My Documents\\A copy.bin";
    unsigned char bytes[23456];
    for (unsigned i=0; i<sizeof bytes; ++i) bytes[i] = (i*37 + 23) % 251;
    assert(!drive.Seed(src,bytes,sizeof bytes));
    auto match = [&](const char *name, const void *data, unsigned size) {
        unsigned id = 0;
        return !drive.Lookup(name,id) && drive.Get(id)->size == size &&
               !std::memcmp(data,drive.Bytes(id),size);
    };
    auto missing = [&](const char *name) {
        unsigned id = 0;
        return drive.Lookup(name,id)==2;
    };
    unsigned calls = 0, completed = 0, interrupt = 0, response = 0;
    auto copy = [&](const char *name, bool fail, unsigned at = 0, unsigned code = 1) {
        calls = completed = 0;
        interrupt = at;
        response = code;
        return XpTransfer::Copy(fs,src,name,fail,
            [&](unsigned size, unsigned done, unsigned reason, unsigned input, unsigned output) {
                assert(input && output && size == sizeof bytes);
                assert(!calls ? reason==1 && !done : !reason && done>completed && done<=size);
                ++calls;
                completed = done;
                return calls==interrupt ? response : 0u;
            });
    };
    assert(copy(src,false)==80 && !calls);
    assert(copy(target,true,1)==1235 && missing(target));
    assert(copy(target,true,2)==1235 && missing(target));
    assert(copy(target,true,2,2)==1235 && match(target,bytes,8192));
    assert(copy(target,true)==80 && !calls && match(target,bytes,8192));
    assert(copy(target,false,3)==1235 && match(target,bytes,8192));
    assert(missing("C:\\My Documents\\~xp00000.tmp"));
    assert(!drive.Attributes(target,1));
    assert(copy(target,false)==5 && !calls && match(target,bytes,8192));
    assert(!drive.Attributes(target,32));
    assert(!drive.Seed("C:\\My Documents\\~xp00000.tmp","untouched",9));
    assert(!copy(target,false) && completed==sizeof bytes);
    assert(match("C:\\My Documents\\~xp00000.tmp","untouched",9));
    assert(missing("C:\\My Documents\\~xp00001.tmp") && missing("C:\\My Documents\\~xp00100.tmp"));
    assert(match(target,bytes,sizeof bytes));
    assert(!copy("C:\\named.bin",true) && match("C:\\named.bin",bytes,sizeof bytes));
    assert(match(src,bytes,sizeof bytes));
    puts("PASS XP file copy, progress, collision, cancellation, read-only target and replacement");
}
