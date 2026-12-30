#pragma once

struct Preferences {
    wstring file;
    bool audio=true;
    void init() {
#ifdef RIFT_TEST
        file=L".\\build\\fixture.ini";
#else
        wchar_t path[MAX_PATH]{};
        DWORD len=GetEnvironmentVariableW(L"LOCALAPPDATA",path,MAX_PATH);
        if(!len || len>=MAX_PATH)return;
        file=wstring(path)+L"\\Rift";
        CreateDirectoryW(file.c_str(),nullptr);
        file+=L"\\preferences.ini";
#endif
    }
    void save(POINT at) const {
        if(file.empty())return;
        auto put=[&](const wchar_t *key,int v) {
            WritePrivateProfileStringW(L"device",key,std::to_wstring(v).c_str(),file.c_str());
        };
        put(L"x",at.x);put(L"y",at.y);put(L"sound",audio);
    }
    void load(POINT& at) {
        if(file.empty())return;
        auto get=[&](const wchar_t *key,int v) {
            return int(GetPrivateProfileIntW(L"device",key,v,file.c_str()));
        };
        at.x=std::clamp(get(L"x",at.x),-100000,100000);
        at.y=std::clamp(get(L"y",at.y),-100000,100000);
        audio=get(L"sound",1)!=0;
    }
};
enum Effect {Shot=7,Tick,Jump,Slime};
struct Effects {
    Moment last{};
    void play(Effect effect,bool enabled) {
#ifdef RIFT_TEST
        (void)effect;(void)enabled;
#else
        if(!enabled || (effect==Tick && since(last)<.09f))return;
        last=Clock::now();
        Resource wav(effect);
        PlaySoundW(reinterpret_cast<LPCWSTR>(wav.data),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT);
#endif
    }
};

wstring appName(const Window& item) {
    const auto& key=item.shortName;
    static constexpr std::pair<const wchar_t*,const wchar_t*> names[]={
        {L"EXCEL",L"Microsoft Excel"},{L"CHROME",L"Google Chrome"},{L"CODE",L"Visual Studio Code"},
        {L"FILES",L"File Explorer"},{L"WORD",L"Microsoft Word"},{L"SLIDES",L"PowerPoint"},
        {L"EDGE",L"Microsoft Edge"},{L"TERM",L"Windows Terminal"},{L"SPOTIFY",L"Spotify"},
        {L"DISCORD",L"Discord"},{L"NOTEPAD",L"Notepad"},{L"FIREFOX",L"Mozilla Firefox"},
        {L"BRAVE",L"Brave"},{L"OPERA",L"Opera"},{L"VIVALDI",L"Vivaldi"},
        {L"SETUP",L"Windows Settings"},{L"VS",L"Visual Studio"},{L"PHOTOS",L"Photos"},{L"GALLERY",L"Gallery"}
    };
    for(auto [id,name]:names)if(key==id)return name;
    auto sep=item.title.find_last_of(L"\u2014\u2013");
    auto name=sep==wstring::npos?item.title:item.title.substr(sep+1);
    name.erase(0,name.find_first_not_of(L" \t"));
    return name.empty()?key:name;
}
inline bool browser(const wstring& key) {
    return key==L"CHROME" || key==L"EDGE" || key==L"FIREFOX" || key==L"BRAVE" || key==L"OPERA" || key==L"VIVALDI";
}
inline bool inside(POINT p,POINT c,int rx,int ry) {
    return std::hypot(float(p.x-c.x)/rx,float(p.y-c.y)/ry)<.96f;
}
inline RECT mapped(RECT r,RECT src,RECT dst) {
    LONG w=std::min(r.right-r.left,dst.right-dst.left);
    LONG h=std::min(r.bottom-r.top,dst.bottom-dst.top);
    auto x=std::clamp(dst.left+r.left-src.left,dst.left,dst.right-w);
    auto y=std::clamp(dst.top+r.top-src.top,dst.top,dst.bottom-h);
    return {x,y,x+w,y+h};
}
inline std::vector<RECT> displays() {
    std::vector<RECT> work;
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR m,HDC,LPRECT,LPARAM p)->BOOL{
        MONITORINFO mi{sizeof(mi)};
        if(GetMonitorInfoW(m,&mi))reinterpret_cast<std::vector<RECT>*>(p)->push_back(mi.rcWork);
        return TRUE;
    },reinterpret_cast<LPARAM>(&work));
    return work;
}

