// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string.h>

namespace FilePattern
{
// '*' and '?' as such: '?' takes exactly one character, '*' any number,
// dots included.
inline bool MatchPlain(const char *pattern, const char *name)
{
    auto Fold = [](unsigned c) { return c >= 'a' && c <= 'z' ? c - 32 : c; };
    const char *star = nullptr, *retry = nullptr;
    while (*name)
    {
        if (*pattern == '?' || Fold((unsigned char)*pattern) == Fold((unsigned char)*name))
            ++pattern, ++name;
        else if (*pattern == '*')
            star = pattern++, retry = name;
        else if (star)
            pattern = star + 1, name = ++retry;
        else
            return false;
    }
    while (*pattern == '*')
        ++pattern;
    return !*pattern;
}
// A pattern and a name as Windows 98 compares them (measured with
// FindFirstFileA on Windows 98 SE, docs/FILE-SEARCH.md).
inline bool Match(const char *pattern, const char *name)
{
    if (!strcmp(pattern, "*.*"))
        pattern = "*";
    // A DOS search ending in its only dot requests an empty extension.
    // FAT's literal directory entries participate in '*.' as well.
    const char *dot = strchr(pattern, '.');
    if (dot && !dot[1] && (strchr(pattern, '*') || strchr(pattern, '?')))
    {
        if (!strcmp(pattern, "*.") && (!strcmp(name, ".") || !strcmp(name, ".."))) return true;
        if (strchr(name, '.')) return false;
        char base[256];const unsigned length=dot-pattern;
        if (length>=sizeof base)return false;
        memcpy(base,pattern,length);base[length]=0;
        return MatchPlain(base,name);
    }
    if (MatchPlain(pattern, name))
        return true;
    // Two DOS rules for a name without an extension: "NAME.*" finds NAME
    // ("D*.*" finds the folder DC0 the Recycle Bin keeps), and one last '?'
    // may stand for no character ("DC0?" finds DC0, "DC0??" does not).
    if (strchr(name, '.'))
        return false;
    const size_t length = strlen(pattern);
    char base[256];
    if (length < 1 || length > sizeof base)
        return false;
    if (length >= 2 && pattern[length - 2] == '.' && pattern[length - 1] == '*')
    {
        memcpy(base, pattern, length - 2); base[length - 2] = 0;
        return MatchPlain(base, name);
    }
    if (pattern[length - 1] == '?')
    {
        memcpy(base, pattern, length - 1); base[length - 1] = 0;
        return MatchPlain(base, name);
    }
    return false;
}
} // namespace FilePattern
