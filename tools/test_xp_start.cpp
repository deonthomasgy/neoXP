// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic Explorer descriptors. No guest executables or assets required.
#include "xp_start.h"
#include "xp_shortcut.h"
#include <cassert>
#include <cstring>
#include <initializer_list>

int main()
{
    using XpStart::Action;
    unsigned char memory[512] = {};
    auto read = [&](unsigned p, void *out, unsigned bytes) {
        if (p >= sizeof memory || bytes > sizeof memory - p) return false;
        memcpy(out, memory + p, bytes);
        return true;
    };
    auto write = [&](unsigned p, unsigned value) {
        memcpy(memory + p, &value, 4);
    };
    constexpr unsigned entry = 32, image = 128, descriptor = 192, text = 256;
    auto resolve = [&] { return XpStart::Resolve(entry, image, 384, read); };
    write(entry + 8, ~0u);
    write(entry + 24, descriptor);
    struct Fixture { unsigned folder, icon; };
    for (const auto &pair : {Fixture{3,137}, {4,138}, {5,100}, {8,21}, {13,237}, {17,100}, {39,101}}) {
        write(descriptor, pair.folder);
        const auto place = resolve();
        const bool opens = pair.folder == 5 || pair.folder == 13 || pair.folder == 17 || pair.folder == 39;
        assert(place.icon == pair.icon && place.command == (opens ? Action::Folder : Action::None));
        if (pair.folder == 17) assert(!place.module);
        else if (pair.folder == 5 || pair.folder == 39) assert(strstr(place.module, "mydocs.dll"));
        else assert(strstr(place.module, "shell32.dll"));
    }

    write(descriptor, text);
    constexpr char16_t clsid[] = u"::{2559A1F0-21D7-11d4-BdAF-00C04F60B9F0}";
    memcpy(memory + text, clsid, sizeof clsid);
    assert(resolve().command == Action::Search && resolve().icon == 23);
    memory[text + 20] = '1';
    assert(resolve().command == Action::Help && resolve().icon == 24);
    memory[text + 20] = '3';
    assert(resolve().command == Action::Run && resolve().icon == 25);
    memory[text + 20] = '2'; // Windows Security has no equivalent here.
    assert(!resolve().icon && resolve().command == Action::None);
    memory[text + 20] = '3';
    memory[text + 36] = '9'; // Same prefix as Run, different CLSID.
    assert(resolve().command == Action::None);
    memcpy(memory + text, clsid, sizeof clsid);
    assert(!XpStart::Resolve(entry, image, text + sizeof clsid - image - 1, read).icon);
    assert(!XpStart::Resolve(~0u, image, 384, read).icon);
    write(entry + 8, 0); // Pinned item, not a shell namespace entry.
    assert(!resolve().icon);
    write(entry + 8, ~0u);
    write(entry + 24, image - 4);
    write(image - 4, 3);
    assert(!resolve().icon);
    write(entry + 24, ~0u - 1);
    assert(!resolve().icon);

    // Match shell copies by the entire item list, independently of row
    // order. The right-hand namespace list must never activate a pin.
    using namespace XpShortcut;
    IdList pins[Count]{};
    const unsigned char pidl[] = {4,0,1,2,5,0,3,4,5,0,0};
    memcpy(memory + 320,pidl,sizeof pidl);
    assert(pins[3].Read(320,read));
    memcpy(memory + 352,pidl,sizeof pidl);
    write(entry+20,352);
    assert(!FromItem(entry,pins,read));
    write(entry+8,0);
    assert(FromItem(entry,pins,read) == Installed+3);
    memory[360] ^= 1;
    assert(!FromItem(entry,pins,read));
    memory[352] = 1;
    assert(!FromItem(entry,pins,read));
    assert(!pins[3].Read(~0u-1,read) && !pins[3].size);

    // A synthetic local Shell Link with an ID list and an ANSI LinkInfo.
    memset(memory,0,sizeof memory);
    write(0,76);
    write(4,0x00021401);
    write(12,0xc0);
    write(16,0x46000000);
    write(20,3);
    write(76,2);
    constexpr char path[] = "C:\\Example\\example.exe";
    constexpr unsigned info = 80, length = 45 + sizeof path + 1, end = info + length;
    write(info,length);
    write(info+4,28);
    write(info+8,1);
    write(info+12,28);
    write(info+16,45);
    write(info+24,length-1);
    memcpy(memory+info+45,path,sizeof path);
    assert(LocalTarget(memory,end,path));
    assert(!LocalTarget(memory,end,"C:\\Example\\other.exe"));
    for (unsigned n=0; n<end; ++n) assert(!LocalTarget(memory,n,path));
    write(20,0x23); // command arguments
    assert(!LocalTarget(memory,end,path));
    write(20,3);
    write(info+8,2); // network target
    assert(!LocalTarget(memory,end,path));
    write(info+8,1);
    write(info+16,~0u);
    assert(!LocalTarget(memory,end,path));
    write(info+16,45);
    write(info,~0u);
    assert(!LocalTarget(memory,end,path));
}
