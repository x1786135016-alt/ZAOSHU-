#pragma once
#include <objidl.h>
#include <gdiplus.h>
namespace gp=Gdiplus;
using gp::Color;
constexpr int WW=760, HH=530;
enum Id { Gear=10,G20,G22,G24,Linear,Custom,Light,Follow,Chrome,Edge,Restore,Apply,Info,
          TrayShow=40,TrayExit,TrayNativeExit,Tray20,Tray22,Tray24,Tray10,
          LightSys=60,LightNits,LightScale,MpoSystem,MpoOn,MpoOff,Alpha,Login,Delay,
          DumpBig,DumpAll,About,Reapply,SkipStart };
struct ButtonInfo {int id,x,y,w,h; const wchar_t* name;};
static constexpr ButtonInfo buttons[]={
    {Gear,639,20,97,36,L"更多设置"},
    {G20,44,136,60,40,L"2.0"},{G22,110,136,60,40,L"2.2"},{G24,176,136,60,40,L"2.4"},
    {Linear,242,136,68,40,L"线性"},{Custom,316,136,92,40,L"自定义"},
    {Light,239,201,169,37,L"跟随系统"},{Follow,44,258,364,54,L"跟随 HDR 开关"},
    {Chrome,44,316,364,54,L"同步 Google Chrome"},
    {Edge,44,374,364,54,L"同步 Microsoft Edge"},
    {Restore,454,464,125,43,L"恢复原生"},{Apply,590,464,146,43,L"应用校正"}
};
struct BrowserView {
    Str version,status;
    bool issue=false;
};
struct View {
    Profile draft{},applied{};
    Displays screens{};
    BrowserView browsers[BrowserCount];
    Str status=L"尚未应用",details=L"应用时桌面会短暂黑屏。关闭窗口可收至托盘。";
    bool busy=false,disabled=false,live=false,warn=false,verifying=false;
    int hot=0,down=0,focus=0,probe=25;
    bool supported(BrowserId id) const { return browserSpecs[id].build(browsers[id].version)!=nullptr; }
    bool unavailable(int id) const {
        return busy || (id==Apply&&(!screens.active()||disabled)) ||
               (id==Chrome&&!supported(ChromeBrowser)) || (id==Edge&&!supported(EdgeBrowser));
    }
    Str browserHint(BrowserId id) const {
        const auto& b=browsers[id];
        if(b.issue) return b.status;
        if(b.version.empty()) return L"未检测到标准安装";
        if(!supported(id)) return L"版本 "+b.version+L" 不受支持，已跳过";
        if(!draft.enabled(id)) return live&&applied.browserMode(id)!=Mode::Srgb?L"应用后恢复原生":L"已关闭同步";
        if(draft.browserMode(id)==Mode::Srgb) return L"此曲线仅校正桌面，应用后浏览器保持原生";
        if(live && draft.browserMode(id)!=applied.browserMode(id)) return L"应用后同步所选曲线";
        if(!b.status.empty()) return b.status;
        return b.version+L"  ·  支持 2.2、2.4 和线性";
    }
};
constexpr unsigned ink=0x142437,sub=0x627187,muted=0x8591a2,accent=0x087865,cyan=0x65efd3,
                   panel=0xffffff,bg=0xf2f5f8,rule=0xe4eaef,night=0x132538;