// Track an actual OS window move. Resize operations, file drags and clicks
// never qualify. Keep the previous placement for restoring after a throw.
struct Toss {
    Window candidate{};
    RECT start{},from{},to{};
    POINT grab{};
    bool moving=false,send=false;
    HTHUMBNAIL ghost=nullptr;
    HWND surface=nullptr;
    bool dimmed=false;
    RECT shown{};
    void restoreSource() {
        if(!dimmed)return;
        dimmed=false;
        DWORD pid=0;
        HWND h=candidate.handle;
        if(!GetWindowThreadProcessId(h,&pid) || pid!=candidate.pid)return;
        SetLayeredWindowAttributes(h,0,255,LWA_ALPHA);
        auto flags=GetWindowLongPtrW(h,GWL_EXSTYLE);
        SetWindowLongPtrW(h,GWL_EXSTYLE,flags&~WS_EX_LAYERED);
        RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);
    }
    void stopMirror() {
        restoreSource();
        if(surface)ShowWindow(surface,SW_HIDE);
        if(ghost)DwmUnregisterThumbnail(ghost);
        ghost=nullptr;
    }
    void reset() {
        moving=false;
        stopMirror();
        candidate={};
    }
    ~Toss(){reset();if(surface)DestroyWindow(surface);}
    bool track(HWND hwnd,POINT pointer) {
        reset();
        if(!eligible(hwnd,nullptr) || IsIconic(hwnd) || !GetWindowRect(hwnd,&start))return false;
        DWORD pid=0;
        GetWindowThreadProcessId(hwnd,&pid);
#ifndef RIFT_TEST
        if(pid==GetCurrentProcessId())return false;
#endif
        candidate={hwnd,pid,L"",L""};
        grab=pointer;
        moving=true;
        return true;
    }
    bool drop(HWND hwnd,POINT pointer,bool shift) {
        moving=false;
        if(!candidate.alive() || hwnd!=candidate.handle || !GetWindowRect(hwnd,&from))return false;
        if(std::hypot(pointer.x-grab.x,pointer.y-grab.y)<12 ||
           std::hypot(from.left-start.left,from.top-start.top)<6)return false;
        if(from.right-from.left!=start.right-start.left || from.bottom-from.top!=start.bottom-start.top)return false;
        send=shift;
        if(send) {
            auto screens=displays();
            if(screens.size()<2)return false;
            MONITORINFO mi{sizeof(mi)};
            GetMonitorInfoW(MonitorFromRect(&start,MONITOR_DEFAULTTONEAREST),&mi);
            auto it=std::find_if(screens.begin(),screens.end(),[&](RECT r){return EqualRect(&r,&mi.rcWork);});
            if(it==screens.end())return false;
            to=mapped(start,*it,screens[(it-screens.begin()+1)%screens.size()]);
        }
        return true;
    }
    bool mirror() {
        if(ghost)return true;
        if(!surface)surface=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,
            L"STATIC",L"",WS_POPUP|SS_BLACKRECT,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        return surface && SUCCEEDED(DwmRegisterThumbnail(surface,candidate.handle,&ghost));
    }
    bool display(RECT r) {
        int w=r.right-r.left,h=r.bottom-r.top;
        DWM_THUMBNAIL_PROPERTIES props{};
        props.dwFlags=DWM_TNP_VISIBLE|DWM_TNP_RECTDESTINATION;
        props.fVisible=TRUE;props.rcDestination={0,0,w,h};
        if(!ghost || FAILED(DwmUpdateThumbnailProperties(ghost,&props)))return false;
        shown=r;
        return SetWindowPos(surface,HWND_TOPMOST,r.left,r.top,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
    // Shrink a live DWM copy around the grab point. Never resize or relayout
    // the source. The window manager continues to own the real title-bar drag.
    void hover(POINT p,POINT center,int rx,int ry) {
        RECT r{};
        HWND h=candidate.handle;
        if(!moving || !GetWindowRect(h,&r))return;
        int w=r.right-r.left,ht=r.bottom-r.top;
        float dist=std::hypot(float(p.x-center.x)/rx,float(p.y-center.y)/ry);
        float pull=ease((1.17f-dist)/1.06f);
        if(pull<=.001f || w!=start.right-start.left || ht!=start.bottom-start.top ||
           (std::abs(r.left-start.left)+std::abs(r.top-start.top)<6)) {stopMirror();return;}
        LONG_PTR flags=GetWindowLongPtrW(h,GWL_EXSTYLE);
        if(!dimmed && (flags&(WS_EX_LAYERED|WS_EX_NOREDIRECTIONBITMAP)))return;
        float scale=1-pull*.72f;
        int width=std::max(2,int(w*scale)),height=std::max(2,int(ht*scale));
        float x=p.x-(p.x-r.left)*scale,y=p.y-(p.y-r.top)*scale;
        LONG left=std::lround(std::lerp(x,center.x-width*.5f,.64f*pull));
        LONG top=std::lround(std::lerp(y,center.y-height*.5f,.64f*pull));
        if(!mirror() || !display({left,top,left+width,top+height})){stopMirror();return;}
        if(!dimmed) {
            SetLastError(0);
            if(!SetWindowLongPtrW(h,GWL_EXSTYLE,flags|WS_EX_LAYERED) && GetLastError()){stopMirror();return;}
            dimmed=true;
            if(!SetLayeredWindowAttributes(h,0,1,LWA_ALPHA))stopMirror();
        }
    }
    void startGhost() {
        auto hwnd=candidate.handle;
        if(dimmed)from=shown;
        else if(mirror())display(from);
        if(send) {
            restoreSource();
            SetWindowPos(hwnd,nullptr,to.left,to.top,to.right-to.left,to.bottom-to.top,
                         SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS);
        }else ShowWindowAsync(hwnd,SW_SHOWMINNOACTIVE);
    }
    void animate(POINT center,float t) {
        if(dimmed && IsIconic(candidate.handle))restoreSource();
        if(!ghost)return;
        float u=ease(t),scale=1-u*.99f;
        int w=std::max(2,int((from.right-from.left)*scale)),h=std::max(2,int((from.bottom-from.top)*scale));
        LONG x=std::lerp((from.left+from.right)*.5f,float(center.x),u);
        LONG y=std::lerp((from.top+from.bottom)*.5f,float(center.y),u);
        display({x-w/2,y-h/2,x-w/2+w,y-h/2+h});
    }
};
