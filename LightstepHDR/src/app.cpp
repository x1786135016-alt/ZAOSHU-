#include "system.h"
#include "paint.h"
#include "dialogs.h"
#include <commctrl.h>

enum class Job { Inspect, Apply, Pause, Restore, BrowsersOnly };
enum class HdrEvent { None, Pause, Resume };
HdrEvent hdrEvent(bool managed,bool follow,bool paused,const Displays& d) {
    if(!managed||!follow)return HdrEvent::None;
    if(!paused&&d.off())return HdrEvent::Pause;
    if(paused&&d.active())return HdrEvent::Resume;
    return HdrEvent::None;
}
// Unknown means no work for this browser. A previous sync still needs to
// be undone if a switch is turned off or a browser update lands on disk.
Mode browserTarget(Job job,const Profile& p,BrowserId id,bool compatible,bool previous) {
    if(job==Job::Inspect) return Mode::Unknown;
    if(compatible && (job==Job::Apply||job==Job::BrowsersOnly) && p.browserMode(id)!=Mode::Srgb)
        return p.browserMode(id);
    return previous || (compatible&&job==Job::Restore) ? Mode::Srgb : Mode::Unknown;
}
struct BrowserTask {
    Mode target=Mode::Unknown;
    Str status;
    bool issue=false;
};
struct Answer {
    Job op{};
    Profile profile{};
    Current current{};
    Str error,note;
    BrowserTask browsers[BrowserCount];
};
struct Panel {
    HWND h{};
    HICON icon{};
    UINT taskbar=0;
    View v;
    Patcher patcher;
    BrowserSync syncers[BrowserCount]{{patcher.session,EdgeBrowser},{patcher.session,ChromeBrowser}};
    float dpi=1.f;
    bool managed=false,paused=false,modal=false,exitAfter=false,threadActive=false,tray=false;
    bool loginWait=false,mouseTracking=false,closing=false;
    bool tracked[BrowserCount]{};
    bool pending=false;
    Profile queued{};
    Job nextJob=Job::Inspect;
    unsigned phase=0;
    UINT64 loginDue=0;
    Current current{};
    Answer reply;
    std::thread worker;
    ~Panel(){ if(worker.joinable())worker.join(); }
    void redraw(){if(h)InvalidateRect(h,nullptr,FALSE);}
    void show(){ShowWindow(h,SW_RESTORE);SetForegroundWindow(h);redraw();}
    void note(const Str& s,bool err=false){
        bool prev=modal;modal=true;
        MessageBoxW(h,s.c_str(),AppName,MB_OK|(err?MB_ICONWARNING:MB_ICONINFORMATION));modal=prev;
    }
    bool confirm(const Str& s) {
        bool prev=modal;modal=true;
        int result=MessageBoxW(h,s.c_str(),AppName,MB_OKCANCEL|MB_ICONINFORMATION|MB_DEFBUTTON2);
        modal=prev;return result==IDOK;
    }
    void notify(bool add=false){
        NOTIFYICONDATAW n{};n.cbSize=sizeof(n);n.hWnd=h;n.uID=1;
        n.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;n.uCallbackMessage=uiTray;n.hIcon=icon;
        Str tip=Str(AppName)+L"  ·  "+v.screens.label()+L"\n"+v.status;
        for(const auto& b:v.browsers) if(!b.status.empty())tip+=L"\n"+b.status;
        lstrcpynW(n.szTip,tip.c_str(),ARRAYSIZE(n.szTip));
        if(add)tray=Shell_NotifyIconW(NIM_ADD,&n);
        else if(!Shell_NotifyIconW(NIM_MODIFY,&n)) tray=Shell_NotifyIconW(NIM_ADD,&n);
        if(!tray&&!IsWindowVisible(h))show();
    }
    void refreshVersions(){
        bool changed=false;
        for(auto id:browserIds){
            auto version=browserInstall(id).version;
            if(version!=v.browsers[id].version){
                v.browsers[id]={version,{}};
                changed=true;
            }
        }
        if(changed&&h){redraw();notify();}
    }
    void sync(Answer& a,bool hdr){
        const bool conflict=!processesNamed(L"Gamma22Tray.exe").empty();
        for(auto id:browserIds){
            auto& task=a.browsers[id];
            if(task.target==Mode::Unknown)continue;
            const Str name=browserSpecs[id].name;
            const Mode mode=hdr?task.target:Mode::Srgb;
            try {
                if(conflict){
                    task.status=name+L" 已跳过，请先退出 Browser Gamma Fix";
                    task.issue=true;continue;
                }
                auto status=syncers[id].sync(mode);
                if(status.skipped){
                    task.status=name+(status.lastError==ERROR_ACCESS_DENIED?L" 访问被拒绝":
                        status.lastError==ERROR_WRITE_FAULT?L" 回滚失败，请重启浏览器":L" 校验或同步失败，已跳过");
                    task.issue=true;
                }else if(status.waiting){
                    task.status=L"等待 "+name+L" 图形进程";
                    task.issue=mode==Mode::Srgb;
                }else if(status.synced){
                    task.status=name+(mode==Mode::Srgb?L" 已恢复原生":L" 已同步 · "+a.profile.label());
                }else task.status=mode==Mode::Srgb?name+L" 未运行":L"等待 "+name+L" 启动";
            }catch(...){task.status=name+L" 同步失败，请重启浏览器";task.issue=true;}
        }
    }
    // This is the only place that actually applies a curve. Desktop work
    // and browser sync are serialized. A mere inspection never applies one.
    void run(Answer& a) {
        const auto job=a.op;
        const bool apply=job==Job::Apply;
        if(job==Job::Inspect){
            patcher.desired=patcher.previous=previousCurve();
            a.current=patcher.inspect();
            return;
        }
        if(oldTray())fail(L"请先退出两个原版软件，以免重复校正",ERROR_BUSY);
        if(job==Job::BrowsersOnly){
            sync(a,detect().active());
            return;
        }
        const auto displays=detect();
        if(apply&&!displays.active())fail(L"未检测到已开启 HDR 的显示器",ERROR_NOT_READY);
        if(job==Job::Pause&&!displays.off())fail(L"HDR 状态正在变化，请稍后重试",ERROR_RETRY);
        patcher.previous=previousCurve();
        patcher.desired=apply?a.profile.curve(displays):patcher.previous;
        const Mode target=apply?patcher.desired.mode():Mode::Srgb;
        MpoChange mpo;
        mpo.prepare(apply?a.profile.mpo:0);
        a.current=patcher.set(target,mpo.changed);
        mpo.commit();
        if(mpo.ignored)a.note=L"MPO 已被其他程序修改，保留了当前值。";
        if(apply) {saveCurve(patcher.desired);a.profile.save();storeValue(L"EverApplied",1);}
        if(job==Job::Restore) storeValue(L"ApplyAtLogin",0);
        sync(a,apply&&detect().active());
    }
    void start(Job op,Profile p) {
        if(threadActive){
            if(op!=Job::BrowsersOnly) {
                queued=p;nextJob=op;pending=true;v.busy=true;redraw();
            }
            return;
        }
        reply=Answer{};reply.op=op;reply.profile=p;
        bool hasTarget=false;
        for(auto id:browserIds){
            const bool previous=tracked[id] || (op!=Job::BrowsersOnly && v.live && v.supported(id)
                                                  && v.applied.browserMode(id)!=Mode::Srgb);
            auto target=browserTarget(op,p,id,v.supported(id),previous);
            reply.browsers[id].target=target;
            hasTarget|=target!=Mode::Unknown;
        }
        if(op==Job::BrowsersOnly&&!hasTarget)return;
        if(op!=Job::BrowsersOnly){
            v.busy=true;v.warn=false;loginWait=false;
            v.status=op==Job::Inspect?L"正在检查桌面兼容性":op==Job::Apply?L"正在应用校正":L"正在恢复原生显示";
            redraw();notify();
        }
        threadActive=true;
        try {
            worker=std::thread([this]{
                try {run(reply);}
                catch(Failure f){reply.error=errorText(f);}
                catch(...){reply.error=L"操作失败，请检查系统版本、权限和显示状态。";}
                PostMessageW(h,uiDone,0,0);
            });
        }catch(...){threadActive=false;v.busy=false;throw;}
    }
    void finish(){
        if(!threadActive)return;
        worker.join();threadActive=false;
        auto a=std::move(reply);
        const auto op=a.op;
        v.busy=false;
        bool changed=false;
        Str issue;
        for(auto id:browserIds){
            auto& task=a.browsers[id];
            auto& view=v.browsers[id];
            if(task.target==Mode::Unknown) {
                if(op==Job::BrowsersOnly)continue;
            }else if(a.error.empty()) {
                tracked[id]=task.target!=Mode::Srgb||task.issue;
            }else if(op==Job::BrowsersOnly) {
                task.status=Str(browserSpecs[id].name)+L" 同步暂停，请检查其他校正工具";
                task.issue=true;
            }
            if(task.issue&&issue.empty())issue=task.status;
            changed|=task.status!=view.status||task.issue!=view.issue;
            view.status=task.status;
            view.issue=task.issue;
        }
        if(op==Job::BrowsersOnly) {
            if(changed){redraw();notify();}
            if(pending){pending=false;start(nextJob,queued);}
            else if(closing)DestroyWindow(h);
            return;
        }
        if(!a.error.empty()) {
            bool inspecting=op==Job::Inspect;
            v.status=inspecting?L"无法验证桌面状态":L"操作未完成";
            v.details=a.error;v.warn=true;
            if(inspecting){v.disabled=true;loginWait=false;}
            else {managed=false;v.live=false;paused=false;loginWait=false;}
            exitAfter=false;
            show();
            if(!inspecting)note(a.error+L"\n\n可尝试恢复原生。若仍无法恢复，保存工作后注销并重新登录。",true);
        }else{
            current=a.current;v.disabled=false;
            v.live=current.mode!=Mode::Srgb&&current.mode!=Mode::Unknown;
            v.details=L"应用时桌面可能短暂黑屏。关闭窗口可收至托盘。";
            if(op==Job::Inspect) {
                if(current.mode==Mode::Unknown) {
                    v.warn=true;v.disabled=true;v.status=L"检测到未知的桌面曲线";
                    v.details=L"请先用原工具还原，或保存工作后注销并重新登录。";
                } else if(v.live){
                    Curve last=previousCurve();
                    v.applied=Profile::load();
                    int gm=current.mode==Mode::Gamma22?220:current.mode==Mode::Gamma24?240:
                        current.mode==Mode::Gamma10?100:current.mode==Mode::LegacyGamma26?260:int(std::lround(last.gamma*100));
                    v.applied.gamma=gm;
                    v.status=L"检测到校正 · "+v.applied.label();
                    v.details=L"点击应用可接管当前设置，或选择恢复原生。";
                } else v.status=L"原生 sRGB";
            }else if(op==Job::Apply){
                v.applied=a.profile;managed=true;paused=false;
                v.status=L"已应用 · "+v.applied.label()+L" · "+v.applied.lightLabel();
                v.details=L"关闭窗口可收至托盘，右键图标可快速切换。";
            }else{
                paused=op==Job::Pause;managed=paused;
                v.status=paused?L"HDR 已关闭 · 校正已暂停":L"已恢复原生 sRGB";
                v.details=paused?L"重新打开 HDR 后将自动应用上次的校正。":L"已停止自动应用，曲线设置仍保留。";
            }
            if(!a.note.empty())v.details=a.note;
            if(!issue.empty()){
                if(exitAfter)show();
                exitAfter=false;
                if(op!=Job::Apply){v.warn=true;v.details=issue+L"，桌面操作已完成。";}
            }
            if(exitAfter){DestroyWindow(h);return;}
        }
        if(op==Job::Inspect&&loginDue&&!v.disabled){
            loginWait=true;
            v.details=L"正在等待登录延迟结束，手动设置可取消自动应用。";
        }else if(op==Job::Inspect&&!v.disabled&&!v.screens.active()){
            v.details=L"请在 Windows 显示设置中开启 HDR，或使用 Win + Alt + B。";
        }
        if(closing){DestroyWindow(h);return;}
        redraw();notify();
    }
    void tick(){
        if(modal||threadActive||closing)return;
        auto next=detect();
        auto old=v.screens;
        v.screens=next;
        if(old.label()!=next.label()||old.white!=next.white||old.count!=next.count){
            if(!managed&&!v.disabled&&!v.warn&&!loginWait&&old.active()!=next.active())
                v.details=next.active()?L"应用时桌面可能短暂黑屏。关闭窗口可收至托盘。":
                    L"请在 Windows 显示设置中开启 HDR，或使用 Win + Alt + B。";
            redraw();notify();
        }
        if((++phase%15)==0)refreshVersions();
        if(loginWait&&GetTickCount64()>=loginDue){
            loginWait=false;loginDue=0;
            if(next.active()){start(Job::Apply,v.draft);return;}
            if(v.draft.follow){managed=paused=true;v.applied=v.draft;v.status=L"等待 HDR 开启";v.details=L"检测到 HDR 后将自动应用已保存的设置。";}
            else v.details=L"未开启 HDR，已跳过登录校正。";
            notify();redraw();
        }
        const auto action=hdrEvent(managed,v.applied.follow,paused,next);
        if(action==HdrEvent::Pause){start(Job::Pause,v.applied);return;}
        if(action==HdrEvent::Resume){start(Job::Apply,v.applied);return;}
        if(v.live&&current.pid){
            DWORD pid=currentDwm(patcher.session);
            if(pid&&pid!=current.pid) {
                managed=false;paused=false;v.live=false;
                start(Job::Inspect,v.draft);return;
            }
        }
        if(managed&&v.live&&(next.active()||next.off()))
            start(Job::BrowsersOnly,v.applied);
    }
    void request(Profile p){
        loginDue=0;loginWait=false;
        if(!detect().active()||v.disabled){note(L"请先在 Windows 显示设置中开启 HDR 并确认桌面校验通过。",true);return;}
        if((p.mpo!=0&&p.mpo!=v.applied.mpo)||(!managed&&p.mpo!=0)){
            if(!confirm(L"此操作会更改系统的多平面叠加设置，可能影响游戏表现。\n恢复原生时会还原本程序修改前的设置。继续应用？"))return;
        }
        if(!managed && !confirm(L"应用校正会重启桌面窗口管理器，屏幕可能短暂黑屏。\n\n"
            L"请先保存正在进行的工作。可从面板或托盘菜单恢复原生显示。要继续吗？"))return;
        v.draft=p;start(Job::Apply,p);
    }
    void command(int id){
        if(!id)return;
        if(id==TrayShow){show();return;}
        if(v.busy)return;
        if(id==Gear||id==Light||id==uiTray){
            POINT pt{};GetCursorPos(&pt);
            for(auto b:buttons)if(b.id==id){pt={LONG((b.x+2)*dpi),LONG((b.y+b.h+3)*dpi)};ClientToScreen(h,&pt);}
            modal=true;int n=popup(h,pt,id,v);modal=false;
            if(n)command(n);
            return;
        }
        if(id==TrayExit) {
            if(v.live||setting(L"HasMpoBackup")) {
                if(!confirm(L"退出后会停止监测，已应用的显示校正和 MPO 设置可能保留。\n如需撤销，请取消后选“恢复原生并退出”。继续退出？"))return;
            }
            if(threadActive)closing=true;else DestroyWindow(h);return;
        }
        if(id==Restore||id==TrayNativeExit) {
            loginDue=0;loginWait=false;
            if((v.live||v.warn||setting(L"HasMpoBackup"))&&!confirm(L"恢复原生可能使屏幕短暂黑屏，同时会停止登录后自动应用校正。继续吗？"))return;
            exitAfter=id==TrayNativeExit;
            start(Job::Restore,v.applied);return;
        }
        if(id==Apply){request(v.draft);return;}
        if(id==Reapply||id==Tray20||id==Tray22||id==Tray24||id==Tray10) {
            auto p=Profile::load();
            if(id!=Reapply)p.gamma=id==Tray20?200:id==Tray22?220:id==Tray24?240:100;
            request(p);return;
        }
        modal=true;
        struct End {bool& flag; ~End(){flag=false;}} end{modal};
        auto& p=v.draft;
        switch(id){
        case G20:p.gamma=200;break;
        case G22:p.gamma=220;break;
        case G24:p.gamma=240;break;
        case Linear:p.gamma=100;break;
        case Custom:
            if(!Input{L"自定义 Gamma",L"请输入 0.10 至 10.00 的数值，最多两位小数。",p.gamma,10,1000,100}.ask(h,p.gamma))return;
            break;
        case Follow:p.follow=!p.follow;break;
        case Edge:if(!v.supported(EdgeBrowser))return;p.edge=!p.edge;break;
        case Chrome:if(!v.supported(ChromeBrowser))return;p.chrome=!p.chrome;break;
        case LightSys:p.light=0;break;
        case LightNits:
            if(!Input{L"目标 SDR 亮度",L"参考白亮度（1 至 10000 nit，整数）",p.nits,1,10000,1}.ask(h,p.nits))return;
            p.light=1;break;
        case LightScale:
            if(!Input{L"兼容倍率",L"原版兼容参数（0.01 至 100），实际倍率为其平方根。",p.factor,1,10000,100}.ask(h,p.factor))return;
            p.light=2;break;
        case MpoSystem:case MpoOn:case MpoOff:p.mpo=id-MpoSystem;break;
        case Alpha:p.alpha=!p.alpha;break;
        case Login:{
            bool yes=!autoStart();
            if(yes&&!confirm(L"将为当前用户开启登录启动。程序启动时仍会请求管理员权限。\n默认只进入托盘。要自动校正，可另行勾选“登录后自动应用上次校正”。"))return;
            setAutoStart(yes);storeValue(L"ApplyAtLogin",0);loginWait=false;loginDue=0;
            v.details=yes?L"已开启登录启动，默认只进入托盘。":L"已关闭登录启动。";redraw();return;
        }
        case SkipStart:{
            bool yes=!setting(L"ApplyAtLogin");
            if(yes&&!setting(L"EverApplied")){note(L"请先成功应用一次校正，再开启此选项。");return;}
            if(yes&&!confirm(L"以后登录时，程序会在 HDR 开启后应用上次成功保存的方案，桌面可能短暂黑屏。继续吗？"))return;
            storeValue(L"ApplyAtLogin",yes);if(!yes){loginWait=false;loginDue=0;}
            v.details=yes?L"登录后会自动应用已保存的方案。":L"已关闭登录后自动校正。";redraw();return;
        }
        case Delay:{
            int s=setting(L"Delay",5);
            if(Input{L"登录后延迟",L"等待 0 至 300 秒后自动应用（整数）",s,0,300,1}.ask(h,s))storeValue(L"Delay",s);
            return;
        }
        case DumpBig:case DumpAll:{auto path=chooseDump(h,id==DumpBig);if(!path.empty())note(path);return;}
        case About:DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(201),h,aboutProc,0);return;
        default:return;
        }
        loginWait=false;loginDue=0;
        if(!v.disabled)v.details=p.gamma==100?L"线性模式仅供测试，应用后暗部会明显变亮。":L"设置待应用。切换曲线可能使桌面短暂黑屏。";
        redraw();
    }
    void resize(UINT dpiValue,int x,int y,bool center){
        dpi=dpiValue/96.f;
        RECT r{0,0,LONG(WW*dpi+0.5f),LONG(HH*dpi+0.5f)};
        AdjustWindowRectExForDpi(&r,DWORD(GetWindowLongW(h,GWL_STYLE)),FALSE,0,dpiValue);
        const int w=r.right-r.left,height=r.bottom-r.top;
        if(center){
            RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
            x=work.left+std::max(0L,(work.right-work.left-w)/2);
            y=work.top+std::max(0L,(work.bottom-work.top-height)/2);
        }
        SetWindowPos(h,nullptr,x,y,w,height,SWP_NOACTIVATE|SWP_NOZORDER);
    }
    void paint(){
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        RECT r{};GetClientRect(h,&r);
        if(r.right>0&&r.bottom>0){
            gp::Bitmap bitmap(r.right,r.bottom,PixelFormat32bppPARGB);
            {gp::Graphics g(&bitmap);g.ScaleTransform(dpi,dpi);Canvas c(g);c.draw(v);}
            gp::Graphics g(dc);g.DrawImage(&bitmap,0,0,r.right,r.bottom);
        }
        EndPaint(h,&ps);
    }
    int hit(int x,int y)const{
        auto a=x/dpi,b=y/dpi;
        if(v.busy)return 0;
        for(auto key:buttons)if(a>=key.x&&a<key.x+key.w&&b>=key.y&&b<key.y+key.h){
            if(v.unavailable(key.id))return 0;
            return key.id;
        }
        return 0;
    }
    LRESULT message(UINT m,WPARAM w,LPARAM l){
        if(taskbar&&taskbar==m){notify(true);return 0;}
        int x=GET_X_LPARAM(l),y=GET_Y_LPARAM(l);
        switch(m){
        case WM_DPICHANGED:{auto* r=(RECT*)l;resize(HIWORD(w),r->left,r->top,false);return 0;}
        case WM_PAINT:paint();return 0;
        case WM_ERASEBKGND:return 1;
        case WM_MOUSEMOVE:{
            if(!mouseTracking){TRACKMOUSEEVENT e{sizeof(e),TME_LEAVE,h,0};TrackMouseEvent(&e);mouseTracking=true;}
            int k=hit(x,y);int probe=v.probe;
            if(x/dpi>=478&&x/dpi<=708&&y/dpi>=166&&y/dpi<=349)
                probe=std::clamp(int(std::lround((x/dpi-478)/2.3)),0,100);
            if(v.hot!=k||probe!=v.probe){v.hot=k;v.probe=probe;redraw();}
            SetCursor(LoadCursorW(nullptr,k?IDC_HAND:IDC_ARROW));return 0;
        }
        case WM_MOUSELEAVE:mouseTracking=false;v.hot=0;redraw();return 0;
        case WM_LBUTTONDOWN:v.focus=0;v.down=hit(x,y);if(v.down)SetCapture(h);redraw();return 0;
        case WM_LBUTTONUP:{int id=v.down;v.down=0;ReleaseCapture();redraw();if(id&&hit(x,y)==id)command(id);return 0;}
        case WM_CAPTURECHANGED:v.down=0;redraw();return 0;
        case WM_KEYDOWN:
            if(w==VK_ESCAPE)PostMessageW(h,WM_CLOSE,0,0);
            if(w==VK_TAB) {
                int n=ARRAYSIZE(buttons),i=0;while(i<n&&buttons[i].id!=v.focus)++i;
                int dir=(GetKeyState(VK_SHIFT)&0x8000)?-1:1;
                if(i==n)i=dir==1?-1:0;
                for(int j=0;j<n;++j){i=(i+dir+n)%n;auto k=buttons[i];if(hit(int((k.x+3)*dpi),int((k.y+3)*dpi))){v.focus=k.id;break;}}
                redraw();
            }
            if((w==VK_RETURN||w==VK_SPACE)&&v.focus)command(v.focus);
            return 0;
        case WM_TIMER:if(w==1)tick();return 0;
        case WM_DISPLAYCHANGE:redraw();return 0;
        case uiDone:finish();return 0;
        case uiTray:
            if(!modal){
                if(l==WM_LBUTTONUP||l==NIN_SELECT||l==NIN_KEYSELECT)show();
                else if(l==WM_RBUTTONUP||l==WM_CONTEXTMENU)command(uiTray);
            }
            return 0;
        case WM_CLOSE:if(tray)ShowWindow(h,SW_HIDE);else command(TrayExit);return 0;
        case WM_DESTROY:{
            KillTimer(h,1);NOTIFYICONDATAW n{};n.cbSize=sizeof(n);n.hWnd=h;n.uID=1;Shell_NotifyIconW(NIM_DELETE,&n);PostQuitMessage(0);return 0;
        }}
        return DefWindowProcW(h,m,w,l);
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
        if(m==WM_NCCREATE){
            auto a=(Panel*)((CREATESTRUCTW*)l)->lpCreateParams;a->h=h;
            SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)a);
        }
        auto a=(Panel*)GetWindowLongPtrW(h,GWLP_USERDATA);
        if(!a)return DefWindowProcW(h,m,w,l);
        try{return a->message(m,w,l);}
        catch(Failure e){a->modal=false;a->note(errorText(e),true);}
        catch(...){a->modal=false;a->note(L"无法完成该操作，请检查权限和文件路径。",true);}
        return 0;
    }
    int open(HINSTANCE instance,bool login){
        icon=LoadIconW(instance,MAKEINTRESOURCEW(101));
        WNDCLASSW wc{};wc.hInstance=instance;wc.lpfnWndProc=proc;wc.hIcon=icon;
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=PanelClass;
        if(!RegisterClassW(&wc))fail(L"注册窗口");
        taskbar=RegisterWindowMessageW(L"TaskbarCreated");
        v.screens=detect();v.draft=Profile::load();v.applied=v.draft;refreshVersions();
        if(!CreateWindowExW(0,PanelClass,L"光阶 HDR  ·  SDR 色彩校正  ·  1.1.0",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
            CW_USEDEFAULT,CW_USEDEFAULT,WW,HH,nullptr,nullptr,instance,this))fail(L"创建主面板");
        resize(GetDpiForWindow(h),0,0,true);
        ChangeWindowMessageFilterEx(h,uiTray,MSGFLT_ALLOW,nullptr);
        ChangeWindowMessageFilterEx(h,taskbar,MSGFLT_ALLOW,nullptr);
        if(login&&autoStart()&&setting(L"ApplyAtLogin")&&setting(L"EverApplied"))
            loginDue=GetTickCount64()+1000*std::min<DWORD>(300,setting(L"Delay",5));
        notify(true);if(!login||!tray)show();
        start(Job::Inspect,v.draft);
        if(!SetTimer(h,1,1800,nullptr))fail(L"启动显示状态监测");
        MSG msg{};
        while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
        return 0;
    }
};
#ifndef LIGHTSTEP_TEST
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int) {
    if(Str(args)==L"--check-chrome")return checkBrowser(ChromeBrowser);
    if(Str(args)==L"--check-edge")return checkBrowser(EdgeBrowser);
    if(Str(args)==L"--check"){
        // Offline compatibility test: no tray, registry changes or elevation.
        try {
            wchar_t dir[MAX_PATH]{};
            if(!GetSystemDirectoryW(dir,MAX_PATH))return 2;
            std::ifstream file(fs::path(dir)/L"dwmcore.dll",std::ios::binary);
            std::vector<Byte> disk((std::istreambuf_iterator<char>(file)),{});
            auto plan=dwmShaders::combined(disk,Sha256{},{2.35f,1.5f},{2.4f});
            return plan.regions.empty()||plan.edits.empty()?3:0;
        }catch(...){return 4;}
    }
    bool login=Str(args)==L"--login";
    try {
        if(HWND first=FindWindowW(PanelClass,nullptr)){
            if(!login){
                // The 1.0 tray uses the same single-instance lock. Opening it
                // silently makes the new Chrome switch appear to be missing.
                if(first==FindWindowW(PanelClass,L"光阶 HDR  ·  SDR 色彩校正")){
                    MessageBoxW(nullptr,L"旧版光阶 HDR 仍在运行。\n\n请右键点击托盘图标，选择“退出程序”，然后重新打开新版以使用 Chrome 同步。",
                                AppName,MB_OK|MB_ICONINFORMATION);
                }else{ShowWindowAsync(first,SW_RESTORE);SetForegroundWindow(first);}
            }
            return 0;
        }
        if(!IsUserAnAdmin()){
            if(Str(args)==L"--panel-admin"||Str(args)==L"--login-admin")fail(L"需要管理员权限",ERROR_ACCESS_DENIED);
            auto file=exePath();
            SHELLEXECUTEINFOW s{};s.cbSize=sizeof(s);s.lpVerb=L"runas";s.lpFile=file.c_str();s.lpParameters=login?L"--login-admin":L"--panel-admin";s.nShow=SW_SHOWNORMAL;
            if(!ShellExecuteExW(&s)&&GetLastError()!=ERROR_CANCELLED)fail(L"请求管理员权限");
            return 0;
        }
        login|=Str(args)==L"--login-admin";
        Handle lock(CreateMutexW(nullptr,FALSE,L"Local\\Lightstep.HDR.Single.1"));
        if(!lock.value)fail(L"创建实例锁");
        if(GetLastError()==ERROR_ALREADY_EXISTS)return 0;
        if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))fail(L"启动 Windows 组件");
        ULONG_PTR token;gp::GdiplusStartupInput input;
        if(gp::GdiplusStartup(&token,&input,nullptr)!=gp::Ok) fail(L"初始化绘图");
        int result;
        {Panel app;result=app.open(instance,login);}
        gp::GdiplusShutdown(token);CoUninitialize();return result;
    }catch(Failure f){MessageBoxW(nullptr,errorText(f).c_str(),AppName,MB_ICONERROR);}
    catch(...){MessageBoxW(nullptr,L"无法启动显示校正。",AppName,MB_ICONERROR);}
    return 1;
}
#endif

