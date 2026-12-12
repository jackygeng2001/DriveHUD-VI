// DriveHUD VI native rendering and logic tests. GPL-3.0-or-later
#define DRIVEHUDVI_TEST
#include "road.cpp"
#define CHECK(expr) do{if(!(expr)){std::printf("Failure line %d: %s\n",__LINE__,#expr);return false;}}while(0)
bool tests(){
    Sample s{};
    s.driving=true;s.id=1;s.mps=387.f/3.6f;s.gear=7;s.rpm=7400;s.limit=7800;
    s.model=0x98616824B640027AULL;
    Drive d;
    d.update(s,0);
    CHECK(d.gear()==L"7"&&d.end==360&&speed_digits(d.last.mps*3.6f)==L"387");
    CHECK(range_kmh(0xDA58F0E6EFC40711ULL,0)==300&&range_kmh(0,0)==240&&range_kmh(0,0xC37A7332)==200);
    CHECK(range_kmh(0x98616824B640027AULL,0)==360);
    CHECK(!driver(0,0,0)&&!check_build(0));
    for(int vmax:{200,240,300,360}){
        CHECK(needle_fraction(387.f,vmax)==1.f&&needle_fraction(vmax*.5f,vmax)==.5f);
        CHECK(needle_fraction(float(vmax),vmax)==1.f);
    }
    // A local fixture reproduces the registry, occupant reference and pool layout.
    alignas(16) static BYTE pages[0x11000]{},pool[64]{},seat[256]{},ped[128]{};
    auto base=uintptr_t(pages)-0xabb0000;
    auto reg=base+0xabbf3b0+2*0x238;
    auto put=[](uintptr_t at,auto data){std::memcpy(reinterpret_cast<void*>(at),&data,sizeof(data));};
    alignas(16) uint16_t map[2]={65535,0};
    uintptr_t pools[]={uintptr_t(seat),256};
    uint32_t flags=0x80020000;
    put(reg+0x14,1u);put(reg+0x20,uintptr_t(map));put(reg+0x30,uintptr_t(pools));
    put(uintptr_t(seat)+0x84,0x20000u);
    put(base+0xabb6918,uintptr_t(pool));put(uintptr_t(pool),uintptr_t(ped));
    put(uintptr_t(pool)+8,128u);put(uintptr_t(pool)+0x28,uintptr_t(&flags));
    put(uintptr_t(pool)+0x30,0x80000000u);ped[0x30]=3;
    CHECK(driver(base,uintptr_t(ped),0x40001));
    CHECK(!driver(base,uintptr_t(ped)+128,0x40001));
    flags=0x80040000;
    CHECK(!driver(base,uintptr_t(ped),0x40001));
    int maxGear=0;
    CHECK(decode_gear(0,0,2,8,7,maxGear)==-1&&maxGear==7);
    CHECK(decode_gear(8,0,2,8,7,maxGear)==7);
    Options o;
    Menu m;
    auto poll=[&](int a=0,int b=0,bool focus=true){
        return m.poll(o,focus,[&](int k){return k==a||k==b;});
    };
    auto tap=[&](int k){poll();bool changed=poll(k);poll();return changed;};
    CHECK(!poll(VK_F2)&&!m.open);
    CHECK(!poll()&&!poll(VK_F2,VK_MENU)&&!poll(VK_F2)&&!m.open);
    for(int key:{VK_F1,VK_F3,VK_F4,VK_F5,VK_RETURN,VK_UP,VK_LEFT,53,54,55,56,57})
        CHECK(!tap(key)&&!m.open);
    CHECK(o.style==Digital&&o.enabled&&o.metric&&o.size==1&&!o.upper);
    CHECK(!poll(VK_F2,'5')&&m.open&&!poll(VK_F2,'5')&&!poll('5')&&!poll());
    CHECK(poll('5')&&!poll('5')&&o.style==Single);
    CHECK(tap(VK_NUMPAD5)&&o.style==Twin);
    CHECK(!poll('6',VK_SHIFT)&&!poll('6')&&!o.upper);
    CHECK(tap('6')&&tap('7')&&tap('8')&&tap('9'));
    CHECK(o.upper&&o.size==2&&!o.enabled&&!o.metric);
    CHECK(!tap(VK_F2)&&!m.open&&!tap('9')&&!o.enabled);
    CHECK(!tap(VK_F2)&&m.open&&tap('9')&&o.enabled&&tap('9')&&!o.enabled);
    CHECK(!poll(0,0,false)&&!m.open&&!poll(VK_F2)&&!m.open);
    CHECK(!tap(VK_F2)&&m.open);
    for(int key:{VK_F1,VK_F3,VK_F4,VK_F5,VK_UP,VK_DOWN,VK_RETURN,VK_ESCAPE})CHECK(!tap(key));
    CHECK(!poll('6','7')&&o.upper&&o.size==2);
    std::puts("Menu shortcuts, held keys, modifiers, focus and HUD recovery passed.");
    wchar_t tmp[MAX_PATH]{},file[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH,tmp)&&GetTempFileNameW(tmp,L"hud",0,file));
    CHECK(o.save(file));
    Options clone;clone.load(file);
    CHECK(clone.upper&&clone.size==2&&!clone.enabled&&!clone.metric&&clone.style==Twin);
    DeleteFileW(file);
    Surface surface;
    for(int height:{300,720,1080,1440,2160}){
        int width=height*16/9;
        auto pl=panel_layout(width,height);
        CHECK(pl.x>=0&&pl.y>=0&&pl.w+pl.x<=width&&pl.h+pl.y<=height);
        for(int i=-1;i<5;i++){
            m.selected=i;m.failed=(i==4);
            CHECK(surface.render(pl,d,o,&m));
            auto pixels=static_cast<DWORD*>(surface.bits);
            CHECK(!pixels[0]&&(pixels[pl.w*(pl.h/2)+pl.w/2]>>24)>150);
        }
    }
    HWND layer=CreateWindowExW(WS_EX_LAYERED|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",L"",WS_POPUP,
        0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    CHECK(layer&&surface.show(layer,POINT{0,0}));
    CHECK(!IsWindowVisible(layer));DestroyWindow(layer);
    std::puts("30 menu renders and hidden layered-window update passed.");
    int cases=0,edges=0;
    for(int height:{720,1080,1440,2160})for(int style:{0,1,2})for(int size:{0,1,2})
    for(bool upper:{false,true})for(bool metric:{false,true})for(bool driverSeat:{false,true}){
        int width=height*16/9;
        o={style,size,upper,true,metric};s.driving=driverSeat;
        d.update(s,.1f);
        auto l=layout(o,driverSeat,width,height);
        CHECK(l.x>=0&&l.y>=0&&l.x+l.w<=width&&l.y+l.h<=height);
        CHECK(driverSeat||(l.mode==Digital&&d.gear().empty()));
        CHECK(surface.render(l,d,o));
        auto px=(DWORD*)surface.bits;
        unsigned occupied=0,clipped=0;
        for(int y=0;y<l.h;y++)for(int x=0;x<l.w;x++){
            if((px[y*l.w+x]>>24)>64){
                ++occupied;
                if(x==0||y==0||x==l.w-1||y==l.h-1)++clipped;
            }
        }
        CHECK(occupied>80&&occupied<unsigned(l.w*l.h));
        if(clipped)++edges;
        ++cases;
    }
    std::printf("Rendered %d combinations, %d touched edges. 387 km/h, 360 max, gear 7.\n",cases,edges);
    CHECK(!edges);
    Bitmap sheet(1120,700,PixelFormat32bppPARGB);
    {
        Graphics g(&sheet);g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        LinearGradientBrush bg(Point(0,0),Point(1120,700),Color(255,27,42,56),Color(255,39,38,55));
        g.FillRectangle(&bg,0,0,1120,700);
        FontFamily fam(L"Segoe UI");
        auto label=[&](const wchar_t* name,float x,float y,int sz,Color c){
            SolidBrush br(c);Font fn(&fam,float(sz),FontStyleBold,UnitPixel);
            g.DrawString(name,-1,&fn,PointF(x,y),&br);
        };
        Color soft(255,190,206,216);
        label(L"DriveHUD VI",36,20,26,ice);label(L"SIMULATED   /   KM/H",878,26,17,soft);
        Pen divider(Color(80,172,193,207),1.f);
        g.DrawLine(&divider,38,73,1080,73);g.DrawLine(&divider,38,276,1080,276);
        g.DrawLine(&divider,400,98,400,251);g.DrawLine(&divider,400,300,400,663);
        label(L"Digital",36,94,19,mint);label(L"Passenger",430,94,19,mint);
        label(L"Single dial",36,296,19,mint);label(L"Dual dials",430,296,19,mint);
        label(L"Dial limit 360   /   Speed 387",823,299,17,soft);
        auto put=[&](int mode,bool driving,float cx,float cy,float scale,float speed,int gear,float rpm){
            s.driving=driving;s.gear=gear;s.rpm=rpm;s.mps=speed/3.6f;s.throttle=.7f;
            Drive state;state.update(s,0);
            Options prefs;prefs.style=mode;
            auto l=layout(prefs,driving,1920,1080);
            auto save=g.Save();
            g.TranslateTransform(cx-l.w*scale*.5f,cy-l.h*scale*.5f);
            l.scale=scale;draw(g,l,state,prefs);g.Restore(save);
        };
        put(Digital,true,205,197,1.63f,128,5,4800);
        put(Twin,false,745,197,1.63f,128,5,4800);
        put(Single,true,207,501,1.50f,128,5,4800);
        put(Twin,true,750,501,1.57f,387,7,7400);
    }
    CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    CHECK(sheet.Save(L"preview.png",&png,nullptr)==Ok);
    Bitmap panel(516,510,PixelFormat32bppPARGB);
    {
        Graphics g(&panel);g.Clear(Color(0,0,0,0));
        Menu initial;
        draw_menu(g,panel_layout(2880,1620),initial,Options{});
    }
    CHECK(panel.Save(L"menu.png",&png,nullptr)==Ok);
    return true;
}
int main(){
    GdiplusStartupInput cfg;ULONG_PTR t{};
    if(GdiplusStartup(&t,&cfg,nullptr)!=Ok)return 2;
    bool success=tests();
    GdiplusShutdown(t);
    return success?0:1;
}