inline Color color(unsigned c,int a=255){return Color(a,(c>>16)&255,(c>>8)&255,c&255);}
struct Canvas {
    gp::Graphics& g;
    gp::FontFamily font{L"Microsoft YaHei UI"}, latin{L"Segoe UI"};
    explicit Canvas(gp::Graphics& target):g(target){
        g.SetSmoothingMode(gp::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(gp::TextRenderingHintAntiAliasGridFit);
    }
    void text(const Str& t,float x,float y,float w,float h,float size,unsigned c,bool bold=false,int align=0,bool en=false) {
        gp::StringFormat fmt;
        fmt.SetLineAlignment(gp::StringAlignmentCenter);
        fmt.SetAlignment(align==0?gp::StringAlignmentNear:align==1?gp::StringAlignmentCenter:gp::StringAlignmentFar);
        fmt.SetFormatFlags(gp::StringFormatFlagsNoWrap);
        fmt.SetTrimming(gp::StringTrimmingEllipsisCharacter);
        gp::Font f(en?&latin:&font,size,bold?gp::FontStyleBold:gp::FontStyleRegular,gp::UnitPixel);
        gp::SolidBrush b(color(c));g.DrawString(t.c_str(),-1,&f,gp::RectF(x,y,w,h),&fmt,&b);
    }
    void box(float x,float y,float w,float h,float r,unsigned fill,unsigned outline=0) {
        gp::GraphicsPath p;
        const float d=2*r;
        p.AddArc(x,y,d,d,180,90);p.AddArc(x+w-d,y,d,d,270,90);
        p.AddArc(x+w-d,y+h-d,d,d,0,90);p.AddArc(x,y+h-d,d,d,90,90);p.CloseFigure();
        gp::SolidBrush b(color(fill));g.FillPath(&b,&p);
        if(outline) {gp::Pen pen(color(outline),1);g.DrawPath(&pen,&p);}
    }
    void line(float x,float y,float x2,float y2,unsigned c,float thick=1){
        gp::Pen p(color(c),thick);p.SetStartCap(gp::LineCapRound);p.SetEndCap(gp::LineCapRound);
        g.DrawLine(&p,x,y,x2,y2);
    }
    void dot(float x,float y,float r,unsigned c){
        gp::SolidBrush b(color(c));g.FillEllipse(&b,x-r,y-r,2*r,2*r);
    }
    void logo(float x,float y,float size) {
        const auto s=g.Save();g.TranslateTransform(x,y);g.ScaleTransform(size/40,size/40);
        box(0,0,40,40,11,0x112f39);
        gp::Pen p(color(cyan),3.4f);p.SetStartCap(gp::LineCapRound);p.SetEndCap(gp::LineCapRound);
        g.DrawBezier(&p,8,29,20,29,25,24,31,10);
        line(9,21,22,9,0xf5fdfc,3);
        dot(10,10,2.3f,cyan);
        g.Restore(s);
    }
    void chart(const View& v) {
        constexpr float x=478,y=166,w=230,h=157;
        box(448,80,288,354,18,night);
        text(L"曲线预览",469,94,138,32,16,0xf7fafc,true);
        text(v.draft.label(),558,94,157,32,14,cyan,true,2);
        line(478,143,494,143,cyan,2.5f);text(L"所选曲线",498,130,86,25,12,0xdbe6ee);
        line(596,143,612,143,0x9aacbf,2);text(L"原生 sRGB",616,130,103,25,12,0xbacadb);
        auto native=[](float u){return u<=0.04045f?u/12.92f:std::pow((u+0.055f)/1.055f,2.4f);};
        float gamma=v.draft.gamma/100.f;
        for(int i=0;i<=4;++i){
            line(x,y+h*i/4,x+w,y+h*i/4,0x2b4156);
            line(x+w*i/4,y,x+w*i/4,y+h,0x2b4156);
        }
        gp::GraphicsPath fill,curve,ref;
        fill.StartFigure();fill.AddLine(x,y+h,x,y+h);
        for(int i=1;i<=230;++i) {
            float a=(i-1)/w,b=i/w;
            float top=y+h*(1-std::pow(a,gamma)),end=y+h*(1-std::pow(b,gamma));
            fill.AddLine(x+i-1,top,x+i,end);
            curve.AddLine(x+i-1,top,x+i,end);
            ref.AddLine(x+i-1,y+h*(1-native(a)),x+i,y+h*(1-native(b)));
        }
        fill.AddLine(x+w,y,x+w,y+h);fill.CloseFigure();
        gp::LinearGradientBrush fade(gp::PointF(x,y),gp::PointF(x,y+h),color(cyan,87),color(cyan,7));
        g.FillPath(&fade,&fill);
        gp::Pen p(color(cyan),2.2f),r(color(0xb9ccde),1.35f);
        r.SetDashStyle(gp::DashStyleDash);g.DrawPath(&r,&ref);g.DrawPath(&p,&curve);
        float u=v.probe/100.f,c=std::pow(u,gamma);
        line(x+w*u,y,x+w*u,y+h,0x57778a);
        dot(x+w*u,y+h*(1-c),5,night);dot(x+w*u,y+h*(1-c),3.6f,cyan);
        for(int i=0;i<24;++i) {
            auto l=(unsigned)std::lround(i*255/23.);
            gp::SolidBrush b(color(l*0x010101));
            g.FillRectangle(&b,x+i*w/24,338.f,w/24+0.25f,11.f);
        }
        text(L"输入 "+std::to_wstring(v.probe)+L"%",475,362,105,23,13,0xc0d3e0);
        text(L"相对亮度",583,362,129,23,13,0xc0d3e0,false,2);
        text(L"sRGB   "+num(native(u)*100,2)+L"%",475,384,128,28,15,0xf4f8fc,true,0,true);
        text(num(c*100,2)+L"%",587,382,126,31,20,cyan,true,2,true);
    }
    void button(const View& v,ButtonInfo b) {
        int id=b.id;
        bool disabled=v.unavailable(id);
        bool hover=v.hot==id&&!disabled,press=v.down==id&&hover;
        int x=b.x,y=b.y,w=b.w,h=b.h;
        auto t=Str(b.name);
        bool selected=(id==G20&&v.draft.gamma==200)||(id==G22&&v.draft.gamma==220)||
                      (id==G24&&v.draft.gamma==240)||(id==Linear&&v.draft.gamma==100);
        bool custom=v.draft.gamma!=200&&v.draft.gamma!=220&&v.draft.gamma!=240&&v.draft.gamma!=100;
        if(id==Custom&&custom){t=num(v.draft.gamma/100.);selected=true;}
        if(id==Light) t=v.draft.lightLabel();
        if(id==Follow||id==Edge||id==Chrome) {
            const auto browser=id==Chrome?ChromeBrowser:EdgeBrowser;
            bool on=id==Follow?v.draft.follow:v.draft.enabled(browser)&&v.supported(browser);
            if(hover||v.focus==id)box(x-7,y,w+14,h,8,0xf3f8fa,v.focus==id?accent:0);
            text(t,x-2,y+3,w-52,24,14,disabled?sub:ink,true);
            Str hint=id==Follow?L"关闭 HDR 时恢复原生，再次开启时自动应用":v.browserHint(browser);
            text(hint,x-2,y+26,w-42,22,12,id!=Follow&&v.browsers[browser].issue?0x965615:sub);
            auto track=disabled?0xd8dfe5u:on?accent:0xb6c4cfu;
            box(x+w-39,y+16,39,22,11,track);
            dot(x+w-(on?11:28),y+27,8,0xffffff);
            return;
        }
        unsigned fc=press?0xdce9ee:hover?0xeaf2f5:panel,tc=ink,ol=0xd6e0e8;
        if(selected){fc=press?0xbcece0:0xe1f6ef;tc=0x056353;ol=accent;}
        if(id==Apply){fc=disabled?0xcfdce2:press?0x075b4f:hover?0x098b76:accent;tc=disabled?0x566f7b:panel;ol=0;if(v.busy)t=L"处理中…";}
        else if(disabled)tc=muted;
        if(v.focus==id)ol=0x248fb1;
        box(x,y,w,h,9,fc,ol);
        if(id==Light||id==Gear||id==Custom) {
            text(t,x+2,y,w-19,h,14,tc,selected,1);
            line(x+w-18,y+h/2-1,x+w-14,y+h/2+3,tc,1.5f);line(x+w-14,y+h/2+3,x+w-10,y+h/2-1,tc,1.5f);
        } else text(t,x,y,w,h,15,tc,selected||id==Apply,1,id>=G20&&id<=G24);
    }
    void draw(const View& v) {
        g.Clear(color(bg));
        logo(24,18,40);
        text(L"光阶 HDR",74,15,127,45,23,ink,true);
        line(206,26,206,50,0xced9e2);
        text(L"SDR 色彩校正",219,17,160,43,15,sub);
        bool hdr=v.screens.active();
        text(v.screens.label(),419,18,198,40,13,hdr?accent:sub,true,2);
        box(24,80,405,354,18,panel,rule);
        text(L"Gamma 曲线",42,94,215,32,16,ink,true);
        text(L"SDR 亮度",42,195,182,28,14,ink,true);
        text(v.screens.white>0 ? L"系统参考白 "+num(v.screens.white,0)+L" nit":L"参考白随 HDR 设置变化",42,219,197,23,12,sub);
        for(int y:{255,313,371})line(45,y,407,y,rule);
        chart(v);
        dot(31,474,4.5f,v.warn?0xc27a21:v.live?accent:0x97a8b7);
        text(v.status,43,459,392,29,14,v.warn?0x965615:ink,true);
        text(v.details,22,489,419,24,12,sub);
        for(auto b:buttons) button(v,b);
    }
};

