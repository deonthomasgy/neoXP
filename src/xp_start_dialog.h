// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "file_match.h"
#include "files.h"
#include <cstdio>
#include <string>
#include <strings.h>
#include <vector>

namespace XpStart
{
// Standalone has the installed XP Tour, but no IE Help Center or indexing
// service. These dialogs use the normal guest USER controls and keyboard
// manager. Their data comes exclusively from the mounted guest drive.
constexpr char HelpTitle[] = "Help and Support - Windows XP Tour";
constexpr char SearchTitle[] = "Search Results";
enum Control : unsigned { SearchButton = 1, CloseButton, OpenButton, Query, Directory, List, Status, Text,
                          QueryLabel, DirectoryLabel, Subfolders };

// Only called for a successful Explorer launch of the installed Notepad.
// Its XP file verb may leave spaces unquoted. A shortcut may instead have
// a relative argument and its own working folder. Never guess a file from
// separate switches, a device path, a missing file or an external volume.
inline bool RecentDocument(Files::Session &files, const std::string &line, const char *folder,
                           char (&path)[260])
{
    const auto start = line.find_first_not_of(" \t");
    if (start == std::string::npos) return false;
    const auto quoted = line[start] == '"';
    auto end = quoted ? line.find('"',start+1) : line.find_first_of(" \t",start);
    if (end == std::string::npos) return false;
    if (quoted) ++end;
    if (end == line.size() || (line[end] != ' ' && line[end] != '\t')) return false;
    auto first = line.find_first_not_of(" \t",end);
    if (first == std::string::npos) return false;
    end = line.find_last_not_of(" \t")+1;
    if (line[first] == '"') {
        if (end-first < 3 || line[end-1] != '"') return false;
        ++first;
        --end;
    }
    if (end-first >= sizeof path) return false;
    auto name = line.substr(first,end-first);
    if (name.empty() || name.find_first_of("\"*?<>|\r\n") != std::string::npos) return false;
    if (name.size() < 2 || name[1] != ':') {
        if (name[0] == '\\' || name[0] == '/' || name[0] == '-') return false;
        if (folder && *folder) name = std::string(folder) + "\\" + name;
    }
    if (name.size() >= sizeof path || files.FullPath(name.c_str(),path) || path[0] != 'C') return false;
    const auto ext = strrchr(path,'.');
    if (!ext || (strcasecmp(ext,".txt") && strcasecmp(ext,".log") &&
                 strcasecmp(ext,".ini") && strcasecmp(ext,".inf"))) return false;
    unsigned node = 0;
    if (files.store.Lookup(path,node)) return false;
    const auto *file = files.store.Get(node);
    return file && !(file->attributes & (2|4|16|0x400));
}

inline std::vector<unsigned char> DialogTemplate(bool help, bool pane=false)
{
    std::vector<unsigned char> data;
    auto word = [&](unsigned n) { data.push_back(n & 255); data.push_back(n >> 8); };
    auto dword = [&](unsigned n) { word(n); word(n >> 16); };
    auto text = [&](const char *p) { while (*p) word(static_cast<unsigned char>(*p++)); word(0); };
    unsigned count = 0;
    auto item = [&](unsigned atom, unsigned id, unsigned style, const char *label,
                    unsigned x, unsigned y, unsigned w, unsigned h) {
        while (data.size() % 4) data.push_back(0);
        dword(0x50000000 | style); // WS_CHILD | WS_VISIBLE
        dword(0);
        word(x); word(y); word(w); word(h); word(id);
        word(0xffff); word(atom); text(label); word(0);
        ++count;
    };
    // The search band is a child of Explorer's embedded browser area.
    // Standalone windows opened from Start have a caption and system menu.
    dword(pane ? 0x52000440 : 0x80ca0a40);
    dword(pane ? 0x10000 : 0); // WS_EX_CONTROLPARENT
    word(0); word(0); word(0); word(pane ? 120 : 396); word(232);
    word(0); word(0);
    text(pane ? "Search" : help ? HelpTitle : SearchTitle);
    word(8); text(pane ? "Tahoma" : "MS Sans Serif");
    constexpr unsigned button = 128, edit = 129, label = 130, list = 131;
    if (pane) {
        item(label,QueryLabel,0,"All or part of the file &name",5,6,110,10);
        item(edit,Query,0x00810080,"",5,18,110,14);
        item(label,DirectoryLabel,0,"&Look in",5,37,110,10);
        item(edit,Directory,0x00810080,"C:\\",5,49,110,14);
        item(button,SearchButton,0x10001,"&Search",5,68,52,16);
        item(button,OpenButton,0x10000,"&Open",63,68,52,16);
        item(label,Status,0,"",5,89,110,20);
        item(list,List,0x00b10101,"",5,112,110,98);
        item(button,Subfolders,0x10003,"Search s&ubfolders",5,212,110,14);
    } else if (help) {
        item(label,0xffff,0,"&Topics",9,9,109,10);
        item(label,Status,0x80,"",134,9,253,10);
        item(list,List,0x00a10101,"",9,23,118,179);
        item(edit,Text,0x00a10844,"",134,23,253,179); // multiline, read-only
    } else {
        item(label,0xffff,0,"All or part of the file &name",9,8,187,10);
        item(edit,Query,0x00810080,"",9,21,187,14);
        item(label,0xffff,0,"&Look in",202,8,124,10);
        item(edit,Directory,0x00810080,"C:\\",202,21,124,14);
        item(button,SearchButton,0x10001,"&Search",332,20,55,16);
        item(list,List,0x00a10101,"",9,43,378,141);
        item(label,Status,0x80,"Enter a file name or a pattern such as *.txt.",9,190,378,14);
        item(button,OpenButton,0x10000,"&Open",271,208,55,16);
    }
    if (!pane) item(button,CloseButton,help ? 0x10001 : 0x10000,"Close",332,208,55,16);
    data[8] = count;
    return data;
}

struct Search {
    // A MAX_PATH name cannot contain more than 129 nonempty components.
    static constexpr unsigned MaxDepth = 130, MaxMatches = 500;
    struct Folder { unsigned node, cursor; } stack[MaxDepth]{};
    unsigned depth = 0, matches = 0;
    char pattern[260]{};
    unsigned truncated = 0, recursive = 1;

