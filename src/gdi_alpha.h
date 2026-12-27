// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace Gdi {
// The SP3 common controls draw premultiplied image lists. The constant
// opacity attenuates both the colour and the alpha of the source.
inline unsigned SourceOver(unsigned src,unsigned dst,unsigned opacity,bool perPixel)
{
    const unsigned alpha = perPixel ? src>>24 : 255u;
    const unsigned keep = 255u - (alpha*opacity+127)/255;
    unsigned result=0;
    for(unsigned shift=0;shift<32;shift+=8) {
        const unsigned foreground = shift==24 ? alpha : (src>>shift)&255;
        const unsigned background = (dst>>shift)&255;
        const unsigned value = (foreground*opacity+background*keep+127)/255;
        result |= (value>255 ? 255 : value)<<shift;
    }
    return result;
}
bool AlphaBlend(unsigned target,int x,int y,int w,int h,unsigned source,
                int sx,int sy,int sw,int sh,unsigned blend);
}
