#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <chrono>
#include <memory>
#include "controls.h"
#include <random>
#include <mmsystem.h>
#include "tabs.h"

namespace {
using Clock=std::chrono::steady_clock;
using Moment=Clock::time_point;
float since(Moment when) { return std::chrono::duration<float>(Clock::now()-when).count(); }
constexpr UINT TrayEvent=WM_APP+1, OpenRiftEvent=WM_APP+2;
constexpr wchar_t WindowClass[]=L"Rift.PortalSwitch.v1";
const UINT TaskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");

struct Window {
    HWND handle;
    DWORD pid;
    wstring title,shortName,displayCode;
    size_t tab=0;
    bool alive() const {
        DWORD current=0;
        return GetWindowThreadProcessId(handle,&current) && pid==current && IsWindowVisible(handle);
    }
};
bool eligible(HWND hwnd,HWND original) {
    if(hwnd==original || hwnd==GetShellWindow() || !IsWindowVisible(hwnd))return false;
    LONG_PTR style=GetWindowLongPtrW(hwnd,GWL_EXSTYLE);
    if(style&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE))return false;
    if(!(style&WS_EX_APPWINDOW) && GetWindow(hwnd,GW_OWNER)) {
        wchar_t type[80]{};
        GetClassNameW(hwnd,type,80);
        if((wcscmp(type,L"Chrome_WidgetWin_1") && wcscmp(type,L"MozillaWindowClass")) ||
           !(GetWindowLongPtrW(hwnd,GWL_STYLE)&WS_THICKFRAME))return false;
    }
    BOOL cloaked=FALSE;
    DwmGetWindowAttribute(hwnd,DWMWA_CLOAKED,&cloaked,sizeof(cloaked));
    if(cloaked || !GetWindowTextLengthW(hwnd)) return false;
    wchar_t cls[128]={};
    GetClassNameW(hwnd,cls,128);
    for(auto excluded:{L"Progman",L"WorkerW",L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd",
                       L"Windows.UI.Core.CoreWindow",L"MultitaskingViewFrame",L"TaskListThumbnailWnd"})
        if(!wcscmp(cls,excluded)) return false;
    return true;
}


// Read the executable name only for the small destination display.
// A short code keeps the label legible on a 50-pixel surface.
wstring screenName(const Window& window) {
    wstring name;
#ifndef RIFT_TEST
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,window.pid);
    if(process) {
        wchar_t path[1024];
        DWORD length=1024;
        if(QueryFullProcessImageNameW(process,0,path,&length)) {
            name=path;
            name.erase(0,name.find_last_of(L"\\/")+1);
            if(auto dot=name.find_last_of(L'.');dot!=wstring::npos)name.resize(dot);
            CharUpperBuffW(name.data(),name.size());
        }
        CloseHandle(process);
    }
#endif
    if(name.empty() || name==L"APPLICATIONFRAMEHOST") {
        name=window.title;
        auto sep=name.find_last_of(L"-\u2013\u2014");
        if(sep!=wstring::npos)name.erase(0,sep+1);
        name.erase(0,name.find_first_not_of(L" \t"));
        CharUpperBuffW(name.data(),name.size());
    }
    if(name==L"GOOGLE CHROME")return L"CHROME";
    if(name==L"VISUAL STUDIO CODE")return L"CODE";
    if(name==L"EXPLORER")return L"FILES";
    if(name==L"MSEDGE")return L"EDGE";
    if(name==L"WINDOWSTERMINAL" || name==L"OPENCONSOLE")return L"TERM";
    if(name==L"POWERPNT")return L"SLIDES";
    if(name==L"WINWORD")return L"WORD";
    if(name==L"SYSTEMSETTINGS")return L"SETUP";
    if(name==L"DEVENV")return L"VS";
    if(name==L"PYTHONW" || name==L"PYTHON")name=L"PYTHON";
    if(name==L"PHOTOS" || name==L"MICROSOFT.PHOTOS")return L"PHOTOS";
    if(name==L"MSPAINT")return L"PAINT";
    if(name.empty())return L"APP";
    name.resize(std::min<size_t>(name.size(),7));
    if(IS_HIGH_SURROGATE(name.back()))name.pop_back();
    return name;
}

