#pragma once
struct Input {
    Str title,hint;
    int value,low,high,units;
    static INT_PTR CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l) {
        if(m==WM_INITDIALOG){
            auto* a=(Input*)l; SetWindowLongPtrW(h,DWLP_USER,l);
            SetWindowTextW(h,a->title.c_str());SetDlgItemTextW(h,301,a->hint.c_str());
            SetDlgItemTextW(h,302,num(double(a->value)/a->units,a->units==1?0:2).c_str());
            SendDlgItemMessageW(h,302,EM_SETLIMITTEXT,12,0); SendDlgItemMessageW(h,302,EM_SETSEL,0,-1);
            return TRUE;
        }
        if(m==WM_COMMAND){
            if(LOWORD(w)==IDOK){
                auto* a=(Input*)GetWindowLongPtrW(h,DWLP_USER);
                wchar_t s[32]{};GetDlgItemTextW(h,302,s,32);
                for(auto& c:s)if(c==L',') c=L'.';
                wchar_t* end=nullptr;double v=wcstod(s,&end)*a->units;
                if(end==s||*end||!std::isfinite(v)||v<a->low||v>a->high||std::abs(std::round(v)-v)>0.000001){
                    MessageBoxW(h,a->hint.c_str(),L"输入的数值无效",MB_ICONWARNING);
                    SetFocus(GetDlgItem(h,302));return TRUE;
                }
                a->value=int(std::round(v));EndDialog(h,IDOK);return TRUE;
            }
            if(LOWORD(w)==IDCANCEL){EndDialog(h,IDCANCEL);return TRUE;}
        }
        return FALSE;
    }
    bool ask(HWND parent,int& result) {
        if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(200),parent,proc,(LPARAM)this)!=IDOK)return false;
        result=value;return true;
    }
};
Str notice(){
    auto h=GetModuleHandleW(nullptr);auto res=FindResourceW(h,MAKEINTRESOURCEW(105),RT_RCDATA);
    DWORD size=SizeofResource(h,res);auto raw=(const char*)LockResource(LoadResource(h,res));
    Str s(size,0);s.resize(MultiByteToWideChar(CP_UTF8,0,raw,size,s.data(),size));
    Str out;for(auto c:s){if(c==L'\n')out+=L'\r';if(c!=L'\r')out+=c;}
    return out;
}
INT_PTR CALLBACK aboutProc(HWND h,UINT m,WPARAM w,LPARAM) {
    if(m==WM_INITDIALOG){SetDlgItemTextW(h,302,notice().c_str());SetFocus(GetDlgItem(h,IDOK));return FALSE;}
    if(m==WM_COMMAND&&(LOWORD(w)==IDOK||LOWORD(w)==IDCANCEL)){EndDialog(h,0);return TRUE;}
    return FALSE;
}
Str chooseDump(HWND h,bool top) {
    IFileOpenDialog* dialog=nullptr;
    if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog))))fail(L"打开文件夹选择器");
    DWORD opts=0;dialog->GetOptions(&opts);dialog->SetOptions(opts|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST);
    dialog->SetTitle(L"选择导出位置，将创建独立的 DXBC 子目录");
    IShellItem* item=nullptr; PWSTR raw=nullptr;
    if(SUCCEEDED(dialog->Show(h))&&SUCCEEDED(dialog->GetResult(&item))){
        item->GetDisplayName(SIGDN_FILESYSPATH,&raw);item->Release();
    }
    dialog->Release();if(!raw)return {};
    fs::path base(raw);CoTaskMemFree(raw);
    SYSTEMTIME tm;GetLocalTime(&tm);
    wchar_t name[70];swprintf(name,70,L"DXBC-%04d%02d%02d-%02d%02d%02d",tm.wYear,tm.wMonth,tm.wDay,tm.wHour,tm.wMinute,tm.wSecond);
    return dumpShaders(base/name,top);
}
void item(HMENU h,int id,const Str& label,bool checked=false,bool enabled=true) {
    AppendMenuW(h,MF_STRING|(checked?MF_CHECKED:0)|(enabled?0:MF_GRAYED),id,label.c_str());
}
void sep(HMENU h){AppendMenuW(h,MF_SEPARATOR,0,nullptr);}
void child(HMENU h,HMENU list,const wchar_t* label){AppendMenuW(h,MF_POPUP,UINT_PTR(list),label);}
int popup(HWND hwnd,POINT pt,int id,const View& v) {
    HMENU m=CreatePopupMenu();
    const auto& p=v.draft;
    if(id==Light) {
        item(m,LightSys,L"跟随系统",p.light==0);
        item(m,LightNits,L"目标亮度（nit）…",p.light==1);
        item(m,LightScale,L"兼容倍率…",p.light==2);
    } else if(id==Gear) {
        HMENU mpo=CreatePopupMenu();
        item(mpo,MpoSystem,L"保持原设置",p.mpo==0);
        item(mpo,MpoOn,L"启用 MPO",p.mpo==1);
        item(mpo,MpoOff,L"禁用 MPO",p.mpo==2);
        child(m,mpo,L"多平面叠加（MPO）");
        item(m,Alpha,L"提亮时补偿窗口透明度",p.alpha);
        sep(m);
        bool login=autoStart();
        item(m,Login,L"登录时启动到托盘",login);
        item(m,SkipStart,L"登录后自动应用上次校正",setting(L"ApplyAtLogin")!=0,login);
        item(m,Delay,L"登录后延迟 "+std::to_wstring(setting(L"Delay",5))+L" 秒…",false,login);
        sep(m);
        HMENU dump=CreatePopupMenu();
        item(dump,DumpBig,L"仅顶层着色器库");item(dump,DumpAll,L"全部着色器");
        child(m,dump,L"导出原始着色器");
        item(m,About,L"使用说明与许可");
        sep(m);item(m,TrayNativeExit,L"恢复原生并退出");item(m,TrayExit,L"退出程序");
    } else {
        item(m,TrayShow,L"打开光阶 HDR");SetMenuDefaultItem(m,TrayShow,FALSE);
        sep(m);
        bool ok=!v.busy&&v.screens.active()&&!v.disabled;
        item(m,Tray20,L"Gamma 2.0",v.live&&v.applied.gamma==200,ok);
        item(m,Tray22,L"Gamma 2.2",v.live&&v.applied.gamma==220,ok);
        item(m,Tray24,L"Gamma 2.4",v.live&&v.applied.gamma==240,ok);
        item(m,Tray10,L"线性测试",v.live&&v.applied.gamma==100,ok);
        item(m,Reapply,L"应用已保存的方案",false,ok);
        item(m,Restore,L"恢复原生",false,!v.busy);
        sep(m);
        item(m,TrayNativeExit,L"恢复原生并退出",false,!v.busy);
        item(m,TrayExit,L"退出程序",false,!v.busy);
    }
    SetForegroundWindow(hwnd);
    auto choice=TrackPopupMenuEx(m,TPM_RIGHTBUTTON|TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,hwnd,nullptr);
    DestroyMenu(m);PostMessageW(hwnd,WM_NULL,0,0);return int(choice);
}

