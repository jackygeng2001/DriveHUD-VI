// DriveHUD VI 1.0.0. GPL-3.0-or-later
namespace {
struct Menu {
    bool open=false,focused=false,toggleHeld=false,failed=false;
    int selected=-1;
    unsigned held=0;
    // Sample only while the game is foreground. Ignore the first frame of focus
    // and all keys already held when the panel opens, including modified keys.
    template<typename Down>
    bool poll(Options& o,bool focus,Down down){
        if(!focus){open=focused=toggleHeld=false;held=0;return false;}
        bool toggle=down(VK_F2);
        bool allowed=focused&&!down(VK_CONTROL)&&!down(VK_MENU)&&!down(VK_SHIFT)
                     &&!down(VK_LWIN)&&!down(VK_RWIN);
        bool switchPanel=allowed&&toggle&&!toggleHeld;
        toggleHeld=toggle;focused=true;
        if(switchPanel){open=!open;selected=-1;}
        if(!open){held=0;return false;}
        unsigned keys=0;
        for(int i=0;i<5;++i)if(down('5'+i)||down(VK_NUMPAD5+i))keys|=1u<<i;
        unsigned tapped=keys&~held;held=keys;
        if(switchPanel||!allowed||!tapped||(tapped&(tapped-1)))return false;
        for(int i=0;i<5;++i)if(tapped==(1u<<i))selected=i;
        switch(selected){
            case 0:o.style=(o.style+1)%3;break;
            case 1:o.upper=!o.upper;break;
            case 2:o.size=(o.size+1)%3;break;
            case 3:o.metric=!o.metric;break;
            case 4:o.enabled=!o.enabled;break;
        }
        return true;
    }
};
Layout panel_layout(int width,int height){
    float k=std::min({std::clamp(height/1080.f,.86f,2.75f),height*.86f/340,width*.88f/344});
    int w=int(std::ceil(344*k)),h=int(std::ceil(340*k));
    return {-1,w,h,std::min(int(54*k),(width-w)/2),(height-h)/2,k};
}
void draw_menu(Graphics& g,const Layout& l,const Menu& m,const Options& o){
    auto old=g.Save();g.ScaleTransform(l.scale,l.scale);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    FontFamily ui(L"Segoe UI"),alt(L"Arial");
    const FontFamily& fam=ui.GetLastStatus()==Ok?ui:alt;
    Color muted(255,183,198,210),dim(255,26,39,52),line(220,56,76,88),ink(255,12,27,34);
    auto text=[&](const wchar_t* s,float x,float y,float size,Color c,bool bold=false,
                  StringAlignment align=StringAlignmentNear){
        Font font(&fam,size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
        SolidBrush brush(c);StringFormat fmt;
        fmt.SetAlignment(align);fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        g.DrawString(s,-1,&font,PointF(x,y),&fmt,&brush);
    };
    auto box=[&](float x,float y,float w,float h,float r,Color c){
        draw_rounded_rect(g,x,y,w,h,r,c,c,0.f);
    };
    draw_rounded_rect(g,3,3,338,334,15,Color(243,15,23,34),line,1);
    box(23,26,4,21,2,mint);
    text(L"DriveHUD VI",36,36,21,ice,true);
    box(232,23,35,26,5,dim);text(L"F2",249,36,14,mint,true,StringAlignmentCenter);
    text(L"Close",319,36,14,muted,false,StringAlignmentFar);
    const wchar_t* labels[]={L"Style",L"Position",L"Size",L"Units",L"Show HUD"};
    const wchar_t* styles[]={L"Digital",L"Single dial",L"Dual dials"};
    const wchar_t* sizes[]={L"Small",L"Medium",L"Large"};
    const wchar_t* values[]={styles[o.style],o.upper?L"Top right":L"Bottom right",sizes[o.size],
        o.metric?L"km/h":L"mph",o.enabled?L"On":L"Off"};
    for(int i=0;i<5;++i){
        float y=88.f+44.f*i;
        bool lit=m.selected==i;
        if(lit)box(15,y-20,314,40,8,Color(255,29,61,65));
        box(24,y-13,29,26,5,lit?mint:dim);
        text(std::to_wstring(5+i).c_str(),38.5f,y,15,lit?ink:mint,true,StringAlignmentCenter);
        text(labels[i],65,y,16,ice);
        text(values[i],318,y,16,i==4&&!o.enabled?hot:mint,true,StringAlignmentFar);
    }
    Pen divider(line,1);g.DrawLine(&divider,24,293,318,293);
    text(L"Press a number to change",22,314,13,muted);
    text(m.failed?L"Save failed":m.selected>=0?L"Saved":L"Auto-save",
        319,314,13,m.failed?hot:muted,false,StringAlignmentFar);
    g.Restore(old);
}
}