// DWM previews are rectangular. A small stack of matching source and destination
// slices keeps the preview INSIDE the painted rim, without capturing the desktop.
struct Preview {
    std::vector<HTHUMBNAIL> bands;
    SIZE size{};
    static constexpr int count=32;
    ~Preview(){reset();}
    void reset() {
        for(auto thumbnail:bands)DwmUnregisterThumbnail(thumbnail);
        bands.clear();
    }
    bool attach(HWND host,HWND target,int rx,int ry) {
        reset();

        for(int i=0;i<count;i++) {
            HTHUMBNAIL thumb=nullptr;
            if(FAILED(DwmRegisterThumbnail(host,target,&thumb))) {reset();return false;}
            bands.push_back(thumb);
            if(!i && (FAILED(DwmQueryThumbnailSourceSize(thumb,&size)) || size.cx<1 || size.cy<1)) {
                reset();return false;
            }
        }
        return zoom(rx,ry,1.f);
    }
    // Increase magnification inside the same elliptical host on approach.
    bool zoom(int rx,int ry,float magnification) {
        float ratio=std::min(size.cx/(2.f*rx),size.cy/(2.f*ry))/magnification;
        for(int i=0;i<int(bands.size());i++) {
            auto thumb=bands[i];
            int n=int(bands.size());
            int y0=(2*ry*i)/n-ry,y1=(2*ry*(i+1))/n-ry;
            float y=(y0+y1)*.5f/ry;
            int half=std::lround(rx*std::sqrt(1-y*y));
            auto sx=[&](float a){return LONG(std::lround(size.cx*.5f+ratio*a));};
            auto sy=[&](float a){return LONG(std::lround(size.cy*.5f+ratio*a));};
            DWM_THUMBNAIL_PROPERTIES p{};
            p.dwFlags=DWM_TNP_VISIBLE|DWM_TNP_RECTDESTINATION|DWM_TNP_RECTSOURCE;
            p.fVisible=TRUE;
            p.rcDestination={rx-half,ry+y0,rx+half,ry+y1};
            p.rcSource={sx(-half),sy(y0),sx(half),sy(y1)};
            p.rcSource.top=std::clamp(p.rcSource.top,0L,size.cy-1);
            p.rcSource.bottom=std::clamp(p.rcSource.bottom,p.rcSource.top+1,size.cy);
            p.rcSource.left=std::clamp(p.rcSource.left,0L,size.cx-1);
            p.rcSource.right=std::clamp(p.rcSource.right,p.rcSource.left+1,size.cx);
            if(FAILED(DwmUpdateThumbnailProperties(thumb,&p))) {reset();return false;}
        }
        return true;
    }
};

#include "extras.h"
#include "picker.h"
enum class Phase { Idle, Aiming, Flying, Previewing, Closing, Traveling, Landing, Throwing };
struct App {
    HWND overlay=nullptr,host=nullptr,original=nullptr;
    NOTIFYICONDATAW tray{sizeof(tray)};
    std::unique_ptr<Renderer> graphics;
    Layout hud;
    Preview preview;
    WindowPicker picker;
#ifdef RIFT_TEST
    POINT* demoCursor=nullptr;
#endif
    std::vector<Window> apps;
    int selection=0,wheel=0,steps=0;
    Phase phase=Phase::Idle;
    bool motion=true,visible=false;
    bool hasShortcut=false,hasTray=false,escape=false;
    bool holding=false,turning=false,dragged=false,latched=false;
    float rotation=0,closeScale=1,closeReveal=1.15f;
    POINT anchor{},down{},base{},launch{},target{};
    RECT monitor{};
    float flightDuration=0,arc=0,coverage=1;
    int dragTicks=0;
    Moment began{},tuned{},updated{};
    wstring code=L"C-137";
    BrowserTabs tabs;
    Moment checked{},lastDragInput{};
    bool minimized=false;
    bool idle() const {return phase==Phase::Idle;}
    bool ready() const {return phase==Phase::Previewing;}
    bool choosing() const {return phase==Phase::Aiming || ready();}

