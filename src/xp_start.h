// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace XpStart
{
enum class Action { None, Folder, ControlPanel, Printers, Help, Search, Run };
struct Place {
    unsigned icon = 0;
    const char *module = "C:\\WINDOWS\\system32\\shell32.dll";
    Action command = Action::None;
};

// An XP DV2 places item has a descriptor in Explorer's image. Its
// first DWORD is a CSIDL or a pointer to a shell namespace name.
// Reject other layouts, including the unrelated pinned-items list.
template<class Reader>
Place Resolve(unsigned entry, unsigned image, unsigned bytes, Reader read)
{
    unsigned data[7] = {}, key = 0;
    auto inImage = [&](unsigned p, unsigned size) {
        return p >= image && size <= bytes && p - image <= bytes - size && p <= ~0u - (size - 1);
    };
    if (!entry || !read(entry, data, sizeof data) || data[2] != ~0u ||
        !inImage(data[6], 4) || !read(data[6], &key, 4)) return {};

    constexpr const char *docs = "C:\\WINDOWS\\system32\\mydocs.dll";
    switch (key) {
    case 3: return {137, Place{}.module, Action::ControlPanel};        // Control Panel
    case 4: return {138, Place{}.module, Action::Printers};        // Printers
    case 5: return {100, docs, Action::Folder};  // My Documents
    case 8: return {21};         // Recent Documents
    case 13: return {237, Place{}.module, Action::Folder}; // My Music
    case 17: return {100, nullptr, Action::Folder}; // My Computer (Explorer's own icon)
    case 39: return {101, docs, Action::Folder}; // My Pictures
    }

    // Only these three XP namespace commands need local handling.
    // Compare the entire CLSID, independent of the user's UI language.
    constexpr char16_t shell[] = u"::{2559a1f0-21d7-11d4-bdaf-00c04f60b9f0}";
    char16_t name[sizeof shell / 2];
    if (!inImage(key, sizeof name) || !read(key, name, sizeof name)) return {};
    for (unsigned i = 0; i < sizeof name / 2; ++i) {
        if (i == 10) continue;
        char16_t c = name[i];
        if (c >= 'A' && c <= 'F') c += 'a' - 'A';
        if (c != shell[i]) return {};
    }
    Place place;
    switch (name[10]) {
    case '0': place.icon = 23; place.command = Action::Search; break;
    case '1': place.icon = 24; place.command = Action::Help; break;
    case '3': place.icon = 25; place.command = Action::Run; break;
    }
    return place;
}
}
