// SPDX-License-Identifier: GPL-2.0-or-later
// SP3's shell controls use the GDI horizontal and vertical rectangle modes.
    API_CASE("GdiGradientFill") {
        struct Vertex { int x,y; unsigned short red,green,blue,alpha; };
        struct Pair { unsigned start,stop; };
        const unsigned count=a[2], shapes=a[4];
        const bool vertical=a[5]==1;
        if (!a[0] || !count || count>65536 || !shapes || shapes>65536 || a[5]>1 ||
            !virtual_memory.Access(a[1],sizeof(Vertex)*count,false) ||
            !virtual_memory.Access(a[3],sizeof(Pair)*shapes,false)) { last_error=87;return 0; }
        const auto brush=Gdi::CreateSolidBrush(0);
        if (!brush) return 0;
        bool ok=true;
        for(unsigned i=0;i<shapes && ok;++i) {
            Pair pair{}; Vertex v{}, w{};
            if (!read(a[3]+i*sizeof pair,&pair,sizeof pair) || pair.start>=count || pair.stop>=count ||
                !read(a[1]+pair.start*sizeof v,&v,sizeof v) || !read(a[1]+pair.stop*sizeof w,&w,sizeof w)) {
                ok=false; break;
            }
            if (vertical ? v.y>w.y : v.x>w.x) { const Vertex t=v; v=w; w=t; }
            const int left=v.x<w.x?v.x:w.x,top=v.y<w.y?v.y:w.y;
            const int right=v.x>w.x?v.x:w.x,bottom=v.y>w.y?v.y:w.y;
            if (left==right || top==bottom) continue;
            if ((long long)right-left>32767 || (long long)bottom-top>32767) {ok=false;break;}
            const unsigned length=vertical ? bottom-top : right-left;
            for (unsigned k=0;k<length && ok;++k) {
                auto mix=[&](unsigned first,unsigned last){
                    return ((length-k)*first+k*last)/length>>8;
                };
                const unsigned rgb=mix(v.red,w.red)|(mix(v.green,w.green)<<8)|(mix(v.blue,w.blue)<<16);
                Gdi::RECT rect{left,top,right,bottom};
                if(vertical){rect.top+=k;rect.bottom=rect.top+1;}
                else {rect.left+=k;rect.right=rect.left+1;}
                ok=Gdi::SetSolidBrushColour(brush,rgb) && Gdi::FillRect(a[0],&rect,brush);
            }
        }
        Gdi::DeleteObject(brush);
        if (ok) User::DrawingChanged(a[0]);
        else last_error=87;
        return ok;
    }
