// DriveHUD VI. GPL-3.0-or-later
namespace {
enum Style { Digital, Single, Twin };
struct Options {
    int style=Digital, size=1;
    bool upper=false,enabled=true,metric=true;
    void load(const wchar_t* path){
        auto read=[&](const wchar_t* n,int d,int limit=1){
            auto i=GetPrivateProfileIntW(L"HUD",n,d,path);
            return i<=unsigned(limit)?int(i):d;
        };
        style=read(L"Style",Digital,2);size=read(L"Size",1,2);
        upper=read(L"Upper",0)!=0;enabled=read(L"Enabled",1)!=0;metric=read(L"Metric",1)!=0;
    }
    bool save(const wchar_t* path)const{
        auto put=[&](const wchar_t* n,int val){
            return WritePrivateProfileStringW(L"HUD",n,std::to_wstring(val).c_str(),path)!=0;
        };
        return put(L"Style",style)&&put(L"Size",size)&&put(L"Upper",upper)&&
               put(L"Enabled",enabled)&&put(L"Metric",metric);
    }
};
struct Layout {int mode,w,h,x,y;float scale;};
Layout layout(const Options& opt,bool driverSeat,int width,int height){
    constexpr float sizes[]={.76f,1.f,1.22f};
    int mode=driverSeat?opt.style:Digital;
    int w=mode==Twin?408:mode==Single?226:driverSeat?202:164;
    int h=mode==Digital?90:206;
    float unit=height/1080.f;
    float k=std::min({std::clamp(unit,.67f,3.f)*sizes[opt.size],width*.85f/w,height*.48f/h});
    int pw=int(std::ceil(w*k)),ph=int(std::ceil(h*k));
    // Leave the lowermost prompt rows free, or sit just below the top HUD.
    int x=width-pw-int(std::min(36.f*unit,width*.05f));
    int y=opt.upper?int(85*unit):height-ph-int(96*unit);
    return {mode,pw,ph,x,y,k};
}
const Color mint(255,116,255,222),hot(255,255,87,137),ice(255,251,253,255);
float needle_fraction(float value,int maxValue){return std::clamp(value/maxValue,0.f,1.f);}
struct Paint {
    Graphics& g;
    FontFamily primary{L"Bahnschrift"},fallback{L"Segoe UI"},italic{L"Arial"};
    void label(const std::wstring& str,float x,float y,float size,Color color,float edge=1.0f,
               bool slant=false,StringAlignment align=StringAlignmentCenter){
        const auto& font=slant&&italic.GetLastStatus()==Ok?italic:
          (primary.GetLastStatus()==Ok?primary:fallback);
        draw_outlined_text(g,font,slant?FontStyleBoldItalic:FontStyleBold,size,str.c_str(),x,y,
            align,StringAlignmentCenter,color,Color(210,11,14,23),edge);
    }
    void digital(const std::wstring& num,const std::wstring& gear,const wchar_t* unit){
        bool driverSeat=!gear.empty();
        // Fixed right edge keeps the unit and gear still at 9 -> 10 and 99 -> 100.
        label(num,driverSeat?146.f:121.f,44,(driverSeat?72.f:59.f)*(num.size()>3?.77f:1.f),ice,1.65f,true,StringAlignmentFar);
        if(driverSeat)label(gear,173,32,gear.size()>1?28.f:36.f,gear==L"R"?hot:mint,1.15f,true);
        label(unit,driverSeat?172.f:139.f,driverSeat?60.f:54.f,13,ice,1.05f,true);
    }
    void dial(float cx,float cy,int end,float value,float red,bool rpm,
              const std::wstring& center,const wchar_t* sub){
        auto old=g.Save();g.TranslateTransform(cx,cy);
        SolidBrush shade(Color(145,13,17,27)); g.FillEllipse(&shade,-96.f,-96.f,192.f,192.f);
        constexpr float start=132, length=276;
        float part=needle_fraction(value,end);
        float warn=std::clamp(red/end,0.f,1.f);
        bool alert=rpm&&part>=warn;
        Color tint=alert?hot:mint;
        auto ring=[&](float r1,float r2,float begin,float stop,Color c){
            draw_arc_band(g,0,0,r1,r2,start+begin*length,(stop-begin)*length,c);};
        ring(81,87,0,1,Color(210,40,45,57));
        ring(81,87,0,std::min(part,warn),rpm?ice:mint);
        if(rpm){
            ring(81,87,warn,1,Color(175,250,60,111));
            if(alert)ring(81,87,warn,part,hot);
        }
        int tickCount=rpm?end:(end==200?10:end==300?10:end==360?9:end==240?8:end/20);
        tickCount=std::clamp(tickCount,2,16);
        for(int i=0;i<=tickCount*4;++i){
            float f=i/float(tickCount*4),a=(start+f*length)*DEG2RAD;
            float co=std::cos(a),si=std::sin(a);
            bool main=i%4==0;
            bool print=main&&(!rpm||tickCount<=10||i%8==0||i==4*tickCount);
            float inner=main?71.f:i%2?78.f:75.f;
            Color col=rpm&&f>=warn?hot:ice;
            Pen tick(main?col:Color(180,216,228,241),main?2.2f:1.f);
            g.DrawLine(&tick,inner*co,inner*si,(main?88:81)*co,(main?88:81)*si);
            if(print)label(std::to_wstring(int(std::round(f*end))),60*co,60*si,12.5f,col,.8f);
        }
        auto save=g.Save();g.RotateTransform(start+part*length);
        PointF tip[]={{70,-4.f},{94,0},{70,4.f}};
        SolidBrush needle(rpm?hot:Color(255,255,205,102));Pen edge(Color(245,9,17,28),1.1f);
        g.FillPolygon(&needle,tip,3);g.DrawPolygon(&edge,tip,3);
        g.Restore(save);
        if(rpm){
            label(center,0,-6,center.size()>1?31.f:40.f,tint,1.45f,true);
            label(L"GEAR",0,20,12,ice);
            label(L"RPM",0,54,13,ice);label(L"×1000",0,69,11,mint);
            if(*sub)label(sub,0,83,10,hot);
        }else{
            label(center,0,-4,center.size()>3?25.f:34.f,ice,1.4f,true);
            label(sub,0,21,12,mint);
        }
        g.Restore(old);
    }
};
std::wstring speed_digits(float speed){return std::to_wstring(int(std::round(std::max(0.f,speed))));}
void draw(Graphics& g,const Layout& l,const Drive& d,const Options& o){
    auto save=g.Save();g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.ScaleTransform(l.scale,l.scale);
    float shown=d.last.mps*(o.metric?3.6f:2.2369363f);
    auto number=speed_digits(shown);
    auto gear=d.gear();auto unit=o.metric?L"KM/H":L"MPH";
    const auto& s=d.last;
    if(l.mode==Single){
        render_revi_speedo(g,shown,s.limit>0?d.rpm/s.limit:0,gear.c_str(),s.throttle,s.brake,s.hb,gear==L"R",o.metric);
    }else{
        Paint p{g};
        if(l.mode==Digital)p.digital(number,gear,unit);
        else{
            int top=s.limit>0?std::clamp(int(std::ceil(s.limit/1000.f)),2,20):8;
            p.dial(102,102,top,d.rpm/1000.f,s.limit>0?s.limit*.0009f:float(top),true,gear,
                s.limit>0?(s.hb?L"HB":s.brake>.08f?L"BRK":L""):L"—");
            int vmax=o.metric?d.end:int(std::ceil(d.end/1.609344/20))*20;
            p.dial(306,102,vmax,shown,float(vmax),false,number,unit);
        }
    }
    g.Restore(save);
}
}

