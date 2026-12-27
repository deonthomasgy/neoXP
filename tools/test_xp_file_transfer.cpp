// SPDX-License-Identifier: GPL-2.0-or-later
#include "xp_file_transfer.h"
#include "volume.h"
#include <cassert>
#include <cstdio>
#include <cstring>

// The file has no read-only attribute. The medium itself is sealed.
// None of the provider's mutating entry points should ever be reached.
struct Disc : Volume::Backend {
    bool Find(const char *path, Volume::Entry &out) override {
        if (std::strcmp(path,"D:\\disc.bin")) return false;
        std::strcpy(out.name,"disc.bin");
        out.attributes = 32;
        out.size = 4;
        return true;
    }
    bool Child(const char *, unsigned index, Volume::Entry &out) override {
        return !index && Find("D:\\disc.bin",out);
    }
    unsigned Read(const char *, unsigned off, void *p, unsigned size, unsigned &done) override {
        done = off >= 4 ? 0 : size < 4-off ? size : 4-off;
        if (done) std::memcpy(p,&"disc"[off],done);
        return 0;
    }
    unsigned Write(const char *,unsigned,const void *,unsigned,unsigned &) override { assert(false); }
    unsigned Resize(const char *,unsigned) override { assert(false); }
    unsigned Create(const char *,unsigned,bool,Volume::Entry &) override { assert(false); }
    unsigned Remove(const char *,bool,bool) override { assert(false); }
    unsigned Rename(const char *,const char *) override { assert(false); }
    unsigned SetAttributes(const char *,unsigned) override { assert(false); }
    unsigned SetTimes(const char *,const Files::TimeStamp *) override { assert(false); }
    void Space(unsigned long long &total,unsigned long long &free) override { total=4; free=0; }
    const char *Label() override { return "Test"; }
    bool SetLabel(const char *) override { assert(false); }
    unsigned Serial() override { return 1; }
    void Flush() override {}
    const char *Description() const override { return "Test disc"; }
};

int main() {
    Disc disc;
    Volume::Mount('D',&disc,Volume::Cdrom,false);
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
    assert(copy("D:\\copy.bin",true)==19 && !calls && missing("D:\\copy.bin"));
    unsigned sealed = 0;
    assert(fs.OpenForDelete("D:\\disc.bin",0,3,false,sealed)==19);
    assert(drive.Remove("D:\\disc.bin",false)==19);
    assert(!XpTransfer::Copy(fs,"D:\\disc.bin","C:\\from-disc.bin",true,
        [](unsigned,unsigned,unsigned,unsigned,unsigned) { return 0u; }));
    assert(match("D:\\disc.bin","disc",4) && match("C:\\from-disc.bin","disc",4));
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
    // XP tests whether deletion is permitted by setting and clearing
    // FileDispositionInformation on the *same* handle before its move.
    unsigned file = 0, other = 0, status = 0;
    assert(!fs.Open(src,1,3,3,0,file,status));
    assert(fs.SetDisposition(file,true)==5);
    assert(fs.OpenForDelete(src,0,3,false,other)==32);
    assert(!fs.Close(file) && match(src,bytes,sizeof bytes));
    assert(!drive.Attributes(src,1));
    assert(!fs.OpenForDelete(src,0,3,false,file));
    assert(fs.SetDisposition(file,true)==5 && !fs.Close(file));
    assert(match(src,bytes,sizeof bytes) && !drive.Attributes(src,32));
    assert(!fs.OpenForDelete(src,0,3,false,file));
    assert(!fs.SetDisposition(file,true));
    assert(fs.Open(src,1,3,3,0,other,status)==32);
    assert(!fs.SetDisposition(file,false) && !fs.Close(file));
    assert(fs.SetDisposition(file,true)==6 && match(src,bytes,sizeof bytes));
    assert(!fs.OpenForDelete(src,0,3,false,file));
    assert(!fs.Duplicate(file,fs,0,true,false,other));
    assert(!fs.SetDisposition(file,true) && !fs.Close(file) && match(src,bytes,sizeof bytes));
    assert(!fs.Close(other) && missing(src));
    const char dir[] = "C:\\Disposable";
    assert(!drive.MakeDirectory(dir));
    const char child[] = "C:\\Disposable\\child.bin";
    assert(!drive.Seed(child,bytes,sizeof bytes));
    assert(!fs.OpenForDelete(dir,0,3,true,file));
    assert(fs.SetDisposition(file,true)==145 && !fs.Close(file));
    assert(match(child,bytes,sizeof bytes) && !drive.Remove(child,false));
    assert(fs.Open(dir,0,3,3,0,file,status)==5 && fs.OpenForDelete(dir,0,3,false,file)==5);
    assert(!fs.OpenForDelete(dir,0,3,true,file));
    assert(!fs.SetDisposition(file,true) && !fs.SetDisposition(file,false));
    assert(!fs.Close(file) && !missing(dir));
    assert(!fs.OpenForDelete(dir,0,3,true,file));
    assert(!fs.SetDisposition(file,true) && !fs.Close(file) && missing(dir));
    assert(fs.OpenForDelete("C:\\",0,3,true,file)==5);
    puts("PASS XP file and directory dispositions, read-only, sharing, cancel and final close");
}
