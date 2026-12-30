// Integration fixture. All three windows, including the desktop behind the effect,
// belong to this test process. No desktop recording code is in the release build.
#define RIFT_TEST
#include <windows.h>
// Isolated recording uses native thread-local activation when Windows leaves
// the interactive foreground with another process. -Test still uses real focus.
static bool localFocus=false;
static HWND testOverlay=nullptr;
static HWND currentWindow(){
    return localFocus?GetActiveWindow():GetForegroundWindow();
}
static BOOL activateFixture(HWND h){
    if(!localFocus)return SetForegroundWindow(h);
    SetActiveWindow(h);
    // In this mode, local activation does not reorder topmost windows.
    UINT flags=SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE;
    SetWindowPos(h,HWND_TOPMOST,0,0,0,0,flags);
    if(testOverlay)SetWindowPos(testOverlay,HWND_TOPMOST,0,0,0,0,flags);
    return GetActiveWindow()==h;
}
#define GetForegroundWindow currentWindow
#define SetForegroundWindow activateFixture
#include "rift.cpp"
#include <fstream>
#include <gdiplus.h>
using namespace Gdiplus;

static bool changed=false;
static std::unique_ptr<Bitmap> demoPage,demoCode;
static std::ofstream logFile;
void expect(bool ok,const char* what) {
    logFile<<(ok?"PASS ":"FAIL ")<<what<<std::endl;
    if(!ok)throw std::runtime_error(what);
}
void paintFixture(HWND win,HDC dc) {
    RECT r{}; GetClientRect(win,&r);
    int w=r.right,h=r.bottom;
    if(w<2 || h<2)return;
    int id=GetWindowLongPtrW(win,GWLP_USERDATA);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    if((!id && demoPage) || (id==3 && demoCode)) {
        auto image=id==3?demoCode.get():demoPage.get();
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.DrawImage(image,Gdiplus::Rect(0,0,w,h),9,0,int(image->GetWidth())-18,int(image->GetHeight())-9,UnitPixel);
        return;
    }
    if(id==3) {
        SolidBrush bg(Color(252,246,204)),bar(Color(242,213,106)),ink(Color(49,44,69));
        g.FillRectangle(&bg,0,0,w,h);
        g.FillRectangle(&bar,0,0,w,55);
        Font font(L"Segoe UI",22,FontStyleBold,UnitPixel);
        Font normal(L"Segoe UI",20,FontStyleRegular,UnitPixel);
        g.DrawString(L"Lab notes",-1,&font,PointF(22,10),&ink);
        g.DrawString(L"Shopping list",-1,&font,PointF(24,80),&ink);
        g.DrawString(L"1   Portal fluid\n2   A spare dimension\n3   Milk",-1,&normal,PointF(24,124),&ink);
        return;
    }
    if(!id) {
        LinearGradientBrush grad(Point(0,0),Point(w,h),Color(103,128,210),Color(21,35,80));
        g.FillRectangle(&grad,0,0,w,h);
        for(int j=0;j<18;j++) {
            Pen ring(Color(130,134,220,255),float(4+j*2));
            g.DrawEllipse(&ring,-w/3-j*25,h/10-j*24,w+j*50,h+j*48);
        }
        return;
    }
    bool night=id==2;
    LinearGradientBrush grad(Point(0,0),Point(0,h),night?Color(25,32,88):Color(117,52,140),
                             night?Color(144,194,250):Color(255,171,93));
    g.FillRectangle(&grad,0,0,w,h);
    SolidBrush sun(changed?Color(45,255,118):night?Color(233,241,255):Color(255,222,142));
    g.FillEllipse(&sun,w/2-h/6,h/2-h/5,h/3,h/3);
    for(int i=0;i<150;i++){
        SolidBrush star(Color(165,255,246,206));
        g.FillEllipse(&star,(i*977+324)%w,(i*i*73+12)%(h/2),i%6+1,i%6+1);
    }
    for(int i=0;i<5;i++) {
        std::vector<Point> m;
        for(int x=0;x<=w;x+=4)
            m.push_back(Point(x,int(h*(.53+i*.088+sin(x*.008+4*i)*.062+sin(x*.015+i)*.035+sin(x*.026)*.016))));
        m.push_back({w,h});m.push_back({0,h});
        SolidBrush mountain(Color(111-i*24,night?99-i*15:55-i*9,138-i*20));
        g.FillPolygon(&mountain,m.data(),m.size());
    }
}
LRESULT CALLBACK fixtureProc(HWND win,UINT msg,WPARAM key,LPARAM data) {
    if(msg==WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(win,&ps);
        paintFixture(win,dc);
        EndPaint(win,&ps);
        return 0;
    }
    if(msg==WM_NCHITTEST && GetWindowLongPtrW(win,GWLP_USERDATA)==3)return HTCAPTION;
    return DefWindowProcW(win,msg,key,data);
}
void tick(int ms) {
    auto end=Clock::now()+std::chrono::milliseconds(ms);
    while(Clock::now()<end) {
        MSG msg;
        if(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            TranslateMessage(&msg);DispatchMessageW(&msg);
        } else Sleep(1);
    }
}
bool waitFor(auto predicate,int timeout=1500) {
    auto end=Clock::now()+std::chrono::milliseconds(timeout);
    while(!predicate() && Clock::now()<end)tick(10);
    return predicate();
}
Color sample(App& app,const wchar_t *file=nullptr) {
    DwmFlush();
    RECT area{};
    GetWindowRect(app.original,&area);
    int margin=45;
    area.left=app.hud.left+app.hud.x-int(1.15f*app.hud.rx)-margin;
    area.top=app.hud.top+app.hud.y-int(1.15f*app.hud.ry)-margin;
    int w=app.anchor.x+app.hud.dw+margin-area.left;
    int h=std::max(int(app.anchor.y)+app.hud.dh+margin-int(area.top),int(2.3f*app.hud.ry)+2*margin);
    HDC screen=GetDC(nullptr);
    Bitmap capture(w,h,PixelFormat24bppRGB);
    {
        Graphics g(&capture);
        HDC dc=g.GetHDC();
        BitBlt(dc,0,0,w,h,screen,area.left,area.top,SRCCOPY|CAPTUREBLT);
        g.ReleaseHDC(dc);
    }
    ReleaseDC(nullptr,screen);
    Color c;
    int cx=app.hud.left+app.hud.x-area.left,cy=app.hud.top+app.hud.y-area.top;
    capture.GetPixel(cx,cy,&c);
    Color outside;
    capture.GetPixel(cx-app.hud.rx+12,cy-app.hud.ry+12,&outside);
    expect(outside.GetB()>outside.GetR()+15,"No rectangle outside the rim");
    if(file && GetForegroundWindow()==app.original && app.apps.size()==2) {
        CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
        capture.Save(file,&png,nullptr);
    }
    logFile<<"Sun RGB "<<int(c.GetR())<<","<<int(c.GetG())<<","<<int(c.GetB())<<std::endl;
    return c;
}
// Optionally capture just the test monitor, while one of the fixtures is in
// front. Skip the recording immediately if another application takes focus.
void demo(App& app,RECT area,POINT goal,HWND* fixtures) {
    constexpr int width=1280,height=800;
    const int fps=30;
    std::ofstream video("build/sample.bgra",std::ios::binary);
    HDC screen=GetDC(nullptr),bitmap=CreateCompatibleDC(screen);
    BITMAPINFO desc{};
    desc.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB};
    void *data=nullptr;
    HBITMAP image=CreateDIBSection(screen,&desc,DIB_RGB_COLORS,&data,nullptr,0);
    HGDIOBJ previous=SelectObject(bitmap,image);
    SetStretchBltMode(bitmap,HALFTONE);
    SetBrushOrgEx(bitmap,0,0,nullptr);
    POINT pointer{};
    bool showCursor=false;
    int ripple=-1;
    std::ofstream cues("build/cues.txt");
    auto mark=[&](const char* event) {
        cues<<event<<"="<<int(video.tellp()/(width*height*4)*1000/fps)<<std::endl;
    };
    auto clearFrame=[&](){
        for(HWND h=GetTopWindow(nullptr);h;h=GetWindow(h,GW_HWNDNEXT)){
            RECT rect{},intersection{};
            if(!IsWindowVisible(h)||IsIconic(h)||!GetWindowRect(h,&rect)||!IntersectRect(&intersection,&area,&rect))continue;
            BOOL hidden=FALSE;
            DwmGetWindowAttribute(h,DWMWA_CLOAKED,&hidden,sizeof(hidden));
            if(hidden)continue;
            DWORD pid=0;GetWindowThreadProcessId(h,&pid);
            if(pid!=GetCurrentProcessId())return false;
            if(h==GetForegroundWindow())return EqualRect(&area,&intersection)!=0;
        }
        return false;
    };
    auto frame=[&](int repeat=1) {
        DwmFlush();
        DWORD pid=0;
        GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        if(pid!=GetCurrentProcessId() || !clearFrame())throw std::runtime_error("Test workspace lost focus");
        StretchBlt(bitmap,0,0,width,height,screen,area.left,area.top,area.right-area.left,area.bottom-area.top,SRCCOPY|CAPTUREBLT);
        if(showCursor) {
            Graphics art(bitmap);
            art.SetSmoothingMode(SmoothingModeAntiAlias);
            art.TranslateTransform((pointer.x-area.left)*float(width)/(area.right-area.left),
                                   (pointer.y-area.top)*float(height)/(area.bottom-area.top));
            if(ripple>=0 && ripple<8) {
                float radius=9+4*ripple;
                Pen halo(Color(230-26*ripple,209,255,138),4.f);
                art.DrawEllipse(&halo,-radius,-radius,2*radius,2*radius);
                if(ripple<3)art.ScaleTransform(.82f,.82f);
                ++ripple;
            }
            PointF arrow[]={{0,0},{1,29},{8,22},{14,34},{20,31},{14,19},{24,19}};
            SolidBrush white(Color(255,255,255));
            Pen dark(Color(13,20,45),2.f);
            art.FillPolygon(&white,arrow,7);
            art.DrawPolygon(&dark,arrow,7);
        }
        GdiFlush();
        while(repeat-->0)video.write(static_cast<const char*>(data),width*height*4);
    };
    auto at=[](float s){return Clock::now()-std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(s));};
    const int sw=area.right-area.left,sh=area.bottom-area.top;
    if(GetFileAttributesW(L"build/browser.png")!=INVALID_FILE_ATTRIBUTES && GetFileAttributesW(L"build/editor.png")!=INVALID_FILE_ATTRIBUTES) {
        demoPage=std::make_unique<Bitmap>(L"build/browser.png");
        demoCode=std::make_unique<Bitmap>(L"build/editor.png");
        expect(demoPage->GetLastStatus()==Ok && demoCode->GetLastStatus()==Ok,"Safe demo captures loaded");
        SetWindowTextW(fixtures[0],L"Orbital Atlas  \u2014  Google Chrome");
        InvalidateRect(GetForegroundWindow(),nullptr,FALSE);
        UpdateWindow(GetForegroundWindow());
    }
    app.anchor={area.left+sw*83/100,area.top+sh*72/100};
    app.place();
    goal={area.left+sw*66/100,area.top+sh*42/100};
    int w=sw*37/100,h=w*3/4;
    POINT start{area.left+sw/21,area.top+sh*32/100};
    HWND note=CreateWindowExW(WS_EX_APPWINDOW,L"RiftFixture",L"orbit.js - Visual Studio Code",WS_POPUP,
        start.x,start.y,w,h,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    SetWindowLongPtrW(note,GWLP_USERDATA,3);
    ShowWindow(note,SW_SHOWNOACTIVATE);UpdateWindow(note);
    SetForegroundWindow(fixtures[2]);
    tick(100);
    POINT grab{start.x+w/2,start.y+h/34};
    POINT device{app.anchor.x+app.hud.dw/3,app.anchor.y+app.hud.dh/2};
    showCursor=true;
    pointer=device;
    app.demoCursor=&pointer;
    auto tween=[](POINT a,POINT b,float f){
        return POINT{LONG(std::lerp(float(a.x),float(b.x),f)),LONG(std::lerp(float(a.y),float(b.y),f))};
    };
    auto click=[&](){
        POINT pt=pointer;ScreenToClient(app.overlay,&pt);
        app.process(WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(pt.x,pt.y));
        app.process(WM_LBUTTONUP,0,MAKELPARAM(pt.x,pt.y));
        ripple=0;
    };
    auto move=[&](POINT p,int n) {
        POINT a=pointer;
        for(int i=1;i<=n;i++){
            pointer=tween(a,p,ease(i/float(n)));
            app.draw();frame();
        }
    };
    auto fire=[&](HWND target,POINT point,bool first) {
        click();
        expect(app.picker.open() && app.picker.tiles.size()==4,"Gun click shows all four open windows");
        auto tile=std::find_if(app.picker.tiles.begin(),app.picker.tiles.end(),
            [&](auto& t){return t.source==target;});
        expect(tile!=app.picker.tiles.end() && tile->thumbnail,"Destination is visible in the grid");
        auto b=tile->box;
        for(int i=0;i<6;i++){app.draw();frame();}
        move({(b.left+b.right)/2,(b.top+b.bottom)/2},first?12:8);
        frame(first?8:3);
        mark(first?"pick":"pick2");
        click();
        expect(!app.picker.open() && app.phase==Phase::Aiming && app.apps[app.selection].handle==target,
               "Clicking a window selects it and leaves the device aimed");
        move(point,9);
        mark(first?"shot":"shot2");
        click();
        expect(app.phase==Phase::Flying,"Target click fires a shot");
        app.unstable=false;
        for(int i=0;i<app.flightDuration*fps;++i) {
            app.began=at(i/float(fps));app.draw();frame();
        }
        app.land();
    };
    frame(7);
    POINT entry{area.left+sw*46/100,area.top+sh*44/100};
    fire(fixtures[0],entry,true);
    for(int i=0;i<26;i++){
        pointer=tween({entry.x+app.hud.rx/3,entry.y+app.hud.ry/4},entry,ease((i-10)/14.f));
        app.began=at(i/float(fps));app.draw();frame();
    }
    mark("travel");
    click();
    expect(app.phase==Phase::Traveling,"Click inside portal initiates the pull-through");
    for(int i=0;i<=24;i++) {
        showCursor=i<7;
        app.began=at(i/float(fps));app.draw();frame();
    }
    expect(GetForegroundWindow()==fixtures[0] && app.phase==Phase::Landing,"Trip arrives in the selected window");
    for(int i=0;i<=12;i++){app.began=at(i/float(fps));app.draw();frame();}
    expect(app.idle(),"Landing restores the device");
    frame(8);
    // Bring the sample editor forward over the newly reached browser.
    SetWindowPos(note,app.overlay,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    showCursor=true;
    move(device,12);
    fire(fixtures[1],goal,false);
    for(int i=0;i<24;++i) {
        pointer=tween(goal,grab,ease((i-5)/18.f));
        app.began=at(i/float(fps));app.draw();frame();
    }
    const auto originalStyle=GetWindowLongPtrW(note,GWL_EXSTYLE)&WS_EX_TOPMOST;
    expect(app.startMove(note,grab),"Window move begins");
    app.drop(note,grab,false);
    expect(WindowFromPoint(goal)==app.overlay && !IsIconic(note),"Missed drop restores the portal");
    expect(app.startMove(note,grab),"Second window move begins");
    expect((GetWindowLongPtrW(note,GWL_EXSTYLE)&WS_EX_TOPMOST)==originalStyle,"Window topmost flag preserved");
    int index=0;
    auto glide=[&](POINT dest,int count){
        POINT a=pointer;
        for(int i=1;i<=count;i++) {
            float u=ease(i/float(count));
            pointer=tween(a,dest,u);
            pointer.y-=LONG(22*std::sin(u*3.14159f));
            SetWindowPos(note,nullptr,pointer.x-w/2,pointer.y-h/34,w,h,SWP_NOACTIVATE|SWP_NOZORDER);
            app.toss.hover(pointer,goal,app.hud.rx,app.hud.ry);
            app.began=at(1.1f+index++/float(fps));app.draw();frame();
        }
    };
    glide({goal.x-app.hud.rx/4,goal.y+10},22);
    expect(app.toss.dimmed && app.toss.shown.right-app.toss.shown.left<w/2,"Window shrinks before release");
    frame(3);
    glide({goal.x-app.hud.rx*17/10,goal.y+sh/17},16);
    RECT actual{};GetWindowRect(note,&actual);
    expect(!app.toss.dimmed && !IsWindowVisible(app.toss.surface) && actual.right-actual.left==w &&
           !(GetWindowLongPtrW(note,GWL_EXSTYLE)&WS_EX_LAYERED),"Pulling away restores the full window");
    frame(3);
    glide(goal,17);
    expect(app.toss.dimmed && app.toss.ghost,"Returning to portal resumes suction");
    frame(4);
    showCursor=false;
    mark("drop");
    logFile<<"Drop ms "<<int(video.tellp()/(width*height*4)*1000/fps)<<std::endl;
    app.drop(note,goal,false);
    tick(30);
    expect(app.phase==Phase::Throwing,"Window drop starts the throw");
    for(int i=0;i<=14;i++){app.began=at(i/float(fps));app.draw();frame();}
    for(int i=0;i<=8;i++){app.began=at(i/float(fps));app.draw();frame();}
    expect(IsIconic(note) && !(GetWindowLongPtrW(note,GWL_EXSTYLE)&WS_EX_LAYERED),"Drop minimizes the window and restores opacity");
    DestroyWindow(note);
    frame(8);
    app.demoCursor=nullptr;
    demoPage.reset();demoCode.reset();
    SelectObject(bitmap,previous);
    DeleteObject(image);DeleteDC(bitmap);ReleaseDC(nullptr,screen);
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR command,int) {
    wchar_t file[MAX_PATH]={};
    GetModuleFileNameW(nullptr,file,MAX_PATH);
    *wcsrchr(file,L'\\')=0;
    SetCurrentDirectoryW(file);
    SetCurrentDirectoryW(L"..");
    logFile.open("build/test.txt");
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    GdiplusStartupInput in;
    ULONG_PTR token;
    GdiplusStartup(&token,&in,nullptr);
    int result=1;
    try {
        WNDCLASSW cls{};
        cls.lpfnWndProc=fixtureProc;cls.lpszClassName=L"RiftFixture";cls.hInstance=instance;
        RegisterClassW(&cls);
        POINT pos{};
        GetCursorPos(&pos);
        MONITORINFO monitor{sizeof(monitor)};
        GetMonitorInfoW(MonitorFromPoint(pos,MONITOR_DEFAULTTOPRIMARY),&monitor);
        RECT r=monitor.rcMonitor;
        localFocus=wcsstr(command,L"--isolated")!=nullptr;
        if(localFocus)logFile<<"Isolated desktop test using thread-local activation"<<std::endl;
        HWND fixtures[3];
        for(int i=2;i>=0;i--) {
            const wchar_t* names[]={L"Rift test workspace",L"Sunset Valley   \u2014   Photos",L"Blue Moon   \u2014   Gallery"};
            fixtures[i]=CreateWindowExW(WS_EX_APPWINDOW,cls.lpszClassName,names[i],WS_POPUP,r.left,r.top,
                                r.right-r.left,r.bottom-r.top,nullptr,nullptr,instance,nullptr);
            SetWindowLongPtrW(fixtures[i],GWLP_USERDATA,i);
            ShowWindow(fixtures[i],SW_SHOW);
            UpdateWindow(fixtures[i]);
        }
        if(localFocus)SetWindowPos(fixtures[0],HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        SetForegroundWindow(fixtures[0]);tick(120);
        logFile<<"Waiting for the test workspace to be activated"<<std::endl;
        for(int i=0;i<(localFocus?5:600) && GetForegroundWindow()!=fixtures[0];i++) {
            HWND front=GetForegroundWindow();
            if(!front || front==fixtures[1] || front==fixtures[2] || i==10)
                SetForegroundWindow(fixtures[0]);
            tick(100);
        }
        expect(GetForegroundWindow()==fixtures[0],"Test backdrop focused");
        // Keep sample destinations in a fixed order, even after taskbar activation.
        SetWindowPos(fixtures[1],localFocus?HWND_TOP:fixtures[0],0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        SetWindowPos(fixtures[2],fixtures[1],0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        App app;
        app.init(instance);
        testOverlay=app.overlay;
        app.motion=true;
        app.rng.seed(13);
        expect(app.quickKey,"Quick shot hotkey registered");
        tick(90);
        expect(GetForegroundWindow()==fixtures[0],"Device leaves work app focused");
        auto body=[&]{return POINT{app.anchor.x+app.hud.dw/3,app.anchor.y+app.hud.dh/2};};
        expect(WindowFromPoint(body())==app.overlay,"Device receives input");
        expect(WindowFromPoint({app.anchor.x+3,app.anchor.y+3})==fixtures[0],"Device corners click through");
        auto point=[&](POINT p){ScreenToClient(app.overlay,&p);return MAKELPARAM(p.x,p.y);};
        auto drag=[&](POINT p,int dx,int dy) {
            app.process(WM_LBUTTONDOWN,MK_LBUTTON,point(p));
            p.x+=dx;p.y+=dy;
            app.process(WM_MOUSEMOVE,MK_LBUTTON,point(p));
            app.process(WM_LBUTTONUP,0,point(p));
        };
        POINT location{r.left+(r.right-r.left)*62/100,r.top+(r.bottom-r.top)*50/100};
        drag(body(),location.x-app.anchor.x,location.y-app.anchor.y);
        expect(app.anchor.x==location.x && app.anchor.y==location.y && app.idle(),"Drag repositions the device without opening it");
        // Large, alternating jumps with no idle time between input events.
        auto grab=body();
        app.process(WM_LBUTTONDOWN,MK_LBUTTON,point(grab));
        bool intact=true;
        std::vector<POINT> positions{app.anchor};
        for(int i=0;i<8;i++) {
            POINT p{r.left+(r.right-r.left)*(i%2?76:16)/100,r.top+(r.bottom-r.top)*(i%3?23:68)/100};
            app.process(WM_MOUSEMOVE,MK_LBUTTON,point(p));
            RECT bounds{};
            positions.push_back(app.anchor);
            int region=GetWindowRgnBox(app.overlay,&bounds);
            intact &= app.movingDevice() && region==ERROR;
            if(i>=1) {
                // Sample all points from one frame. A new presentation can occur
                // between successive GetPixel calls directly on the screen.
                HDC screen=GetDC(nullptr);
                HDC snapshot=CreateCompatibleDC(screen);
                HBITMAP pixels=CreateCompatibleBitmap(screen,r.right-r.left,r.bottom-r.top);
                auto prior=SelectObject(snapshot,pixels);
                BitBlt(snapshot,0,0,r.right-r.left,r.bottom-r.top,screen,r.left,r.top,SRCCOPY|CAPTUREBLT);
                bool whole=std::any_of(positions.begin(),positions.end(),[&](POINT at){
                    auto pixel=[&](int u,int v){
                        return GetPixel(snapshot,at.x-r.left+int(u*app.hud.scale),at.y-r.top+int(v*app.hud.scale));
                    };
                    auto top=pixel(418,222),middle=pixel(500,680),bottom=pixel(1060,1070);
                    return top!=CLR_INVALID && middle!=CLR_INVALID && bottom!=CLR_INVALID &&
                        GetGValue(top)>190 && GetRValue(middle)>128 && GetRValue(bottom)>180;
                });
                if(!whole || region!=ERROR)logFile<<"Move "<<i<<" region "<<region<<" whole "<<whole<<std::endl;
                intact &= whole;
                SelectObject(snapshot,prior);
                DeleteObject(pixels);
                DeleteDC(snapshot);
                ReleaseDC(nullptr,screen);
            }
        }
        expect(intact,"Fast drags keep the capsule, body and handle visible");
        app.process(WM_LBUTTONUP,0,point(grab));
        expect(app.anchor.x==location.x && app.anchor.y==location.y && WindowFromPoint({location.x+3,location.y+3})==fixtures[0],
               "Release uses the last pointer position and restores click-through");
        app.process(WM_LBUTTONDOWN,MK_LBUTTON,point(body()));
        app.process(WM_MOUSEMOVE,MK_LBUTTON,point({grab.x-18,grab.y+15}));
        app.process(WM_CANCELMODE,0,0);
        expect(!app.holding && WindowFromPoint({app.anchor.x+3,app.anchor.y+3})==fixtures[0],"Interrupted drag restores click-through");
        drag(body(),18,-15);
        app.process(WM_LBUTTONDOWN,MK_LBUTTON,point(body()));
        app.process(WM_LBUTTONUP,0,point(body()));
        POINT goal{r.left+(r.right-r.left)*39/100,r.top+(r.bottom-r.top)*43/100};
        auto click=[&](POINT p) {
            app.process(WM_LBUTTONDOWN,MK_LBUTTON,point(p));
            app.process(WM_LBUTTONUP,0,point(p));
        };
        expect(app.phase==Phase::Aiming && app.preview.bands.empty(),"Click arms the device before opening");
        expect(WindowFromPoint(goal)==app.overlay,"The next click is intercepted only while aiming");
        expect(app.wheelHook!=nullptr && app.escape,"Scroll and Esc captured");
        expect(app.picker.open() && app.picker.tiles.size()==3,"All open windows appear together");
        expect(app.picker.tiles.back().current,"Grid identifies the current window");
        click(goal);
        expect(!app.picker.open() && app.phase==Phase::Flying,"Outside click shoots without an extra selection");
        expect(GetForegroundWindow()==fixtures[0],"Aiming preserves original app focus");
        tick(1030);
        logFile<<"Selected: "<<std::string(app.name.begin(),app.name.end())<<std::endl;
        expect(app.name==L"Photos  /  Sunset Valley","App name precedes the document");
        expect(app.code==L"PHOTOS","Display names the selected app");
        expect(waitFor([&]{return app.ready();}) && app.apps.size()==2,"Exclude origin and overlays");
        expect(!app.preview.bands.empty(),"Live DWM registration");
        expect(GetForegroundWindow()==fixtures[0],"Preview preserves input focus");
        auto a=sample(app,L"build/cartoon.png");
        int x=app.hud.left+app.hud.x,y=app.hud.top+app.hud.y;
        expect(x==goal.x && y==goal.y,"Portal is centered at the exact target");
        drag(body(),-18,15);
        expect(app.hud.x+app.hud.left==goal.x && app.hud.y+app.hud.top==goal.y,"Moving the device leaves the portal in place");
        drag(body(),18,-15);
        expect(WindowFromPoint({x,y})==app.overlay,"Portal receives input");
        expect(WindowFromPoint({x-app.hud.rx,y-app.hud.ry})==fixtures[0],"Portal corners click through");
        auto topmost=[](HWND h){return (GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;};
        expect(!topmost(fixtures[2]) && app.startMove(fixtures[2],goal),"Start dragging a regular window");
        expect(!topmost(app.overlay) && !topmost(app.host) && !topmost(fixtures[2]),
               "Both portal layers leave the topmost group");
        app.cancelMove();
        expect(topmost(app.overlay) && topmost(app.host) && !topmost(fixtures[2]),
               "Cancel restores both portal layers and leaves the window unchanged");
        changed=true;
        InvalidateRect(app.apps[0].handle,nullptr,FALSE);
        tick(180);
        auto b=sample(app);
        changed=false;
        InvalidateRect(app.apps[0].handle,nullptr,FALSE);
        app.process(WM_MOUSEWHEEL,MAKEWPARAM(0,-120),0);
        tick(320);
        expect(app.selection==1 && app.code==L"GALLERY","Dial advances one destination");
        POINT knob{app.anchor.x+LONG(786*app.hud.scale),app.anchor.y+LONG(626*app.hud.scale)};
        drag(knob,0,std::max(16,app.hud.dw/9));
        expect(app.selection==0 && app.ready() && app.anchor.x==location.x,"Rotating the dial leaves the device in place");
        auto gallery=app.apps[1].handle;
        ShowWindow(gallery,SW_SHOWMINNOACTIVE);
        logFile<<"Minimized sample "<<IsIconic(gallery)<<std::endl;
        app.tune(1);tick(330);
        expect(app.minimized && !app.preview.bands.empty(),"Cached preview attached for minimized window");
        sample(app,L"build/minimized.png");
        ShowWindow(gallery,SW_SHOWNOACTIVATE);
        app.checked-=std::chrono::seconds(1);app.draw();
        expect(!app.minimized && !app.preview.bands.empty(),"Live preview recovers after restore");

        tick(120);
        app.tune(1);
        expect(app.selection==0,"Wraparound");
        app.process(WM_RBUTTONUP,0,0);
        expect(waitFor([&]{return app.idle();}),"Cancel closes portal");
        expect(app.preview.bands.empty(),"Cancel releases thumbnail");
        expect(GetForegroundWindow()==fixtures[0],"Cancel keeps original window");
        expect(WindowFromPoint({x,y})==fixtures[0],"Dismiss releases all portal hit area");
        app.process(WM_HOTKEY,1,0);
        expect(!IsWindowVisible(app.overlay),"Hide");
        app.process(WM_HOTKEY,1,0);
        click(body());app.process(WM_RBUTTONUP,0,0);
        expect(!app.picker.open() && app.idle() && WindowFromPoint(goal)==fixtures[0],"Right-click leaves aiming without sending a click");
        click(body());click(goal);tick(985);
        expect(app.ready(),"Reopen");
        HWND dest=app.apps[0].handle;
        click(goal);tick(180);
        expect(app.phase==Phase::Traveling && !app.latched && GetForegroundWindow()==fixtures[0],"Pull starts before app focus changes");
        expect(waitFor([&]{return app.phase==Phase::Landing;}),"Destination flash after transfer");
        waitFor([&]{return app.idle();});
        expect(app.idle() && GetForegroundWindow()==dest,"Travel focuses the selected window");
        expect(a.GetR()>200 && b.GetR()<90 && b.GetG()>200,"Thumbnail displays changed source content");
        expect(app.code==L"C-137","Idle restores dimension code");
        expect(WindowFromPoint(goal)==dest,"Idle restores normal clicks");
        if(wcsstr(command,L"--demo") || localFocus) {

            SetForegroundWindow(fixtures[1]);
            SetForegroundWindow(fixtures[0]);tick(120);
            demo(app,r,goal,fixtures);
            tick(70);
            dest=GetForegroundWindow();
        }
        app.saveSettings();Preferences copy;copy.init();POINT saved{};copy.load(saved);
        expect(copy.audio==app.prefs.audio && saved.x==app.anchor.x && saved.y==app.anchor.y,"Preferences round trip");
        app.beginQuick(goal);app.scroll(-40,goal);
        expect(app.quick && app.ready() && app.selection==1,"Quick shot handles a partial wheel flick");
        app.releaseQuick();expect(app.phase==Phase::Traveling,"Quick release initiates travel");
        app.process(WM_HOTKEY,2,0);
        expect(app.idle() && !app.wheelHook,"Escape cancels and releases the wheel");
        click(body());app.spin(6,true);
        expect(app.randomSpin && app.phase==Phase::Flying,"Fast dial spin initiates a random shot");
        app.dismiss();
        auto rect=mapped({900,500,1450,1000},{0,0,1600,1050},{-1280,0,0,760});
        expect(rect.left==-550 && rect.top==260 && rect.right==0,"Monitor transfer keeps the window visible");
        app.motion=false;
        click(body());click(goal);tick(180);
        expect(app.ready() && GetForegroundWindow()==dest,"Reduced motion skips flight");
        DestroyWindow(app.apps[0].handle);waitFor([&]{return app.apps.size()==1;});
        expect(app.apps.size()==1 && app.apps.front().alive(),"Closed destination skipped");
        app.process(WM_HOTKEY,2,0);waitFor([&]{return app.idle();});
        expect(app.idle() && IsWindowVisible(app.overlay),"Floating device stays visible");
        click(body());app.began-=std::chrono::seconds(21);app.draw();
        expect(app.idle() && !app.escape,"Aim timeout restores normal input");
        result=0;
    }catch(const std::exception& e){logFile<<e.what()<<std::endl;}
    GdiplusShutdown(token);
    CoUninitialize();
    return result;
}