    inline static App *active=nullptr;
    Preferences prefs;
    Effects effects;
    Toss toss;
    HWINEVENTHOOK moves=nullptr;
    HHOOK wheelHook=nullptr;
    std::mt19937 rng{DWORD(GetTickCount64())};
    bool quick=false,quickKey=false,unstable=false,randomSpin=false;
    RECT landing{};
    wstring name;
    Moment spinStart{},scrollTime{},detent{};
    int spinCount=0;
    static constexpr UINT WheelMessage=WM_APP+3;
    bool inHole(POINT p) const {
        return inside(p,{hud.left+hud.x,hud.top+hud.y},hud.rx,hud.ry);
    }
    static LRESULT CALLBACK handleWheel(int n,WPARAM message,LPARAM data) {
        // Only own the wheel over Rift or during the held shortcut. Do all
        // drawing on the message loop, away from the input callback.
        if(n==HC_ACTION && message==WM_MOUSEWHEEL && active && active->choosing()) {
            auto mouse=reinterpret_cast<MSLLHOOKSTRUCT*>(data);
            auto& a=*active;
            if(a.quick || a.phase==Phase::Aiming || a.inHole(mouse->pt) || a.hud.onDevice(mouse->pt)) {
                if(PostMessageW(a.overlay,WheelMessage,mouse->mouseData,MAKELPARAM(mouse->pt.x,mouse->pt.y)))return 1;
            }
        }
        return CallNextHookEx(nullptr,n,message,data);
    }
    static void CALLBACK moved(HWINEVENTHOOK,DWORD event,HWND hwnd,LONG object,LONG,DWORD,DWORD) {
        if(!active || !active->ready() || active->quick || object!=OBJID_WINDOW || !hwnd)return;
        POINT p{};GetCursorPos(&p);
        auto& a=*active;
        if(event==EVENT_SYSTEM_MOVESIZESTART && (GetAsyncKeyState(VK_LBUTTON)&0x8000))
            a.startMove(hwnd,p);
        if(event==EVENT_SYSTEM_MOVESIZEEND && a.toss.moving && hwnd==a.toss.candidate.handle) {
            if(GetAsyncKeyState(VK_LBUTTON)&0x8000){a.cancelMove();return;}
            a.drop(hwnd,p,GetAsyncKeyState(VK_SHIFT)&0x8000);
        }
    }
    // Only reorder Rift's own windows. Leave the other app's topmost flag alone.
    void orderPortal(HWND above=nullptr) {
        constexpr UINT flags=SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER;
        if(above && !(GetWindowLongPtrW(above,GWL_EXSTYLE)&WS_EX_TOPMOST)) {
            SetWindowPos(host,HWND_NOTOPMOST,0,0,0,0,flags);
            SetWindowPos(overlay,HWND_NOTOPMOST,0,0,0,0,flags);
        }
        if(!above)SetWindowPos(host,HWND_TOPMOST,0,0,0,0,flags);
        SetWindowPos(overlay,above?above:HWND_TOPMOST,0,0,0,0,flags);
        SetWindowPos(host,overlay,0,0,0,0,flags);
    }
    void cancelMove() {
        if(toss.moving)orderPortal();
        toss.reset();
    }
    bool startMove(HWND hwnd,POINT p) {
        if(toss.moving)cancelMove();
        if(!toss.track(hwnd,p))return false;
        lastDragInput=Clock::now();
        orderPortal(hwnd);
        return true;
    }
    void drop(HWND hwnd,POINT p,bool shift) {
        if(toss.moving)orderPortal();
        if(!ready() || !toss.moving || !inHole(p) || !toss.drop(hwnd,p,shift)) {
            toss.reset();return;
        }
        phase=Phase::Throwing;
        began=Clock::now();
        effects.play(Jump,prefs.audio);
        toss.startGhost();
    }
    void beginQuick(POINT p) {
        if(!idle())return;
        if(!visible)toggleDevice();
        quick=true;
        arm();
        shoot(p);
        if(!ready())land();
        began-=std::chrono::milliseconds(350);
        draw();
    }
    void releaseQuick() {
        if(!quick || !ready())return;
        quick=false;
        finish(!apps.empty());
    }
    void spin(int amount,bool knob) {
        if(!choosing() || apps.size()<2 || randomSpin)return;
        if(knob && !quick) {
            if(since(spinStart)>.26f || amount*spinCount<0){spinStart=Clock::now();spinCount=0;}
            spinCount+=amount;
            if(std::abs(spinCount)>=6) {
                tune(std::uniform_int_distribution<int>(1,int(apps.size())-1)(rng));
                randomSpin=true;
                if(!ready()) {
                    MONITORINFO info{sizeof(info)};
                    GetMonitorInfoW(MonitorFromPoint(anchor,MONITOR_DEFAULTTONEAREST),&info);
                    auto r=info.rcWork;
                    shoot({(r.left+r.right)/2,(r.top+r.bottom)/2});
                }
                return;
            }
        }else spinCount=0;
        tune(amount);
    }
    void scroll(int delta,POINT p) {
        if(idle())arm();
        if(!choosing() || !delta)return;
        if(since(scrollTime)>.23f || delta*wheel<0)wheel=0;
        scrollTime=Clock::now();
        wheel+=delta;
        // Conventional wheels give 120. Trackpads often emit many deltas of 1-30.
        int step=wheel/WHEEL_DELTA;
        if(step)wheel%=WHEEL_DELTA;
        else if(std::abs(wheel)>=30 && since(detent)>.095f) {step=wheel>0?1:-1;wheel=0;}
        if(step) {
            detent=Clock::now();
            spin(-step,hud.onDial(p));
        }
    }
    void afterTravel() {
        if(phase!=Phase::Traveling || !motion || apps.empty() || !apps[selection].alive()) {dismiss();return;}
        HWND dest=apps[selection].handle;
        if(IsIconic(dest) || GetForegroundWindow()!=dest){dismiss();return;}
        if(FAILED(DwmGetWindowAttribute(dest,DWMWA_EXTENDED_FRAME_BOUNDS,&landing,sizeof(landing))))
            GetWindowRect(dest,&landing);
        OffsetRect(&landing,-hud.left,-hud.top);
        phase=Phase::Landing;
        began=Clock::now();
        code=L"C-137";
        hud.landingMask(overlay,landing);
    }
    void saveSettings(){prefs.save(anchor);}
    void setupTray() {
        tray.hWnd=overlay;tray.uID=1;
        tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
        tray.uCallbackMessage=TrayEvent;
        tray.hIcon=LoadIconW(GetModuleHandle(nullptr),MAKEINTRESOURCE(1));
        wcscpy_s(tray.szTip,hasShortcut?L"Rift  |  Ctrl + Alt + P to show or hide":L"Rift  |  Click to show or hide");
        hasTray=Shell_NotifyIconW(NIM_ADD,&tray)!=FALSE;
    }

