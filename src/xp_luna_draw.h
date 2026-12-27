// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "xp_luna.h"
#include "gdi.h"

// Draw on the actual window DC. CopySurface handles palette conversion,
// window origins, visibility, clipping and separate host window surfaces.
inline bool LunaPreviewPart(Gdi::HDC dc, XpLuna::Part id, const Gdi::RECT &rect, int state = 0)
{
    const auto &image = XpLuna::parts[id];
    // Some rectangles come from a guest UXTHEME call. Check coordinates
    // before the signed subtractions and keep the rasterization bounded.
    if (!image.bits || state < 0 || state >= image.states ||
        rect.left < -32768 || rect.top < -32768 || rect.right > 32767 || rect.bottom > 32767 ||
        rect.right <= rect.left || rect.bottom <= rect.top) return false;
    const int width = rect.right-rect.left, height = rect.bottom-rect.top;
    if (width > 16384 || height > 16384 || width*height > 16777216) return false;
    // Limit scratch space even for a maximized window at high resolution.
    const int chunk = height <= 32768/width ? height : 32768/width;
    auto *pixels = new unsigned[width*chunk];
    bool ok = true;
    for (int start = 0; start < height && ok; start += chunk) {
        const int rows = height-start < chunk ? height-start : chunk;
        for (int j = 0; j < rows; ++j)
            for (int i = 0; i < width; ++i) {
                unsigned v = image.Pixel(i,start+j,width,height,state);
                const unsigned a = v >> 24;
                if (a < 255) {
                    const unsigned bg = Gdi::GetPixel(dc,rect.left+i,rect.top+start+j);
                    auto blend = [a](unsigned c, unsigned back) {
                        return ((c&255)*a + (back&255)*(255-a) + 127)/255;
                    };
                    v = (blend(v>>16,bg)<<16) | (blend(v>>8,bg>>8)<<8) | blend(v,bg>>16);
                }
                pixels[j*width+i] = v & 0xffffffu;
            }
        DibEng::Bitmap dib{reinterpret_cast<unsigned char *>(pixels),width,rows,width*4,32};
        ok = Gdi::CopySurface(dc,rect.left,rect.top+start,dib);
    }
    delete[] pixels;
    return ok;
}
inline bool LunaPart(Gdi::HDC dc, XpLuna::Part id, const Gdi::RECT &rect, int state = 0)
{
    return XpLuna::enabled && LunaPreviewPart(dc,id,rect,state);
}
