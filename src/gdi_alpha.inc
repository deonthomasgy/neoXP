// SPDX-License-Identifier: GPL-2.0-or-later
bool AlphaBlend(HDC target,int x,int y,int w,int h,HDC source,int sx,int sy,int sw,int sh,unsigned blend)
{
    auto *d=DC(target), *s=DC(source);
    RECT to{}, from{};
    if (!d || !s || (blend&~0x01ff0000u) || !Rectangle(d->current,x,y,w,h,to) ||
        !Rectangle(s->current,sx,sy,sw,sh,from)) return false;
    auto *out=Find(d->current.bitmap,BitmapObject), *in=Find(s->current.bitmap,BitmapObject);
    if (!out || !in) return false;
    const auto &src=in->bitmap;
    auto &dst=out->bitmap;
    const bool perPixel=blend>>24;
    const unsigned opacity=(blend>>16)&255;
    auto supported=[](int bits){return bits==16 || bits==24 || bits==32;};
    RECT overlap;
    if (!supported(src.depth) || !supported(dst.depth) || (perPixel && src.depth!=32) ||
        !src.bits || !dst.bits || (src.bits==dst.bits && Intersect(overlap,to,from)) ||
        from.left<0 || from.top<0 || from.right>src.width || from.bottom>src.height ||
        to.left>=to.right || to.top>=to.bottom || from.left>=from.right || from.top>=from.bottom) return false;
    if (d->current.bounds_flags&0x0a) AccumulateBounds(target,to.left,to.top,to.right,to.bottom);
    const RECT bounds{0,0,dst.width,dst.height};
    RECT visible;
    if (!opacity || !Intersect(visible,bounds,to)) return true;
    BitmapAccess write(out,true), read(in,false);
    write.Rows(visible.top,visible.bottom);
    const bool src565=in->dib && in->dib->format.rgb565;
    const bool dst565=out->dib && out->dib->format.rgb565;
    const long long width=(long long)to.right-to.left, height=(long long)to.bottom-to.top;
    for (unsigned i=0;i<d->current.clips;++i) {
        RECT clipped;
        if (!Intersect(clipped,visible,ClipAt(d->current,i))) continue;
        for (int row=clipped.top;row<clipped.bottom;++row) {
            const int v=from.top+((long long)row-to.top)*(from.bottom-from.top)/height;
            for (int col=clipped.left;col<clipped.right;++col) {
                const int u=from.left+((long long)col-to.left)*(from.right-from.left)/width;
                unsigned a=DibEng::ReadPixel(src,u,v), b=DibEng::ReadPixel(dst,col,row);
                if (src.depth==16) a=Win98DibRaster::Convert(a,16,src565,32,false);
                if (dst.depth==16) b=Win98DibRaster::Convert(b,16,dst565,32,false);
                unsigned color=SourceOver(a,b,opacity,perPixel);
                if (dst.depth==16) color=Win98DibRaster::Convert(color,32,false,16,dst565);
                DibEng::WritePixel(dst,col,row,color);
            }
        }
    }
    return true;
}
