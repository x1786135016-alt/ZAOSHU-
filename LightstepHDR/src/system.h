#pragma once
#include "vendor/srgb/edge-gamma-core.h"
#include <shlobj.h>
#include <dwmapi.h>
#include <winver.h>
#include <memory>
#include <sstream>
#include <iomanip>
#include <cmath>
#include <mutex>

using Str=std::wstring;
namespace fs=std::filesystem;
constexpr wchar_t AppName[]=L"光阶 HDR";
constexpr wchar_t PanelClass[]=L"Lightstep.HDR.Window.1";
constexpr wchar_t Settings[]=L"Software\\LightstepHDR";
constexpr wchar_t RunKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t MpoKey[]=L"SOFTWARE\\Microsoft\\Windows\\Dwm";
constexpr wchar_t MpoName[]=L"OverlayTestMode";
constexpr auto uiDone=WM_APP+9, uiTray=WM_APP+10;
Str num(double v,int digits=2) {
    wchar_t s[64]; swprintf(s,64,L"%.*f",digits,v);
    Str r=s;
    if(digits>0) {while(r.back()==L'0' && r[r.size()-2]!=L'.') r.pop_back();}
    return r;
}
Str exePath() {
    wchar_t buf[32768]{};
    if(!GetModuleFileNameW(nullptr,buf,ARRAYSIZE(buf))) fail(L"读取程序路径");
    return buf;
}
Str errorText(Failure f) {
    wchar_t txt[24]; swprintf(txt,24,L"0x%08lX",f.code);
    return Str(f.operation)+L"  ("+txt+L")";
}
DWORD setting(const wchar_t* name,DWORD fallback=0) {
    DWORD v=0,n=sizeof(v);
    return RegGetValueW(HKEY_CURRENT_USER,Settings,name,RRF_RT_REG_DWORD,nullptr,&v,&n)==ERROR_SUCCESS?v:fallback;
}
void storeValue(const wchar_t* name,DWORD val) {
    auto r=RegSetKeyValueW(HKEY_CURRENT_USER,Settings,name,REG_DWORD,&val,sizeof(val));
    if(r) fail(L"保存本地设置",r);
}
bool autoStart() {
    wchar_t buf[32768]{};DWORD n=sizeof(buf);
    return !RegGetValueW(HKEY_CURRENT_USER,RunKey,L"LightstepHDR",RRF_RT_REG_SZ,nullptr,buf,&n)
        && Str(buf)==L"\""+exePath()+L"\" --login";
}
void setAutoStart(bool yes) {
    Str s=L"\""+exePath()+L"\" --login";
    auto r=yes?RegSetKeyValueW(HKEY_CURRENT_USER,RunKey,L"LightstepHDR",REG_SZ,s.c_str(),DWORD((s.size()+1)*2))
              :RegDeleteKeyValueW(HKEY_CURRENT_USER,RunKey,L"LightstepHDR");
    if(r && !(r==ERROR_FILE_NOT_FOUND&&!yes)) fail(L"设置登录启动",r);
}
struct Displays {
    int count=0,hdr=0;
    bool unknown=false;
    float white=0;
    bool active() const {return hdr>0;}
    bool off() const {return count>0&&!unknown&&!hdr;}
    Str label() const {
        if(!active()) return off()?L"HDR 已关闭":L"HDR 状态未知";
        return hdr<count ? L"混合显示 · HDR "+std::to_wstring(hdr)+L"/"+std::to_wstring(count) : L"HDR 已开启";
    }
};
Displays detect() {
    Displays s;
    UINT32 n=0,m=0;
    if(GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&n,&m)||n==0) return s;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(n);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(m);
    if(QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&n,paths.data(),&m,modes.data(),nullptr)) return s;
    s.count=int(n);
    for(UINT32 i=0;i<n;++i) {
        const auto& t=paths[i].targetInfo;
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 v{};
        v.header={DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO_2,sizeof(v),t.adapterId,t.id};
        if(DisplayConfigGetDeviceInfo(&v.header)) {
            DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO a{};
            a.header={DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO,sizeof(a),t.adapterId,t.id};
            if(DisplayConfigGetDeviceInfo(&a.header)) {s.unknown=true;continue;}
            if(!(a.value&2)||(a.value&4)) continue;
        } else if(v.activeColorMode!=DISPLAYCONFIG_ADVANCED_COLOR_MODE_HDR) continue;
        ++s.hdr;
        DISPLAYCONFIG_SDR_WHITE_LEVEL w{};
        w.header={DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL,sizeof(w),t.adapterId,t.id};
        if(!DisplayConfigGetDeviceInfo(&w.header)) s.white=std::max(s.white,w.SDRWhiteLevel*0.08f);
    }
    return s;
}
struct Profile {
    int gamma=220, light=0, nits=200, factor=100, mpo=0;
    bool alpha=true,edge=true,chrome=true,follow=true;
    Curve curve(Displays s) const {
        float scale=1;
        if(light==1) {
            if(!(s.white>0)) fail(L"无法读取 SDR 参考白亮度，请选择跟随系统或倍率",ERROR_NOT_READY);
            scale=nits/s.white;
        }
        if(light==2) scale=std::sqrt(factor/100.f);
        if(!(scale>=0.001f && scale<=100)) fail(L"亮度超出范围",ERROR_INVALID_PARAMETER);
        return {gamma/100.f,scale,alpha};
    }
    bool enabled(BrowserId id) const { return id==ChromeBrowser?chrome:edge; }
    Mode browserMode(BrowserId id) const {
        if(!enabled(id)) return Mode::Srgb;
        return gamma==220?Mode::Gamma22:gamma==240?Mode::Gamma24:gamma==100?Mode::Gamma10:Mode::Srgb;
    }
    Str label()const {return gamma==100?L"线性测试":L"Gamma "+num(gamma/100.0);}
    Str lightLabel()const {
        return light==1?std::to_wstring(nits)+L" nit":light==2?num(factor/100.)+L" ×":L"跟随系统";
    }
    static Profile load() {
        Profile p;
        p.gamma=std::clamp<DWORD>(setting(L"Gamma",220),10,1000);
        p.light=std::min<DWORD>(setting(L"Light"),2);
        p.nits=std::clamp<DWORD>(setting(L"Nits",200),1,10000);
        p.factor=std::clamp<DWORD>(setting(L"Factor",100),1,10000);
        p.mpo=std::min<DWORD>(setting(L"MPO"),2);
        p.alpha=setting(L"Alpha",1)!=0;
        p.edge=setting(L"Edge",1)!=0;
        p.chrome=setting(L"Chrome",1)!=0;
        p.follow=setting(L"Follow",1)!=0;
        return p;
    }
    void save() const {
        storeValue(L"Gamma",gamma); storeValue(L"Light",light);storeValue(L"Nits",nits);
        storeValue(L"Factor",factor);storeValue(L"MPO",mpo);storeValue(L"Alpha",alpha);
        storeValue(L"Edge",edge);storeValue(L"Chrome",chrome);storeValue(L"Follow",follow);
    }
};
Curve previousCurve() {
    auto g=setting(L"LastGamma",220);
    DWORD raw=setting(L"LastFactor",0);
    float scale; memcpy(&scale,&raw,sizeof(scale));
    if(!(scale>=0.001f&&scale<=100.f) || g<10 || g>1000) return {};
    return {g/100.f,scale,setting(L"LastAlpha",1)!=0};
}
void saveCurve(Curve c) {
    DWORD raw; memcpy(&raw,&c.scale,4);
    storeValue(L"LastGamma",DWORD(std::lround(c.gamma*100)));
    storeValue(L"LastFactor",raw);storeValue(L"LastAlpha",c.alpha);
}
struct BrowserInstall {
    Str version;
    fs::path dll;
};
BrowserInstall browserInstall(BrowserId id) {
    BrowserInstall first;
    for(const auto& file:browserPaths(id)) {
        DWORD dummy=0, size=GetFileVersionInfoSizeW(file.c_str(),&dummy);
        if(!size) continue;
        std::vector<Byte> b(size);
        VS_FIXEDFILEINFO* info=nullptr;UINT len=0;
        if(GetFileVersionInfoW(file.c_str(),0,size,b.data())&&VerQueryValueW(b.data(),L"\\",(void**)&info,&len)&&len>=sizeof(*info)){
            wchar_t ver[60];
            swprintf(ver,60,L"%d.%d.%d.%d",HIWORD(info->dwFileVersionMS),LOWORD(info->dwFileVersionMS),
                     HIWORD(info->dwFileVersionLS),LOWORD(info->dwFileVersionLS));
            BrowserInstall install{ver,fs::path(file).parent_path()/ver/browserSpecs[id].dll};
            if(browserSpecs[id].build(ver)) return install;
            if(first.version.empty()) first=install;
        }
    }
    return first;
}
// Offline only. No browser needs to be running for this check.
int checkBrowser(BrowserId id) {
    try {
        auto install=browserInstall(id);
        if(install.version.empty()) return 2;
        auto* plan=browserSpecs[id].build(install.version);
        if(!plan) return 3;
        return BrowserSync::verifyFile(install.dll.wstring(),*plan)?0:4;
    } catch(...) { return 5; }
}
struct MpoValue {
    bool exists=false;
    DWORD value=0;
    bool operator==(const MpoValue& o)const{return exists==o.exists && value==o.value;}
    static MpoValue read() {
        MpoValue v; DWORD n=4;
        auto r=RegGetValueW(HKEY_LOCAL_MACHINE,MpoKey,MpoName,RRF_RT_REG_DWORD,nullptr,&v.value,&n);
        if(r==ERROR_FILE_NOT_FOUND) return {};
        if(r) fail(L"读取 MPO 状态",r);
        v.exists=true;return v;
    }
    void write()const{
        auto r=exists?RegSetKeyValueW(HKEY_LOCAL_MACHINE,MpoKey,MpoName,REG_DWORD,&value,4)
                     :RegDeleteKeyValueW(HKEY_LOCAL_MACHINE,MpoKey,MpoName);
        if(r && !(r==ERROR_FILE_NOT_FOUND&&!exists)) fail(L"写入 MPO 设置",r);
    }
};
// Remember the original key, including absence. Do not overwrite changes
// made by another tool after Lightstep set its value.
struct MpoChange {
    MpoValue before{},after{},base{};
    bool changed=false,reset=false,ignored=false,committed=false;
    int action=0;
    void prepare(int requested) {
        action=requested;
        bool has=setting(L"HasMpoBackup")!=0;
        if(!has&&!requested) return;
        before=MpoValue::read();
        if(has && !(before==MpoValue{true,setting(L"MpoWritten")})) {
            if(requested) fail(L"MPO 已由其他程序修改，请先恢复原生模式",ERROR_REVISION_MISMATCH);
            ignored=true;reset=true;return;
        }
        base=has?MpoValue{bool(setting(L"MpoExisted")),setting(L"MpoBefore")}:before;
        after=requested?MpoValue{true,requested==1?(base.value & ~5UL):(base.value | 5UL)}:base;
        reset=!requested && has;
        changed=!(after==before);
        if(!changed) return;
        if(!has) {
            storeValue(L"MpoBefore",base.value);storeValue(L"MpoExisted",base.exists);
        }
        after.write();
    }
    void commit() {
        if(reset) storeValue(L"HasMpoBackup",0);
        else if(changed && action){storeValue(L"MpoWritten",after.value);storeValue(L"HasMpoBackup",1);}
        committed=true;
    }
    ~MpoChange(){if(!committed && changed) try {if(MpoValue::read()==after) before.write();}catch(...){}}
};
bool oldTray() {
    if(FindWindowW(L"Codex.SdrGamma.Tray.1",nullptr))return true;
    return !processesNamed(L"dwm_eotf_rs.exe").empty() || !processesNamed(L"Fuck-sRGB-1.2.0.exe").empty();
}
Str dumpShaders(const fs::path& target,bool top) {
    wchar_t sys[MAX_PATH]{};GetSystemDirectoryW(sys,MAX_PATH);
    std::ifstream f(fs::path(sys)/L"dwmcore.dll",std::ios::binary);
    std::vector<Byte> disk((std::istreambuf_iterator<char>(f)),{});
    auto sec=dwmShaders::readOnlyData(disk);auto b=disk.data()+sec.PointerToRawData;
    auto libs=dwmShaders::libraries(disk);
    if(libs.empty())fail(L"未找到有效的着色器",ERROR_NOT_FOUND);
    if(!fs::create_directory(target)) fail(L"该目录已经存在",ERROR_ALREADY_EXISTS);
    size_t count=0;
    auto write=[&](const Byte* p,DWORD size) {
        std::wostringstream id;id<<std::hex<<std::setfill(L'0');
        for(int j=19;j>=4;--j) id<<std::setw(2)<<int(p[j]);
        std::ofstream out(target/(id.str()+L".dxbc"),std::ios::binary);
        if(!out.write((const char*)p,size))fail(L"写入着色器",ERROR_WRITE_FAULT);
        ++count;
    };
    for(const auto& l:libs) {
        write(b+l.offset,l.size);
        if(!top) for(auto blob:l.items) if(blob.offset)write(b+l.offset+blob.offset,blob.size);
    }
    return L"已导出 "+std::to_wstring(count)+L" 个着色器条目\n"+target.wstring();
}

