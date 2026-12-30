// Demo-only process. Use a separate, non-interactive Windows desktop and fresh
// profiles. The only windows eligible for a frame belong to these two processes.
#include <windows.h>
#include <gdiplus.h>
#include <fstream>
#include <filesystem>
#include "tabs.h"
using std::wstring;
namespace fs=std::filesystem;
std::ofstream logFile;
HWND findWindow(DWORD pid,const wchar_t* needle) {
    struct Target {DWORD pid;const wchar_t* match;HWND result;};
    Target target{pid,needle,nullptr};
    EnumWindows([](HWND h,LPARAM l)->BOOL {
        auto& item=*reinterpret_cast<Target*>(l);
        DWORD owner=0;GetWindowThreadProcessId(h,&owner);
        if(owner!=item.pid || !IsWindowVisible(h))return TRUE;
        wchar_t name[512]{};
        GetWindowTextW(h,name,512);
        if(!wcsstr(name,item.match))return TRUE;
        item.result=h;
        return FALSE;
    },LPARAM(&target));
    return target.result;
}
PROCESS_INFORMATION launch(wstring args,wchar_t* desktop=nullptr) {
    STARTUPINFOW si{sizeof(si)};si.lpDesktop=desktop;
    PROCESS_INFORMATION pi{};
    if(!CreateProcessW(nullptr,args.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi))
        logFile<<"Launch failed "<<GetLastError()<<std::endl;
    if(pi.hThread)CloseHandle(pi.hThread);
    return pi;
}
bool save(HWND window,const wchar_t* file) {
    if(!window)return false;
    RECT r{};GetWindowRect(window,&r);
    int w=r.right-r.left,h=r.bottom-r.top;
    HDC screen=GetDC(nullptr),dc=CreateCompatibleDC(screen);
    HBITMAP bmp=CreateCompatibleBitmap(screen,w,h);
    auto old=SelectObject(dc,bmp);
    BOOL ok=PrintWindow(window,dc,2);
    SelectObject(dc,old);
    {
        Gdiplus::Bitmap image(bmp,nullptr);
        CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
        ok=ok && image.Save(file,&png,nullptr)==Gdiplus::Ok;
    }
    DeleteObject(bmp);DeleteDC(dc);ReleaseDC(nullptr,screen);
    logFile<<"Frame "<<w<<" x "<<h<<" saved "<<ok<<std::endl;
    return ok;
}
int record() {
    logFile.open("build/studio.txt");
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Gdiplus::GdiplusStartupInput in;ULONG_PTR token;
    GdiplusStartup(&token,&in,nullptr);
    wchar_t local[MAX_PATH]={};
    GetEnvironmentVariableW(L"LOCALAPPDATA",local,MAX_PATH);
    wstring root=fs::absolute("build").wstring()+L"\\studio-"+std::to_wstring(GetCurrentProcessId());
    fs::create_directories(root+L"\\editor\\User");
    std::ofstream(fs::path(root+L"\\editor\\User\\settings.json"))<<R"({"chat.disableAIFeatures":true,"workbench.startupEditor":"none","workbench.colorTheme":"Default Dark Modern","workbench.activityBar.location":"hidden","editor.fontSize":22,"editor.lineHeight":32,"editor.minimap.enabled":false,"breadcrumbs.enabled":false,"workbench.tips.enabled":false,"telemetry.telemetryLevel":"off","update.mode":"none","workbench.sideBar.location":"left","window.title":"orbit.js — Visual Studio Code","workbench.layoutControl.enabled":false})";
    auto chrome=launch(L"\"C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe\" --user-data-dir=\""+root+L"\\chrome\" --disable-extensions --disable-sync --disable-background-networking --no-first-run --no-default-browser-check --disable-gpu --window-size=1440,920 http://127.0.0.1:38437/ http://127.0.0.1:38437/?moon http://127.0.0.1:38437/?ring");
    auto editor=launch(L"\""+wstring(local)+L"\\Programs\\Microsoft VS Code\\Code.exe\" --user-data-dir=\""+root+L"\\editor\" --disable-gpu --disable-extensions --skip-welcome --new-window \""+fs::absolute("demo/orbit.js").wstring()+L"\"");
    HWND page=nullptr,code=nullptr;
    for(int n=0;n<150 && (!page || !code);++n) {
        Sleep(300);
        page=findWindow(chrome.dwProcessId,L"Orbit");
        code=findWindow(editor.dwProcessId,L"orbit.js");
    }
    logFile<<"Chrome "<<!!page<<" Code "<<!!code<<std::endl;
    if(page)SetWindowPos(page,HWND_TOP,10,10,1440,920,SWP_SHOWWINDOW);
    if(code)SetWindowPos(code,HWND_TOP,30,30,960,720,SWP_SHOWWINDOW);
    Sleep(2800);
    if(code) {
        GUITHREADINFO info{sizeof(info)};
        if(GetGUIThreadInfo(GetWindowThreadProcessId(code,nullptr),&info) && info.hwndFocus && GetAncestor(info.hwndFocus,GA_ROOT)==code) {
            PostMessageW(info.hwndFocus,WM_KEYDOWN,VK_ESCAPE,1);
            PostMessageW(info.hwndFocus,WM_KEYUP,VK_ESCAPE,0xc0000001);
        }
        Sleep(800);
    }
    if(page)SetForegroundWindow(page);
    bool a=save(page,L"build/browser.png"),b=save(code,L"build/editor.png");
    bool found=false;
    if(page) {
        BrowserTabs tabs;
        tabs.scan({page});
        for(int i=0;i<90;i++) {
            Sleep(100);
            auto items=tabs.take();
            if(items.empty())continue;
            logFile<<"Other tabs "<<items.size()<<std::endl;
            for(auto& item:items)logFile<<std::string(item.name.begin(),item.name.end())<<std::endl;
            tabs.select(items.front().id);
            Sleep(3500);
            save(page,L"build/selected.png");
            found=items.size()==2 && (findWindow(chrome.dwProcessId,L"Moon") || findWindow(chrome.dwProcessId,L"Ring"));
            break;
        }
        logFile<<"Selected a background tab "<<found<<std::endl;
    }
    for(auto pid:{chrome.dwProcessId,editor.dwProcessId}) {
        if(!pid)continue;
        EnumWindows([](HWND h,LPARAM l)->BOOL{
            DWORD owner=0;GetWindowThreadProcessId(h,&owner);
            if(owner==DWORD(l)&&IsWindowVisible(h))PostMessageW(h,WM_CLOSE,0,0);
            return TRUE;
        },pid);
    }
    for(auto h:{chrome.hProcess,editor.hProcess})if(h){WaitForSingleObject(h,2500);CloseHandle(h);}
    Gdiplus::GdiplusShutdown(token);
    return a&&b&&found?0:1;
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR command,int) {
    if(wcsstr(command,L"--capture"))return record();
    wstring name=L"Rift_Demo_"+std::to_wstring(GetCurrentProcessId());
    HDESK desk=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
    if(!desk)return 3;
    auto child=launch(L"\""+fs::absolute("build/Studio.exe").wstring()+L"\" --capture",name.data());
    DWORD rc=4;
    if(child.hProcess){
        WaitForSingleObject(child.hProcess,100000);
        GetExitCodeProcess(child.hProcess,&rc);
        CloseHandle(child.hProcess);
    }
    CloseDesktop(desk);
    return int(rc);
}
