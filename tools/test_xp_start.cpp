// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic Explorer descriptors. No guest executables or assets required.
#include "xp_start.h"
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
        assert(place.icon == pair.icon && place.command == Action::None);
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
}
