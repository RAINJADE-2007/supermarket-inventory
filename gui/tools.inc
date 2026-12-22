// Modal input, results and charts share the same DPI-scaled layout.
struct ToolDialog {
    std::wstring title,description,value;
    bool input,secret;
    std::vector<double> points;
    HFONT face=nullptr;
    int unit=96;
    int px(int n) const {return MulDiv(n,unit,96);}
    ToolDialog(std::wstring t,std::wstring d,bool edit=false,bool password=false)
        :title(t),description(d),input(edit),secret(password){}
    static INT_PTR CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
        if(msg==WM_INITDIALOG){
            SetWindowLongPtrW(h,DWLP_USER,l);
            auto& a=*reinterpret_cast<ToolDialog*>(l);
            a.unit=GetDpiForWindow(h);
            a.face=font(a.px(15));
            int height=a.input?190:490;
            RECT r; GetWindowRect(GetParent(h),&r);
            MoveWindow(h,(r.left+r.right-a.px(620))/2,(r.top+r.bottom-a.px(height))/2,a.px(620),a.px(height),TRUE);
            SetWindowTextW(h,a.title.c_str());
            auto add=[&](const wchar_t* type,const wchar_t* label,int id,DWORD style,int x,int y,int width,int cy){
                HWND c=child(h,type,label,id,style);
                SendMessageW(c,WM_SETFONT,(WPARAM)a.face,TRUE);
                MoveWindow(c,a.px(x),a.px(y),a.px(width),a.px(cy),TRUE);
                return c;
            };
            if(a.input){
                add(L"STATIC",a.description.c_str(),0,0,20,12,550,38);
                HWND field=add(L"EDIT",a.value.c_str(),44,WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL|(a.secret?ES_PASSWORD:0),20,53,550,28);
                SendMessageW(field,EM_SETSEL,0,-1);
                add(L"BUTTON",L"取消",IDCANCEL,WS_TABSTOP,362,98,98,32);
            }else{
                add(L"EDIT",a.description.c_str(),45,ES_READONLY|ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL|WS_TABSTOP,
                    16,14,562,a.points.empty()?364:210);
            }
            add(L"BUTTON",a.input?L"确定":L"关闭",IDOK,BS_DEFPUSHBUTTON|WS_TABSTOP,472,height-92,98,32);
            return TRUE;
        }
        auto a=reinterpret_cast<ToolDialog*>(GetWindowLongPtrW(h,DWLP_USER));
        if(!a) return FALSE;
        if(msg==WM_COMMAND && (LOWORD(w)==IDOK||LOWORD(w)==IDCANCEL)){
            if(LOWORD(w)==IDOK && a->input) a->value=readText(GetDlgItem(h,44));
            EndDialog(h,LOWORD(w)); return TRUE;
        }
        if(msg==WM_PAINT && !a->points.empty()){
            PAINTSTRUCT paint; HDC dc=BeginPaint(h,&paint);
            auto& v=a->points;
            double peak=std::max(1.0,*std::max_element(v.begin(),v.end()));
            HPEN pen=CreatePen(PS_SOLID,a->px(3),RGB(20,130,112));
            auto old=SelectObject(dc,pen);
            MoveToEx(dc,a->px(24),a->px(375),nullptr);LineTo(dc,a->px(570),a->px(375));
            for(size_t i=0;i<v.size();i++){
                int x=a->px(32+int(530*i/std::max<size_t>(1,v.size()-1))),y=a->px(372-int(126*v[i]/peak));
                if(i) LineTo(dc,x,y); else MoveToEx(dc,x,y,nullptr);
                if(v.size()<100) Ellipse(dc,x-4,y-4,x+4,y+4);
            }
            SelectObject(dc,old); DeleteObject(pen); EndPaint(h,&paint);return TRUE;
        }
        return FALSE;
    }
    bool show(HWND owner){
        struct Layout{DLGTEMPLATE d;WORD menu,cls,caption;} layout{};
        layout.d.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME;
        bool ok=DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&layout.d,owner,proc,(LPARAM)this)==IDOK;
        DeleteObject(face);
        return ok;
    }
};

bool authenticate(HWND window){
    const wchar_t* file=L"inventory-admin.bin";
    bool setup=GetFileAttributesW(file)==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND;
    ToolDialog prompt(setup?L"首次设置管理员":L"管理员登录",setup?L"请设置本机管理员密码，至少 8 位。取消后以访客身份浏览。":L"请输入本机库存管理员密码",true,true);
    if(!prompt.show(window)) return false;
    if(prompt.value.size()<8) return false;
    BYTE saved[48]={},digest[32]={};
    if(setup){
        ToolDialog again(L"确认密码",L"请再次输入管理员密码",true,true);
        if(!again.show(window)||again.value!=prompt.value||BCryptGenRandom(nullptr,saved,16,BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0) return false;
    }else{
        HANDLE h=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        if(h==INVALID_HANDLE_VALUE) return false;
        DWORD n=0;BOOL ok=ReadFile(h,saved,sizeof(saved),&n,nullptr);CloseHandle(h);
        if(!ok||n!=sizeof(saved)) return false;
    }
    BCRYPT_ALG_HANDLE alg=nullptr;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG)!=0) return false;
    auto status=BCryptDeriveKeyPBKDF2(alg,(PUCHAR)&prompt.value[0],prompt.value.size()*sizeof(wchar_t),saved,16,600000,digest,32,0);
    BCryptCloseAlgorithmProvider(alg,0);
    if(status!=0) return false;
    if(!setup){
        unsigned diff=0;
        for(int i=0;i<32;i++) diff|=saved[16+i]^digest[i];
        return diff==0;
    }
    memcpy(saved+16,digest,32);
    HANDLE h=CreateFileW(file,GENERIC_WRITE,0,nullptr,CREATE_NEW,0,nullptr);
    if(h==INVALID_HANDLE_VALUE) return false;
    DWORD n=0;BOOL ok=WriteFile(h,saved,sizeof(saved),&n,nullptr); CloseHandle(h);
    return ok && n==sizeof(saved);
}

std::wstring datePlus(int days){
    SYSTEMTIME t;GetLocalTime(&t);
    FILETIME ft;SystemTimeToFileTime(&t,&ft);
    ULARGE_INTEGER u;u.LowPart=ft.dwLowDateTime;u.HighPart=ft.dwHighDateTime;
    u.QuadPart+=days*864000000000ULL;
    ft.dwLowDateTime=u.LowPart;ft.dwHighDateTime=u.HighPart;
    FileTimeToSystemTime(&ft,&t);
    wchar_t d[24];swprintf(d,24,L"%04u-%02u-%02u",unsigned(t.wYear),unsigned(t.wMonth),unsigned(t.wDay));
    return d;
}