    bool Valid() const {
        return depth <= MaxDepth && matches <= MaxMatches && memchr(pattern,0,sizeof pattern);
    }

    bool Begin(Files::Session &files, const char *root, const char *query, bool descend=true) {
        char path[260]{};
        unsigned node = 0;
        if (!root || (root[0] != 'C' && root[0] != 'c') || root[1] != ':' ||
            (root[2] != '\\' && root[2] != '/') || files.FullPath(root,path) ||
            files.store.Lookup(path,node) || !files.store.Get(node) || !(files.store.Get(node)->attributes & 16) ||
            !query || strlen(query) > sizeof pattern - 3 || strpbrk(query,"\\/:|\"<>")) return false;
        *this = {};
        recursive = descend;
        stack[depth++] = {node,0};
        // Plain words match any part of the long name. Explicit wildcards
        // use the same rules as FindFirstFile in the guest file service.
        snprintf(pattern,sizeof pattern,strpbrk(query,"*?") ? "%s" : "*%s*",query);
        return true;
    }

    template<class Add>
    void Next(Files::Store &store, Add add) {
        // Bound both populated directories and entries per dispatch so the
        // dialog can stop a large search and the desktop keeps processing input.
        for (unsigned budget=256, directories=12; depth && budget && directories; --budget) {
            auto &dir = stack[depth-1];
            if (!dir.cursor) --directories;
            unsigned node = 0;
            if (store.EnumerateNext(dir.node,dir.cursor,node)) { --depth; continue; }
            const auto *file = store.Get(node);
            if (!file || (file->attributes & (2|4|0x400))) continue; // hidden, system, reparse point
            if (recursive && (file->attributes & 16) && depth < MaxDepth) stack[depth++] = {node,0};
            if (!FilePattern::Match(pattern,file->name)) continue;
            char path[260]{};
            if (!store.Path(node,path)) continue;
            if (matches >= MaxMatches || !add(path)) {
                depth = 0;
                truncated = true;
                return;
            }
            ++matches;
        }
    }
};

// XP's offline Tour is a set of local static lessons. Read only the text
// of the lesson, never its scripts, external resources or navigation links.
struct Topic {
    std::string title, body;

    bool Parse(const std::string &page) {
        title.clear();
        body.clear();
        constexpr char header[] = "CLASS=\"body_header\"";
        const auto p = page.find(header);
        if (p == std::string::npos) return false;
        const auto begin = page.find('>',p), end = page.find("</P>",begin);
        if (end == std::string::npos || end-begin > 256) return false;
        const auto first = page.find_first_not_of(" \r\n\t",begin+1);
        if (first >= end) return false;
        title = page.substr(first,page.find_last_not_of(" \r\n\t",end-1)+1-first);
        const auto text = page.find("CLASS=\"body_text\"", end);
        const auto start = page.find('>',text), stop = page.find("<A ",start);
        if (start == std::string::npos || stop == std::string::npos || stop-start > 8192) return false;
        bool space = false;
        for (auto i=start+1; i < stop;) {
            unsigned char ch = page[i++];
            if (ch=='<') {
                const auto next = page.find('>',i);
                if (next >= stop) return false;
                if (!page.compare(i,2,"LI") || !page.compare(i,2,"BR")) {
                    const bool bullet = page[i]=='L';
                    if (!body.empty() && (body.back()!='\n' || !bullet)) body += "\r\n";
                    if (bullet) body += "  - ";
                    space = false;
                }
                i = next+1;
                continue;
            }
            if (ch=='&') {
                if (!page.compare(i,5,"nbsp;")) { ch = ' '; i+=5; }
                else if (!page.compare(i,6,"mdash;")) { ch = 0x97; i+=6; }
                else if (!page.compare(i,4,"reg;")) { ch = 0xae; i+=4; }
                else if (!page.compare(i,4,"amp;")) i+=4;
            }
            if (ch <= 32 || ch == 0xa0) { space = true; continue; }
            if (space && !body.empty() && body.back()!='\n' && body.back()!=' ') body += ' ';
            body += char(ch);
            space = false;
        }
        return !body.empty();
    }

    inline static constexpr const char *Lessons[] = {
        "start_desktop", "start_icons", "start_taskbar", "start_menu", "start_files",
        "start_windows", "start_control", "start_ending", "safe_easier", "safe_faster",
        "safe_better", "unlock_built", "unlock_optimized", "connected_networks",
        "connected_multiple", "connected_wizard", "connected_data", "best_road",
        "best_robust", "best_secure"
    };
    static constexpr unsigned Count = sizeof Lessons/sizeof *Lessons;
    bool Read(Files::Session &files, unsigned index) {
        if (index >= Count) return false;
        char path[160];
        snprintf(path,sizeof path,"C:\\WINDOWS\\Help\\Tours\\htmlTour\\%s.htm",Lessons[index]);
        unsigned node = 0;
        if (files.store.Lookup(path,node)) return false;
        const auto *file = files.store.Get(node);
        if (!file || (file->attributes & 16) || !file->size || file->size > 65536) return false;
        const auto *data = files.store.Bytes(node);
        return data && Parse(std::string(reinterpret_cast<const char *>(data),file->size));
    }
};
}