    void positionHost(float x,float y) {
        SetWindowPos(host,overlay,hud.left+std::lround(x)-hud.rx,hud.top+std::lround(y)-hud.ry,
                     hud.rx*2,hud.ry*2,SWP_NOACTIVATE);
    }
    void place() {
        POINT center{anchor.x+hud.dw/2,anchor.y+hud.dh/2};
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromPoint(center,MONITOR_DEFAULTTONEAREST),&info);
        hud.position(anchor,info.rcWork);
        if(!movingDevice())hud.mask(overlay,ready(),phase==Phase::Aiming);
        draw();
    }
    bool movingDevice() const {return holding && dragged && !turning;}
    void dragTo(POINT p) {
        int x=p.x-down.x,y=p.y-down.y;
        if(!dragged && std::abs(x)+std::abs(y)<5)return;
        if(turning) {
            dragged=true;
            if(idle())arm();
            int ticks=(x-y)/std::max(16,hud.dw/9);
            if(ticks!=dragTicks)spin(ticks-dragTicks,true);
            dragTicks=ticks;
            return;
        }
        if(!dragged) {
            picker.hide();
            // A changing window region can clip a still-presented GPU frame.
            // During this gesture the transparent swap chain owns the silhouette.
            dragged=true;
            SetWindowRgn(overlay,nullptr,FALSE);
        }
        if(anchor.x==base.x+x && anchor.y==base.y+y)return;
        anchor={base.x+x,base.y+y};
        place();
    }
    void endHold() {
        if(!holding)return;
        bool moved=movingDevice();
        holding=false;
        KillTimer(overlay,3);
        if(GetCapture()==overlay)ReleaseCapture();
        if(moved) {
            // Wait only on release, then restore click-through outside the device.
            DwmFlush();
            hud.mask(overlay,ready(),phase==Phase::Aiming);
            saveSettings();
        }
    }
    void configureSurface() {
        int w=GetSystemMetrics(SM_CXVIRTUALSCREEN), h=GetSystemMetrics(SM_CYVIRTUALSCREEN);
        hud.left=GetSystemMetrics(SM_XVIRTUALSCREEN);
        hud.top=GetSystemMetrics(SM_YVIRTUALSCREEN);
        if(!graphics || w!=graphics->width || h!=graphics->height) {
            graphics.reset();
            graphics=std::make_unique<Renderer>();
            graphics->init(overlay,w,h);
            hud.configure(*graphics,hud.dw,hud.rx);
        }
        SetWindowPos(overlay,HWND_TOPMOST,hud.left,hud.top,w,h,SWP_NOACTIVATE);
    }
    void select() {
        name.clear();
        preview.reset();
        if(apps.empty()) {
            code=L"EMPTY";name=L"Open another app";
        }else{
            const auto& item=apps[selection];
            code=item.displayCode;
            name=appName(item);
            if(!item.title.empty() && item.title!=name) {
                auto detail=item.title;
                if(detail.ends_with(name)) {
                    detail.resize(detail.size()-name.size());
                    detail.erase(detail.find_last_not_of(L" -\u2014\u2013|")+1);
                }
                if(!detail.empty())name=detail.starts_with(name)?detail:name+L"  /  "+detail;
            }
            if(ready() && !item.tab) {
                // Minimized windows can still supply a cached DWM thumbnail.
                minimized=IsIconic(item.handle);
                checked=Clock::now();
                preview.attach(host,item.handle,hud.rx,hud.ry);
            }
        }
        if(preview.bands.empty())ShowWindow(host,SW_HIDE);
        InvalidateRect(host,nullptr,TRUE);
    }
    void arm(bool showWindows=false) {
        if(!idle() || !visible)return;
        original=GetForegroundWindow();
        apps.clear();
        EnumWindows([](HWND hwnd,LPARAM data)->BOOL {
            auto& app=*reinterpret_cast<App*>(data);
            DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);
#ifdef RIFT_TEST
            if(pid!=GetCurrentProcessId())return TRUE;
#else
            if(pid==GetCurrentProcessId())return TRUE;
#endif
            if(!eligible(hwnd,app.original))return TRUE;
            wchar_t name[512]={};
            if(GetWindowTextW(hwnd,name,512))app.apps.push_back({hwnd,pid,name});
            return TRUE;
        },reinterpret_cast<LPARAM>(this));

        std::stable_partition(apps.begin(),apps.end(),[](const auto& item){return !IsIconic(item.handle);});

        for(auto& app:apps)app.displayCode=app.shortName=screenName(app);
        std::vector<HWND> browsers;
        DWORD originPid=0;
        if(original && GetWindowThreadProcessId(original,&originPid) && eligible(original,nullptr) &&
           browser(screenName({original,originPid,L""})))
            browsers.push_back(original);
        for(auto& app:apps)if(browser(app.shortName))browsers.push_back(app.handle);
        tabs.scan(std::move(browsers));
        // Distinguish separate windows of the same app without another label.
        for(size_t i=apps.size();i>0;--i) {
            auto& app=apps[i-1];
            int ordinal=std::count_if(apps.begin(),apps.begin()+i,[&](const Window& other){
                return other.shortName==app.shortName;
            });
            if(ordinal>1)app.displayCode=app.shortName.substr(0,5)+std::to_wstring(ordinal);
        }
        selection=wheel=steps=spinCount=0;
        detent=Moment{};
        unstable=randomSpin=false;
        wheelHook=SetWindowsHookExW(WH_MOUSE_LL,handleWheel,GetModuleHandle(nullptr),0);
        rotation=0;latched=false;
        phase=Phase::Aiming;
        select();
        began=updated=Clock::now();
        tuned=began-std::chrono::seconds(1);
        escape=RegisterHotKey(overlay,2,MOD_NOREPEAT|(quick?MOD_ALT:0),VK_ESCAPE);
        hud.mask(overlay,false,true);
        if(showWindows)picker.show(overlay,hud,apps,original);
        SetCursor(LoadCursor(nullptr,IDC_CROSS));
        draw();
        SetTimer(overlay,1,15,nullptr);
    }
    void shoot(POINT location) {
        if(phase!=Phase::Aiming)return;
        picker.hide();
        launch=hud.outlet();
        target={location.x-hud.left,location.y-hud.top};
        hud.x=target.x;hud.y=target.y;
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromPoint(location,MONITOR_DEFAULTTONEAREST),&info);
        monitor=info.rcMonitor;
        OffsetRect(&monitor,-hud.left,-hud.top);
        coverage=1.32f*std::hypot((monitor.right-monitor.left)*.5f/hud.rx,
                                  (monitor.bottom-monitor.top)*.5f/hud.ry);
        float distance=std::hypot(launch.x-target.x,launch.y-target.y);
        flightDuration=std::clamp(.19f+distance/4350.f,.23f,.59f);
        arc=std::min(90.f,distance*.105f);
        SetCursor(LoadCursor(nullptr,IDC_ARROW));
        unstable=!quick && motion && std::uniform_int_distribution<int>(1,50)(rng)==1;
        if(!quick)effects.play(Shot,prefs.audio);
        phase=Phase::Flying;
        began=Clock::now();
        if(!motion)land();
        draw();
    }
    void land() {
        if(unstable)effects.play(Slime,prefs.audio);
        phase=Phase::Previewing;
        if(!quick && !moves) moves=SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART,EVENT_SYSTEM_MOVESIZEEND,
            nullptr,moved,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
        began=Clock::now();
        hud.mask(overlay,true);
        positionHost(hud.x,hud.y);
        select();
    }
    void tune(int delta) {
        if(!choosing() || apps.size()<2)return;
        int n=int(apps.size());
        selection=((selection+delta)%n+n)%n;
        steps+=delta;tuned=Clock::now();
        effects.play(Tick,prefs.audio);
        select();
    }
    void releasePreview() {
        picker.hide();
        if(wheelHook){UnhookWindowsHookEx(wheelHook);wheelHook=nullptr;}
        if(moves){UnhookWinEvent(moves);moves=nullptr;}
        cancelMove();
        ShowWindow(host,SW_HIDE);
        preview.reset();
        if(escape)UnregisterHotKey(overlay,2);
        escape=false;
    }
    void transfer() {
        if(latched)return;
        latched=true;
        releasePreview();
        if(phase==Phase::Traveling && !apps.empty() && apps[selection].alive()) {
            auto destination=apps[selection].handle;
            if(IsIconic(destination))ShowWindowAsync(destination,SW_RESTORE);
            SetForegroundWindow(destination);
            if(apps[selection].tab)tabs.select(apps[selection].tab);
        }
    }
    void dismiss() {
        endHold();
        quick=unstable=randomSpin=false;
        phase=Phase::Idle;
        KillTimer(overlay,1);
        releasePreview();
        apps.clear();
        tabs.scan({});
        code=L"C-137";
        hud.mask(overlay,false);
        SetCursor(LoadCursor(nullptr,IDC_ARROW));
        draw();
    }
    void finish(bool confirm) {
        if(idle())return;
        if(toss.moving)cancelMove();
        if(phase==Phase::Throwing || phase==Phase::Landing || phase==Phase::Closing || phase==Phase::Traveling) {
            if(!confirm)dismiss();
            return;
        }
        quick=randomSpin=false;
        if(confirm)effects.play(Jump,prefs.audio);
        if(!ready() || (confirm && (apps.empty() || !apps[selection].alive()))) {dismiss();return;}
        closeScale=motion?ease(since(began)/.27f):1;
        closeReveal=confirm || !motion?1.15f:1.15f*ease((since(began)-.26f)/.23f);
        phase=confirm?Phase::Traveling:Phase::Closing;
        began=Clock::now();
        if(confirm && motion)hud.mask(overlay,false,false,&monitor);
    }
    void flight(Frame& f,float progress) {
        // A short arc, with the wake following its actual tangent.
        auto point=[&](float t) {
            return Point2F(std::lerp(float(launch.x),float(target.x),t),
                           std::lerp(float(launch.y),float(target.y),t)-4*arc*t*(1-t));
        };
        auto ball=point(progress);
        float past=std::min(100.f/std::max(1.f,float(std::hypot(launch.x-target.x,launch.y-target.y))),.3f);
        auto tail=point(std::max(0.f,progress-past));
        f.ballX=ball.x;f.ballY=ball.y;
        f.ballSize=std::clamp(hud.dw*.094f,13.f,27.f)*(.82f+.25f*std::sin(progress*3.14159f));
        f.tailX=tail.x-ball.x;f.tailY=tail.y-ball.y;
        // Keep only a moving patch around the streak, plus the device.
        LONG pad=LONG(f.ballSize*4);
        RECT wake{LONG(std::min(ball.x,tail.x))-pad,LONG(std::min(ball.y,tail.y))-pad,
                  LONG(std::max(ball.x,tail.x))+pad,LONG(std::max(ball.y,tail.y))+pad};
        hud.mask(overlay,false,false,&wake);
    }
    void approach(Frame& f,float progress) {
        float slide=ease((progress-.04f)/.50f);
        f.travel=progress;f.coverage=coverage;
        f.x=std::lerp(float(target.x),(monitor.left+monitor.right)*.5f,slide);
        f.y=std::lerp(float(target.y),(monitor.top+monitor.bottom)*.5f,slide);
        if(!latched) {
            positionHost(f.x,f.y);
            float magnification=std::min((monitor.right-monitor.left)/(2.f*hud.rx),
                                         (monitor.bottom-monitor.top)/(2.f*hud.ry));
            preview.zoom(hud.rx,hud.ry,std::lerp(1.f,magnification,slide*slide));
        }
    }

    void refreshDestinations() {
        bool empty=apps.empty();
        for(auto& tab:tabs.take()) {
            DWORD pid=0;
            if(!GetWindowThreadProcessId(tab.hwnd,&pid) || !eligible(tab.hwnd,nullptr))continue;
            Window item{tab.hwnd,pid,std::move(tab.name)};
            item.shortName=screenName(item);
            item.tab=tab.id;
            item.displayCode=L"TAB-"+std::to_wstring(tab.id);
            apps.push_back(std::move(item));
        }
        if(empty && !apps.empty())select();
        if(!ready() || apps.empty() || apps[selection].tab || since(checked)<.65f)return;
        checked=Clock::now();
        auto h=apps[selection].handle;
        wchar_t caption[512]{};
        bool changed=GetWindowTextW(h,caption,512) && apps[selection].title!=caption;
        if(changed)apps[selection].title=caption;
        if(changed || minimized!=bool(IsIconic(h)) || preview.bands.empty())select();
    }
    void draw() {
        if(!graphics)return;
        if(choosing())refreshDestinations();
        if(choosing() && !apps.empty() && !apps[selection].alive()) {
            apps.erase(apps.begin()+selection);
            if(selection>=int(apps.size()))selection=0;
            select();
            tuned=Clock::now();
        }
        float age=idle()?0:since(began);
        if(phase==Phase::Landing) {
            if(age>.39f){dismiss();return;}
            graphics->begin(Frame{});
            graphics->flash(landing,age/.39f);
            hud.draw(*graphics,Frame{},rotation,code);
            graphics->end();return;
        }
        if(phase==Phase::Throwing) {
            float t=clamp01(age/(motion?.46f:.06f));
            if(t>=1) {
                toss.reset();phase=Phase::Closing;closeScale=1;closeReveal=0;began=Clock::now();
                draw();return;
            }
            toss.animate({hud.left+hud.x,hud.top+hud.y},t);
        }
        if(randomSpin && ready() && age>.35f && since(tuned)>.28f){finish(true);return;}
        if(ready() && toss.moving) {
            if(!toss.candidate.alive())cancelMove();
#ifndef RIFT_TEST
            else if(GetAsyncKeyState(VK_LBUTTON)&0x8000) {
                lastDragInput=Clock::now();
                POINT pos{};
                if(motion && GetCursorPos(&pos))toss.hover(pos,{hud.left+hud.x,hud.top+hud.y},hud.rx,hud.ry);
            }else if(since(lastDragInput)>.18f) {
                // Some custom title bars end their drag without a move-end event.
                // Always restore the source in that case. Never infer a drop.
                cancelMove();
            }
#endif
        }
        if(phase==Phase::Aiming && age>20) {dismiss();return;}
        if(phase==Phase::Flying && age>=flightDuration){land();age=0;}
        bool travel=phase==Phase::Traveling;
        bool leaving=travel || phase==Phase::Closing;
        float duration=motion?(travel?.79f:.24f):.12f;
        float out=leaving?clamp01(age/duration):0;
        if(out>=1){transfer();afterTravel();return;}
        float scale=motion?ease(age/.27f):1.f;
        float reveal=motion?1.15f*ease((age-.26f)/.23f):1.15f;
        if(leaving) {
            reveal=closeReveal*(1-ease(out/.43f));
            scale=travel?1.f:closeScale*(1-ease((out-.44f)/.56f));
        }
        float pulse=motion && choosing()?1-ease(since(tuned)/.19f):0;
        if(ready() && unstable && age<.72f) {
            pulse=.27f+.24f*std::sin(31*age);
            reveal*=ease((age-.32f)/.37f);
        }
        if(phase==Phase::Throwing){scale=1;reveal=1.14f*(1-ease(age/.43f));}
        if(preview.bands.empty())reveal=0;
        float alpha=motion?clamp01(scale*8):(leaving?1-out:ease(age/.12f));
        rotation=std::lerp(rotation,steps*.68f,motion && !idle()?1-std::exp(-since(updated)*25):1.f);
        updated=Clock::now();
        Frame frame{float(hud.x),float(hud.y),hud.rx*scale,hud.ry*scale,
                    motion?age:0,reveal,pulse,0,(ready() || leaving || phase==Phase::Throwing)?alpha:0};
        POINT aim{};
        if(phase==Phase::Aiming) {
            GetCursorPos(&aim);
#ifdef RIFT_TEST
            if(demoCursor)aim=*demoCursor;
#endif
            frame.aimX=aim.x-hud.left;frame.aimY=aim.y-hud.top;
            if(!hud.onDevice(aim) && !(picker.open() && PtInRect(&picker.panel,aim)))
                frame.aimRadius=15+2*std::sin(frame.time*6);
        } else if(phase==Phase::Flying)flight(frame,age/flightDuration);
        else if(ready() && motion)frame.impact=1-ease(age/.28f);
        else if(travel && motion)approach(frame,out);
        graphics->begin(frame);
        if(phase==Phase::Aiming && picker.open())
            picker.draw(*graphics,hud,apps.empty()?nullptr:&apps[selection],aim);
        if(ready() && unstable && age<.72f)hud.slime(*graphics,age);
        if(ready() && age>.35f && !name.empty()) {
            if(toss.moving) {
                bool shift=GetAsyncKeyState(VK_SHIFT)&0x8000;
                bool multi=GetSystemMetrics(SM_CMONITORS)>1;
                hud.title(*graphics,shift?(multi?L"Send to next monitor":L"No second monitor"):L"Drop to minimize");
            }else hud.title(*graphics,name,preview.bands.empty());
        }
        hud.draw(*graphics,frame,rotation,code);
        graphics->end();
        if(leaving && out>=(travel && motion?.54f:.43f))transfer();
        if(ready() && !preview.bands.empty() && !IsWindowVisible(host) && age>=(motion?.258f:.04f))
            SetWindowPos(host,overlay,0,0,0,0,SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOMOVE|SWP_SHOWWINDOW);
    }
    void toggleDevice() {
        if(visible) {
            dismiss();
            ShowWindow(overlay,SW_HIDE);
            visible=false;
        } else {
            place();
            SetWindowPos(overlay,HWND_TOPMOST,0,0,0,0,SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOMOVE);
            visible=true;
        }
    }
    void menu() {
        HMENU popup=CreatePopupMenu();
        AppendMenuW(popup,MF_STRING,1,visible?L"Hide device":L"Show device");
        AppendMenuW(popup,MF_STRING|(prefs.audio?MF_CHECKED:0),4,L"Sound effects");
        if(quickKey)AppendMenuW(popup,MF_STRING|MF_DISABLED,5,L"Quick shot     Alt + Q");
        AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
        AppendMenuW(popup,MF_STRING,3,L"Quit Rift");
        POINT pt;
        GetCursorPos(&pt);
        HWND prior=GetForegroundWindow();
        SetForegroundWindow(overlay);
        int choice=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,overlay,nullptr);
        DestroyMenu(popup);
        if(GetForegroundWindow()==overlay && prior!=overlay)SetForegroundWindow(prior);
        if(choice==1)toggleDevice();
        if(choice==3)PostQuitMessage(0);
        if(choice==4){prefs.audio=!prefs.audio;saveSettings();effects.play(Tick,prefs.audio);}
    }

    LRESULT process(UINT msg,WPARAM key,LPARAM arg) {
        if(msg==TaskbarCreated){setupTray();return 0;}
        POINT p{};
        switch(msg) {
        case TrayEvent:
            if(arg==WM_LBUTTONUP)toggleDevice();
            if(arg==WM_RBUTTONUP)menu();
            return 0;
        case OpenRiftEvent: if(!visible)toggleDevice(); else place();return 0;
        case WM_HOTKEY:
            if(key==1)toggleDevice();
            else if(key==2)finish(false);
            else if(key==4){GetCursorPos(&p);beginQuick(p);}
            return 0;
        case WM_TIMER:
            if(key==1) {
                if(!idle() && (GetAsyncKeyState(VK_ESCAPE)&0x8000)){dismiss();return 0;}
                if(quick && !(GetAsyncKeyState(VK_MENU)&0x8000))releaseQuick();
                draw();
            }
            if(key==3 && holding) {
                // Inactive windows can intermittently lose mouse moves during a fast drag.
                if(GetAsyncKeyState(VK_LBUTTON)&0x8000) {
                    GetCursorPos(&p);ScreenToClient(overlay,&p);
                    process(WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(p.x,p.y));
                }
                else endHold();
            }
            return 0;
        case WM_DISPLAYCHANGE:
            if(graphics){dismiss();configureSurface();place();}
            return 0;
        case WM_SETCURSOR:
            if(phase==Phase::Aiming && !holding) {
                GetCursorPos(&p);
                SetCursor(LoadCursor(nullptr,(picker.open() && picker.hit(p)>=0)?IDC_HAND:IDC_CROSS));return TRUE;
            }
            break;
        case WM_CLOSE: PostQuitMessage(0);return 0;
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_NCHITTEST:
            if(phase==Phase::Landing)return HTTRANSPARENT;
            break;
        case WM_ERASEBKGND: return 1;
        case WheelMessage:
            if(idle())return 0;
            [[fallthrough]];
        case WM_MOUSEWHEEL:
            scroll(GET_WHEEL_DELTA_WPARAM(key),{GET_X_LPARAM(arg),GET_Y_LPARAM(arg)});
            return 0;
        case WM_RBUTTONUP:
            if(!idle())finish(false);else menu();
            return 0;
        case WM_LBUTTONDOWN:
            p={GET_X_LPARAM(arg),GET_Y_LPARAM(arg)};
            ClientToScreen(overlay,&p);
            if(!idle() && !choosing())return 0;
            if(phase==Phase::Aiming && picker.open() && PtInRect(&picker.panel,p)) {
                int i=picker.hit(p);
                if(i<0)return 0;
                auto tile=picker.tiles[i];
                if(tile.current){dismiss();return 0;}
                auto dest=std::find_if(apps.begin(),apps.end(),[&](const Window& item){
                    return !item.tab && item.handle==tile.source && item.alive();
                });
                if(dest==apps.end()){picker.show(overlay,hud,apps,original);return 0;}
                picker.hide();
                tune(int(dest-apps.begin())-selection);
                began=Clock::now();
                draw();return 0;
            }
            if(!hud.onDevice(p)) {
                if(phase==Phase::Aiming)shoot(p);
                else if(ready())finish(true);
                return 0;
            }
            down=p;base=anchor;dragTicks=0;
            holding=true;turning=hud.onDial(p);dragged=false;
            SetCapture(overlay);
            SetTimer(overlay,3,16,nullptr);
            return 0;
        case WM_CAPTURECHANGED:
        case WM_CANCELMODE:
            endHold();return 0;
        case WM_MOUSEMOVE:
            p={GET_X_LPARAM(arg),GET_Y_LPARAM(arg)};
            ClientToScreen(overlay,&p);
            if(holding) {
                if(key&MK_LBUTTON)dragTo(p);
                else endHold();
            }
            if(phase==Phase::Aiming && !hud.onDevice(p)) {
                SetCursor(LoadCursor(nullptr,(picker.open() && picker.hit(p)>=0)?IDC_HAND:IDC_CROSS));return 0;
            }
            SetCursor(LoadCursor(nullptr,(holding&&!turning) ||
                (hud.onDevice(p)&&!hud.onDial(p))?IDC_SIZEALL:IDC_HAND));
            return 0;
        case WM_LBUTTONUP:
            if(holding) {
                if(!turning) {
                    p={GET_X_LPARAM(arg),GET_Y_LPARAM(arg)};
                    ClientToScreen(overlay,&p);
                    dragTo(p);
                }
                endHold();
                if(!dragged) {
                    if(idle())arm(!turning);
                    else if(turning)tune(1);
                    else finish(false);
                }
            }
            return 0;
        }
        return DefWindowProcW(overlay,msg,key,arg);
    }
    static LRESULT CALLBACK proc(HWND window,UINT msg,WPARAM w,LPARAM l) {
        if(msg==WM_NCCREATE) {
            auto self=(App*)((CREATESTRUCTW*)l)->lpCreateParams;
            self->overlay=window;
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        auto self=reinterpret_cast<App*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if(!self)return DefWindowProcW(window,msg,w,l);
        try {return self->process(msg,w,l);}
        catch(const std::exception& error) {
            ShowWindow(window,SW_HIDE);
            MessageBoxA(nullptr,error.what(),"Rift",MB_ICONERROR);
            PostQuitMessage(1);
            return 0;
        }
    }
    void init(HINSTANCE instance) {
        WNDCLASSW cls{};
        cls.lpfnWndProc=proc; cls.lpszClassName=WindowClass; cls.hInstance=instance;
        cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
        cls.hCursor=LoadCursor(nullptr,IDC_ARROW);
        RegisterClassW(&cls);
        DWORD flags=WS_EX_TOOLWINDOW|WS_EX_TOPMOST;
        host=CreateWindowExW(flags|WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP|SS_BLACKRECT,
                             0,0,10,10,nullptr,nullptr,instance,nullptr);
        CreateWindowExW(flags|WS_EX_NOREDIRECTIONBITMAP|WS_EX_NOACTIVATE,WindowClass,L"Rift",WS_POPUP,
                        0,0,10,10,nullptr,nullptr,instance,this);
        if(!overlay || !host)throw std::runtime_error("Could not create the Rift windows.");
        BOOL off=TRUE,enabled=TRUE;
        for(HWND window:{host,overlay})
            DwmSetWindowAttribute(window,DWMWA_TRANSITIONS_FORCEDISABLED,&off,sizeof(off));
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0);
        motion=enabled;
        POINT cursor;GetCursorPos(&cursor);
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromPoint(cursor,MONITOR_DEFAULTTOPRIMARY),&info);
        auto work=info.rcWork;
        int sw=work.right-work.left,sh=work.bottom-work.top;
        int span=std::clamp(std::min(sh/5,sw/6),124,300);
        int radius=std::max(80,std::min({(sw-span*2)/5,int(sh*.268),412}));
        active=this;
        anchor={work.right-span-22,work.bottom-LONG(span*.914f)-20};
        prefs.init();
