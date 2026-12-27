// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../src/user.h"
#include <string>

namespace HostInput {
// A script point X,Y@/Frame/View/List follows the chain of visible
// descendant classes. This keeps clicks relative to the actual file view when
// the guest shows or hides a navigation pane or moves a folder window.
inline unsigned ChildAnchor(const std::string &path)
{
    if (path.empty() || path.front() != '/') return 0;
    unsigned parent = 0;
    for (size_t at = 1; at < path.size();) {
        const auto end = path.find('/',at);
        const auto name = path.substr(at,end-at);
        if (name.empty()) return 0;
        unsigned handles[User::WindowCapacity], count = 0, child = 0;
        if (!User::WindowSnapshot(parent,handles,User::WindowCapacity,count)) return 0;
        for (unsigned i = 0; i < count && !child; ++i) {
            char klass[256] = {};
            User::GetClassName(handles[i],klass,sizeof klass);
            if (name == klass && User::IsVisible(handles[i])) child = handles[i];
        }
        if (!child || end == std::string::npos) return child;
        parent = child;
        at = end+1;
    }
    return 0;
}
}
