// DriveHUD VI, 2026-12-13. GPL-3.0-or-later
#include "base.hpp"
#include "telemetry.hpp"
#include "hud.hpp"
#include "menu.hpp"

namespace {
struct Surface {
    HDC dc=CreateCompatibleDC(nullptr);
    HBITMAP dib=nullptr;
    HGDIOBJ old=nullptr;
    int w=0,h=0;
    void* bits=nullptr;
    Surface()=default;
    Surface(const Surface&)=delete;
    ~Surface(){
        if(old)SelectObject(dc,old);
        if(dib)DeleteObject(dib);
        if(dc)DeleteDC(dc);
    }
    bool resize(int width,int height){
        if(!dc||width<=0||height<=0)return false;
        if(dib&&w==width&&h==height)return true;
        BITMAPINFO bi{};
        auto& b=bi.bmiHeader;
        b.biSize=sizeof(b);b.biWidth=width;b.biHeight=-height;
        b.biPlanes=1;b.biBitCount=32;b.biCompression=BI_RGB;
        void* pixels=nullptr;
        auto next=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);
        if(!next)return false;
        auto prev=SelectObject(dc,next);
        if(!prev||prev==HGDI_ERROR){DeleteObject(next);return false;}
        if(!old)old=prev;
        if(dib)DeleteObject(dib);
        dib=next;w=width;h=height;bits=pixels;
        return true;
    }
    bool render(const Layout& l,const Drive& d,const Options& o,const Menu* menu=nullptr){
        if(!resize(l.w,l.h))return false;
        Bitmap bitmap(w,h,w*4,PixelFormat32bppPARGB,static_cast<BYTE*>(bits));
        if(bitmap.GetLastStatus()!=Ok)return false;
        Graphics g(&bitmap);
        if(g.Clear(Color(0,0,0,0))!=Ok)return false;
        if(menu)draw_menu(g,l,*menu,o);
        else draw(g,l,d,o);
        g.Flush(FlushIntentionSync);
        return g.GetLastStatus()==Ok;
    }
    bool show(HWND overlay, POINT to){
        POINT from{};
        SIZE size{w,h};
        BLENDFUNCTION alpha{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        return UpdateLayeredWindow(overlay,nullptr,&to,&size,dc,&from,0,&alpha,ULW_ALPHA)!=FALSE;
    }
};
#ifndef DRIVEHUDVI_TEST
LRESULT CALLBACK glass(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_NCHITTEST)return HTTRANSPARENT;
    if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    return DefWindowProcW(hwnd,msg,wp,lp);
}
void main_loop(HWND overlay,HWND panel,uintptr_t base){
    wchar_t path[32768]{};
    DWORD count=GetModuleFileNameW(g_module,path,32768);
    if(!count||count>=32768)return;
    std::wstring file(path,count);
    file.resize(file.find_last_of(L"\\/")+1);file+=L"DriveHUDVI.ini";
    Options o;o.load(file.c_str());
    Drive d;
    Surface surface,settings;
    Menu menu;
    bool panelVisible=false;
    RECT prev{};POINT prior{};
    HWND game=nullptr;
    ULONGLONG tick=0,recheck=0;
    bool visible=false;
    auto hide=[&](){
        if(visible)ShowWindow(overlay,SW_HIDE);
        visible=false;d=Drive{};
    };
    while(g_running&&IsWindow(overlay)){
        MSG m{};
        while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){
            if(m.message==WM_QUIT)return;
            TranslateMessage(&m);DispatchMessageW(&m);
        }
        auto now=GetTickCount64();
        if(now>=recheck||!IsWindow(game)){
            game=find_game_window();recheck=now+1200;
        }
        bool focus=game&&GetForegroundWindow()==game&&!IsIconic(game);
        auto down=[](int k){return (GetAsyncKeyState(k)&0x8000)!=0;};
        bool changed=menu.poll(o,focus,down);
        if(changed)menu.failed=!o.save(file.c_str());
        RECT r{};POINT pos{};
        bool ready=focus&&GetClientRect(game,&r)&&r.right>=400&&r.bottom>=300&&ClientToScreen(game,&pos);
        if(menu.open&&ready){
            if(!panelVisible||changed||!EqualRect(&r,&prev)||pos.x!=prior.x||pos.y!=prior.y){
                auto l=panel_layout(r.right,r.bottom);
                POINT dest{pos.x+l.x,pos.y+l.y};
                if(settings.render(l,d,o,&menu)&&GetForegroundWindow()==game&&settings.show(panel,dest)){
                    if(!panelVisible)ShowWindow(panel,SW_SHOWNOACTIVATE);
                    panelVisible=true;prev=r;prior=pos;
                }else{
                    ShowWindow(panel,SW_HIDE);panelVisible=false;menu.open=false;
                }
            }
        }else if(panelVisible){
            ShowWindow(panel,SW_HIDE);panelVisible=false;
        }
        Sample data;
        if(!ready||!o.enabled||!sample(base,data)){
            hide();Sleep(!focus?90:menu.open?12:20);continue;
        }
        d.update(data,std::min(.15f,(now-tick)*.001f));tick=now;
        auto l=layout(o,d.last.driving,r.right,r.bottom);
        pos.x+=l.x;pos.y+=l.y;
        if(surface.render(l,d,o)&&GetForegroundWindow()==game&&surface.show(overlay,pos)){
            if(!visible)ShowWindow(overlay,SW_SHOWNOACTIVATE);
            visible=true;
        }else hide();
        auto elapsed=GetTickCount64()-now;
        Sleep(elapsed>=16?1:DWORD(16-elapsed));
    }
}
DWORD WINAPI worker(void*){
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    uintptr_t base=0;
    for(unsigned n=0;n<240&&g_running;++n){
        base=find_game_base();
        if(base&&check_build(base))break;
        base=0;Sleep(1000);
    }
    if(!g_running||!base)return 0;
    GdiplusStartupInput cfg;
    ULONG_PTR token{};
    if(GdiplusStartup(&token,&cfg,nullptr)!=Ok)return 0;
    WNDCLASSEXW wc{sizeof(wc)};
    wc.hInstance=g_module;wc.lpszClassName=L"DriveHUDVI226";wc.lpfnWndProc=glass;
    if(RegisterClassExW(&wc)){
        auto hwnd=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,
            wc.lpszClassName,L"DriveHUD VI",WS_POPUP,0,0,1,1,nullptr,nullptr,g_module,nullptr);
        if(hwnd){
            auto panel=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,
                wc.lpszClassName,L"DriveHUD VI Settings",WS_POPUP,0,0,1,1,nullptr,nullptr,g_module,nullptr);
            if(panel){
                try{main_loop(hwnd,panel,base);}catch(...){}
                DestroyWindow(panel);
            }
            DestroyWindow(hwnd);
        }
        UnregisterClassW(wc.lpszClassName,g_module);
    }
    GdiplusShutdown(token);
    return 0;
}
#endif
}
#ifndef DRIVEHUDVI_TEST
BOOL WINAPI DllMain(HINSTANCE self,DWORD reason,LPVOID){
    if(reason==DLL_PROCESS_ATTACH){
        g_module=self;
        DisableThreadLibraryCalls(self);
        HANDLE thread=CreateThread(nullptr,0,worker,nullptr,0,nullptr);
        if(!thread)return FALSE;
        CloseHandle(thread);
    }else if(reason==DLL_PROCESS_DETACH)g_running=false;
    return TRUE;
}
#endif
