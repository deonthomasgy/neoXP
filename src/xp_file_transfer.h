// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "files.h"
#include <cstdio>
#include <cstring>

// XP's copy engine works exclusively on guest paths. Keep a previous target
// in place until all writes, metadata and progress callbacks have succeeded.
namespace XpTransfer {
inline unsigned Temporary(Files::Store &store, const char *target, char (&path)[260], unsigned first) {
    const char *leaf = std::strrchr(target,'\\');
    if (!leaf) return 123;
    const auto start = unsigned(leaf+1-target);
    if (start+12 >= sizeof path) return 206;
    std::memcpy(path,target,start);
    for (unsigned i=first; i<first+256; ++i) {
        std::snprintf(path+start,sizeof path-start,"~xp%05X.tmp",i);
        unsigned node = 0;
        const unsigned error = store.Lookup(path,node);
        if (error == 2) return 0;
        if (error) return error;
    }
    return 80;
}

template <class Progress>
unsigned Copy(Files::Session &fs, const char *source, const char *dest, bool failIfExists,
              Progress progress) {
    char from[260]{}, to[260]{}, temp[260]{}, backup[260]{};
    unsigned error = fs.FullPath(source,from);
    if (!error) error = fs.FullPath(dest,to);
    if (error) return error;
    unsigned src = 0, dst = 0;
    if ((error = fs.store.Lookup(from,src))) return error;
    const auto *node = fs.store.Get(src);
    if (!node || node->attributes & 16) return 5;
    const unsigned size = node->size, attrs = node->attributes;
    const auto writeTime = node->times[2];
    const unsigned exists = fs.store.Lookup(to,dst);
    if (exists && exists != 2) return exists;
    const bool replace = !exists;
    const char *work = to;
    unsigned long long identity = 0;
    if (replace) {
        if (src == dst || failIfExists) return 80;
        const auto *old = fs.store.Get(dst);
        if (!old || (old->attributes & 17) || (old->attributes & ~attrs & 6)) return 5;
        identity = old->identity;
        if ((error = Temporary(fs.store,to,temp,0)) || (error = Temporary(fs.store,to,backup,256))) return error;
        work = temp;
    }
    unsigned input = 0, output = 0, status = 0;
    if ((error = fs.Open(from,1,1,3,0,input,status))) return error;
    error = fs.Open(work,2,0,1,0,output,status);
    if (error) { fs.Close(input); return error; }
    // The stream-switch notification comes first, followed by an update
    // after each chunk. A callback can cancel even before the first write.
    bool stop = false;
    unsigned total = 0;
    auto update = [&](unsigned reason) {
        const unsigned response = progress(size,total,reason,input,output);
        if (response == 1 || response == 2) {
            stop = response == 2;
            error = 1235; // ERROR_REQUEST_ABORTED
        }
    };
    update(1);
    unsigned char buffer[8192];
    while (total < size && !error) {
        const unsigned want = size-total < sizeof buffer ? size-total : unsigned(sizeof buffer);
        unsigned got = 0, written = 0;
        error = fs.Read(input,buffer,want,got);
        if (!error && !got) error = 1117;
        if (!error) error = fs.Write(output,buffer,got,written);
        if (!error && written != got) error = 112;
        if (!error) { total += got; update(0); }
    }
    if (!error) error = fs.SetTime(output,2,writeTime);
    fs.Close(output);
    fs.Close(input);
    if (!error) error = fs.store.Attributes(work,attrs);
    if (!error && replace) {
        // A message loop in the progress callback may have replaced the
        // destination. Never overwrite an item the caller did not approve.
        if (fs.store.Lookup(to,dst) || fs.store.Get(dst)->identity != identity) error = 80;
        else if (!(error = fs.store.Rename(to,backup))) {
            error = fs.store.Rename(work,to);
            if (error) fs.store.Rename(backup,to);
            else fs.store.Remove(backup,false);
        }
    }
    if (error && (!stop || replace)) {
        fs.store.Attributes(work,attrs & ~1u);
        fs.store.Remove(work,false);
    }
    return error;
}
} // namespace XpTransfer