#ifndef RIFT_TEST
        prefs.load(anchor);
#endif
        hud.dw=span;hud.rx=radius;
        configureSurface();
        HRGN aperture=CreateEllipticRgn(0,0,2*hud.rx+1,2*hud.ry+1);
        if(!SetWindowRgn(host,aperture,FALSE))DeleteObject(aperture);
        quickKey=RegisterHotKey(overlay,4,MOD_ALT|MOD_NOREPEAT,'Q');
        hasShortcut=RegisterHotKey(overlay,1,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'P');
        setupTray();
        toggleDevice();
    }
    ~App() {
        active=nullptr;
        if(quickKey)UnregisterHotKey(overlay,4);
        if(graphics)saveSettings();
        releasePreview();
        if(hasShortcut)UnregisterHotKey(overlay,1);
        if(hasTray)Shell_NotifyIconW(NIM_DELETE,&tray);
        graphics.reset();
        if(overlay)DestroyWindow(overlay);
        if(host)DestroyWindow(host);
    }
};
}
#ifndef RIFT_TEST
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if(auto existing=FindWindowW(WindowClass,nullptr)) {
        DWORD pid=0;
        GetWindowThreadProcessId(existing,&pid);
        AllowSetForegroundWindow(pid);
        PostMessageW(existing,OpenRiftEvent,0,0);
        return 0;
    }
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    int result=1;
    try {
        App app;app.init(instance);
        MSG m{};
        while(GetMessageW(&m,nullptr,0,0)>0){TranslateMessage(&m);DispatchMessageW(&m);}
        result=int(m.wParam);
    } catch(const std::exception& error){ MessageBoxA(nullptr,error.what(),"Rift",MB_ICONERROR); }
    CoUninitialize();
    return result;
}
#endif
