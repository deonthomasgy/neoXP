// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise selected XP font deletion without a Windows installation.
#include "gdi.h"
#include <cassert>
#include <cstdio>

int main()
{
    // A synthetic Windows 2.x FNT with one glyph.
    unsigned char glyph[130] = {};
    glyph[1] = 2;
    glyph[2] = sizeof glyph;
    glyph[0x58] = 8;
    glyph[118] = 8;
    glyph[120] = 122;
    Gdi::SetDefaultFont(glyph, sizeof glyph);
    const auto first = Gdi::CreateCompatibleDC();
    const auto second = Gdi::CreateCompatibleDC();
    assert(first && second);
    const auto baseline = Gdi::LiveObjects();
    for (unsigned i = 0; i < 128; ++i) {
        const auto font = Gdi::CreateFontMemory(glyph, sizeof glyph);
        assert(font && !Gdi::DeferFontDeletion(font));
        const auto a = Gdi::SelectObject(first, font);
        const auto b = Gdi::SelectObject(second, font);
        assert(a && b && !Gdi::DeferFontDeletion(a));
        assert(Gdi::SaveDC(first) == 1);
        assert(!Gdi::DeleteObject(font)); // Existing 9x behavior.
        assert(Gdi::DeferFontDeletion(font));
        assert(Gdi::SelectObject(first, a) == font);
        assert(Gdi::SelectObject(second, b) == font);
        assert(Gdi::ObjectExists(font)); // The saved state is the last holder.
        assert(Gdi::RestoreDC(first, -1));
        assert(Gdi::SelectedFont(first).data == Gdi::FontObjectFont(font).data);
        assert(Gdi::SelectedFont(first).Height() == 8);
        assert(Gdi::SelectObject(first, a) == font);
        assert(!Gdi::ObjectExists(font) && Gdi::LiveObjects() == baseline);
        // A recycled slot cannot inherit the previous object's deletion.
        const auto next = Gdi::CreateFontMemory(glyph, sizeof glyph);
        assert(next && next != font && Gdi::SelectObject(first, next) == a);
        assert(Gdi::SelectObject(first, a) == next);
        assert(Gdi::ObjectExists(next) && Gdi::DeleteObject(next));
    }
    const auto font = Gdi::CreateFontMemory(glyph, sizeof glyph);
    assert(font && Gdi::SelectObject(first, font) && Gdi::SelectObject(second, font));
    assert(Gdi::DeferFontDeletion(font));
    assert(Gdi::DeleteDC(first) && Gdi::ObjectExists(font));
    assert(Gdi::DeleteDC(second) && !Gdi::ObjectExists(font));
    Gdi::ShutdownBitmaps();
    assert(!Gdi::LiveObjects());
    Gdi::SetDefaultFont(nullptr, 0);
    puts("PASS XP deferred font deletion, saved states, DC teardown and handle reuse");
}
