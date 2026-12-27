// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise XP common controls' drawing paths without a Windows installation.
#include "gdi.h"
#include "gdi_alpha.h"
#include "gdi_world.h"
#include <cassert>
#include <cstdio>
#include <limits>

static void task_pane_translation()
{
    using namespace Gdi;
    const auto before = LiveObjects();
    const auto dc = CreateCompatibleDC();
    WorldTransform move{1,0,0,1,12,-3}, current{};
    assert(dc && !ModifyWorldTransform(dc,move,4));
    assert(SetGraphicsMode(dc,2)==1 && SaveDC(dc)==1);
    assert(SetViewportOrgEx(dc,3,7) && ModifyWorldTransform(dc,move,4));
    assert(!SetGraphicsMode(dc,1));
    RECT item{7,1,15,9};
    assert(DeviceRect(dc,item));
    assert(item.left==22 && item.top==5 && item.right==30 && item.bottom==13);
    assert(LogicalRect(dc,item));
    assert(item.left==7 && item.top==1 && item.right==15 && item.bottom==9);
    assert(ModifyWorldTransform(dc,move,2) && ModifyWorldTransform(dc,move,3));
    assert(GetWorldTransform(dc,current) && current.x==36 && current.y==-9);
    move.x = std::numeric_limits<float>::quiet_NaN();
    assert(!ModifyWorldTransform(dc,move,4));
    move.x = 0.5f;
    assert(!ModifyWorldTransform(dc,move,3));
    move.x = 32767;
    assert(!ModifyWorldTransform(dc,move,2));
    move.xy = 1;
    assert(!ModifyWorldTransform(dc,move,4));
    assert(GetWorldTransform(dc,current) && current.x==36 && current.y==-9);
    assert(ModifyWorldTransform(dc,{},1) && SetGraphicsMode(dc,1)==2);
    assert(RestoreDC(dc,-1) && SetGraphicsMode(dc,1)==2);
    assert(GetWorldTransform(dc,current) && !current.x && !current.y);
    assert(DeviceRect(dc,item) && item.left==7 && item.top==1);
    assert(DeleteDC(dc) && LiveObjects()==before);
    puts("PASS XP task pane world origin, inverse, invalid transforms and saved DC");
}

static void alpha_blend()
{
    using namespace Gdi;
    const auto before = LiveObjects();
    // A premultiplied strip, including translucent red over opaque blue.
    unsigned source[] = {0, 0x80800000, 0xff11a853};
    unsigned target[12];
    for (auto &pixel : target) pixel=0xff0000ff;
    const auto src = CreateSurfaceDC({reinterpret_cast<unsigned char *>(source),3,1,12,32});
    const auto dst = CreateSurfaceDC({reinterpret_cast<unsigned char *>(target),6,2,24,32});
    constexpr unsigned perPixel = 0x01ff0000;
    assert(src && dst);
    assert(SaveDC(dst)==1 && IntersectClipRect(dst,1,0,5,1)>1);
    assert(AlphaBlend(dst,0,0,6,2,src,0,0,3,1,perPixel));
    for (unsigned i=0;i<12;++i) {
        const unsigned expected = i==4 ? 0xff11a853 : (i==2 || i==3) ? 0xff80007f : 0xff0000ff;
        assert(target[i]==expected);
    }
    assert(RestoreDC(dst,-1));
    assert(AlphaBlend(dst,-1,1,3,1,src,0,0,3,1,0x01800000));
    assert(target[6]==0xff4000bf && target[8]==0xff0000ff);
    assert(AlphaBlend(dst,4,1,1,1,src,0,0,1,1,0x00ff0000));
    assert(target[10]==0xff000000); // ignore source alpha
    assert(AlphaBlend(dst,4,1,1,1,src,2,0,1,1,0) && target[10]==0xff000000);
    assert(!AlphaBlend(dst,0,0,1,1,src,3,0,1,1,perPixel));
    assert(!AlphaBlend(dst,0,0,-1,1,src,0,0,1,1,perPixel));
    assert(!AlphaBlend(dst,0,0,1,1,src,0,0,1,1,perPixel|1));
    assert(!AlphaBlend(dst,1,0,2,1,dst,0,0,2,1,perPixel));
    assert(AlphaBlend(dst,4,1,2,1,dst,2,0,2,1,perPixel));
    assert(target[10]==target[2] && target[11]==target[3]);
    unsigned char rgb24[] = {0xff,0,0,0};
    unsigned short rgb16[] = {0,0};
    const auto other=CreateSurfaceDC({rgb24,1,1,4,24});
    const auto small=CreateSurfaceDC({reinterpret_cast<unsigned char *>(rgb16),1,1,4,16});
    assert(other && small);
    assert(!AlphaBlend(dst,0,0,1,1,other,0,0,1,1,perPixel));
    assert(AlphaBlend(other,0,0,1,1,src,1,0,1,1,perPixel));
    assert(rgb24[0]==0x7f && !rgb24[1] && rgb24[2]==0x80);
    assert(AlphaBlend(small,0,0,1,1,src,1,0,1,1,perPixel));
    assert(rgb16[0]==0x4000);
    assert(AlphaBlend(dst,0,0,1,1,small,0,0,1,1,0x00ff0000));
    assert(target[0]==0xff800000); // 5-bit red 16 maps to 128 in DIBENG
    assert(DeleteDC(src) && DeleteDC(dst) && DeleteDC(other) && DeleteDC(small));
    assert(LiveObjects()==before);
    puts("PASS XP premultiplied image strips, clipping, scaling, 16/24/32-bit surfaces and overlap checks");
}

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
    alpha_blend(); // Compare after the DC stock objects have been initialized.
    task_pane_translation();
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
