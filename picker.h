#pragma once

// Keep the live thumbnails on one native surface under the transparent HUD.
// Only the card cutouts reveal that surface. No screen capture is involved.
struct WindowPicker {
    struct Tile {
        HWND source;
        wstring label;
        bool current;
        RECT box{};
        HTHUMBNAIL thumbnail=nullptr;
    };
    HWND host=nullptr;
    RECT panel{};
    std::vector<Tile> tiles;
    int caption=28;
    bool open() const {return !tiles.empty();}
    ~WindowPicker(){hide();if(host)DestroyWindow(host);}
    void hide() {
        if(host)ShowWindow(host,SW_HIDE);
        for(auto& tile:tiles)if(tile.thumbnail)DwmUnregisterThumbnail(tile.thumbnail);
        tiles.clear();
    }
    int hit(POINT p) const {
        for(int i=0;i<int(tiles.size());++i)if(PtInRect(&tiles[i].box,p))return i;
        return -1;
    }
    void show(HWND overlay,const Layout& hud,const std::vector<Window>& apps,HWND current) {
        hide();
        for(auto& item:apps)if(!item.tab && item.alive())
            tiles.push_back({item.handle,item.title,false});
        if(eligible(current,nullptr)) {
            wchar_t title[512]{};
            if(GetWindowTextW(current,title,512))tiles.push_back({current,title,true});
        }
        if(!open())return;
        if(!host)host=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE,
            L"STATIC",L"",WS_POPUP|SS_BLACKRECT,0,0,1,1,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
        if(!host){hide();return;}
        BOOL off=TRUE;
        DwmSetWindowAttribute(host,DWMWA_TRANSITIONS_FORCEDISABLED,&off,sizeof(off));
        int cx=hud.left+hud.dx+hud.dw/2,cy=hud.top+hud.dy+hud.dh/2;
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromPoint({cx,cy},MONITOR_DEFAULTTONEAREST),&info);
        RECT work=info.rcWork;
        InflateRect(&work,-12,-12);
        // Fit every row on the monitor, preferring room directly above the device.
        int n=int(tiles.size()),cols=1,rows=n,cell=0;
        RECT room{};
        RECT choices[]={{work.left,work.top,work.right,cy-hud.dh/2-12},
                        {work.left,cy+hud.dh/2+12,work.right,work.bottom},
                        {work.left,work.top,cx-hud.dw/2-12,work.bottom},
                        {cx+hud.dw/2+12,work.top,work.right,work.bottom}};
        int target=std::clamp(hud.dw+38,190,300);
        int preferred=n<=3?n:int(std::ceil(std::sqrt(float(n))));
        float best=-1;
        for(RECT candidate:choices)for(int c=1;c<=n;c++) {
            int r=(n+c-1)/c;
            int w=std::min({target,int(candidate.right-candidate.left-16)/c,
                             int((candidate.bottom-candidate.top-52)/(.74f*r))});
            float score=w-.7f*std::abs(c-preferred);
            if(w>0 && score>best){best=score;cols=c;rows=r;cell=w;room=candidate;}
        }
        if(!cell){hide();return;}
        int stride=int(.74f*cell),gap=std::clamp(cell/23,2,12);
        caption=std::min(32,stride/4);
        int width=cell*cols+16,height=stride*rows+52;
        LONG x=std::clamp<LONG>(cx-width/2,room.left,room.right-width);
        LONG y=std::clamp<LONG>(cy-height/2,room.top,room.bottom-height);
        panel={x,y,x+width,y+height};
        HRGN shape=CreateRoundRectRgn(0,0,width+1,height+1,32,32);
        if(!SetWindowRgn(host,shape,FALSE))DeleteObject(shape);
        SetWindowPos(host,overlay,x,y,width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        for(int i=0;i<n;i++) {
            auto& tile=tiles[i];
            int row=i/cols,items=std::min(cols,n-row*cols);
            LONG left=8+(cols-items)*cell/2+(i%cols)*cell+gap/2,top=44+row*stride+gap/2;
            LONG right=left+cell-gap,bottom=top+stride-gap;
            tile.box={x+left,y+top,x+right,y+bottom};
            if(right-left<10 || bottom-top-caption<8 ||
                FAILED(DwmRegisterThumbnail(host,tile.source,&tile.thumbnail)))continue;
            DWM_THUMBNAIL_PROPERTIES p{};
            p.dwFlags=DWM_TNP_RECTDESTINATION|DWM_TNP_VISIBLE;
            p.fVisible=TRUE;
            p.rcDestination={left+4,top+4,right-4,bottom-caption};
            if(FAILED(DwmUpdateThumbnailProperties(tile.thumbnail,&p))) {
                DwmUnregisterThumbnail(tile.thumbnail);tile.thumbnail=nullptr;
            }
        }
    }
    void draw(Renderer& g,const Layout& hud,const Window* selected,POINT mouse) const {
        float w=panel.right-panel.left,h=panel.bottom-panel.top;
        float x=panel.left-hud.left,y=panel.top-hud.top;
        g.panel(x,y,w,h,16,0x40594a,1);
        g.panel(x+1,y+1,w-2,h-2,15,0x0b1515,1);
        wstring title=selected && selected->tab ? L"Tab  /  "+selected->title : L"Open windows  ·  "+std::to_wstring(tiles.size());
        g.text(title,g.label.Get(),x+w/2,y+24,w-24,0xe4ffca,1,28);
        for(const auto& tile:tiles) {
            const RECT& b=tile.box;
            float l=b.left-hud.left,t=b.top-hud.top,r=b.right-hud.left,d=b.bottom-hud.top;
            bool chosen=selected && !selected->tab && tile.source==selected->handle;
            bool hover=PtInRect(&b,mouse);
            int bg=hover?0xe1ffaf:chosen?0xa9fa58:0x213030;
            int ink=hover || chosen?0x122309:0xe6efef;
            g.panel(l,t,r-l,d-t,8,bg,1);
            if(tile.thumbnail) {
                g.canvas->PushAxisAlignedClip(RectF(l+4,t+4,r-4,d-caption),D2D1_ANTIALIAS_MODE_ALIASED);
                g.canvas->Clear(ColorF(0,0,0,0));
                g.canvas->PopAxisAlignedClip();
            }
            if(caption>=16) {
                const auto label=tile.current?L"Current  ·  "+tile.label:tile.label;
                g.text(label,g.caption.Get(),(l+r)*.5f,tile.thumbnail?d-caption*.5f:(d+t)*.5f,
                       r-l-12,ink,1,caption);
            }
        }
    }
};
