// Run from an isolated test directory containing tests/fixture.tsv copied to 库存记录.txt.
#include "../gui/main.cpp"
#include <cassert>
#include <iostream>
static int stage=0;
static void CALLBACK clickDialog(HWND,UINT,UINT_PTR,DWORD){
    HWND h=GetActiveWindow();
    if(!h || !GetDlgItem(h,IDOK))return;
    if(stage<2){
        assert(GetDlgItem(h,44));
        SetDlgItemTextW(h,44,L"temporary-ui-test-only");
        ++stage;
        PostMessageW(h,WM_COMMAND,IDOK,0);
    }else{
        int combo=stage==2?301:302;
        assert(SendDlgItemMessageW(h,combo,CB_GETCOUNT,0,0)>=5);
        assert(SendDlgItemMessageW(h,combo,CB_SETCURSEL,1,0)==1);
        assert(!readText(GetDlgItem(h,combo)).empty());
        ++stage;
        PostMessageW(h,WM_COMMAND,IDCANCEL,0);
    }
}
namespace { struct ShelfTest{
    static void run(Dashboard& app,HWND h){
        SendMessageW(h,WM_COMMAND,reports,0);
        assert(app.shelf.size()==5 && app.selectedCategory=="饮料");
        auto table=app.table();
        assert(Header_GetItemCount(ListView_GetHeader(table))==6);
        assert(ListView_GetItemCount(table)==8);
        SetWindowPos(h,nullptr,0,0,app.scale.pixels(1270),app.scale.pixels(850),SWP_NOMOVE|SWP_NOZORDER);
        using Clock=std::chrono::steady_clock;
        auto start=Clock::now();
        for(int pass=0;pass<20;++pass){
            for(int page:{products,alerts,overview,writeOffPage,movementPage,backupPage,reports}){
                app.setPage(page);
                assert(app.page==page);
                int columns=Header_GetItemCount(ListView_GetHeader(table));
                assert(columns==(page==reports?6:page==backupPage?4:7));
                if(page==reports)assert(ListView_GetItemCount(table)==8);
                if(page==products)assert(ListView_GetItemCount(table)==app.list.count());
            }
        }
        double ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        FILE* perf=fopen("timing.txt","w");
        assert(perf);fprintf(perf,"140 transitions (layout + data): %.2f ms, %.3f ms each\n",ms,ms/140);
        fclose(perf);
        auto r=app.rack();
        for(int j=0;j<5;j++){
            LPARAM pos=MAKELPARAM(app.scale.pixels((r.slot(j)+r.slot(j+1))/2),app.scale.pixels(r.y+60));
            SendMessageW(h,WM_MOUSEMOVE,0,pos);
            assert(app.hotBasket==j);
            SendMessageW(h,WM_LBUTTONUP,0,pos);
            assert(app.currentBasket()==j);
            assert(ListView_GetItemCount(table)==app.shelf[j].totals.productKinds);
        }
        if(app.frameTimer){
            app.stopAnimation();
            app.hotBasket=2;
            app.startAnimation();
            auto first=Clock::now();
            int ticks=0;
            while(app.animationTimer() && ticks<60){
                assert(WaitForSingleObject(app.animationTimer(),1000)==WAIT_OBJECT_0);
                app.tick();++ticks;
            }
            assert(!app.animating && app.lift[2]==1.f && ticks>0);
            double span=std::chrono::duration<double,std::milli>(Clock::now()-first).count();
            perf=fopen("timing.txt","a");
            assert(perf);fprintf(perf,"%d hover ticks in %.2f ms; mean %.2f ms\n",ticks,span,span/ticks);fclose(perf);
        }
        app.chooseBasket(2);
        assert(app.selectedCategory=="肉类" && app.visible.size()==1 && app.visible[0].id=="M001");
        assert(app.shelfTotals().find(L"48 件")!=std::wstring::npos);
        app.lift[2]=1;
        RECT rc{};GetClientRect(h,&rc);
        HDC dc=CreateCompatibleDC(nullptr);
        BITMAPINFO bi={};
        auto& header=bi.bmiHeader;
        header.biSize=sizeof(header);header.biWidth=rc.right;header.biHeight=rc.bottom;
        header.biPlanes=1;header.biBitCount=32;
        void* bits=nullptr;
        auto bm=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
        auto old=SelectObject(dc,bm);
        assert(app.surface.begin(dc,rc,app.scale.dpi));
        app.drawContent();assert(app.surface.end());
        start=Clock::now();
        for(int i=0;i<60;i++){
            app.lift[2]=float(i%15)/15;
            RECT band=app.scale.rect(area(app.left(),app.cardTop(),app.bodyWidth(),app.shelfHeight()));

            assert(app.surface.begin(dc,band,app.scale.dpi));
            app.drawShelf();

            assert(app.surface.end());
        }
        ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        perf=fopen("timing.txt","a");
        assert(perf);fprintf(perf,"60 offscreen draws: %.2f ms, %.3f ms each\n",ms,ms/60);
        fclose(perf);
        auto capture=[&](const char* path){
        assert(app.surface.begin(dc,rc,app.scale.dpi));
        app.drawContent();assert(app.surface.end());
        for(auto child:app.controls){
            if(!child || !(GetWindowLongW(child,GWL_STYLE)&WS_VISIBLE))continue;
            RECT bounds;GetWindowRect(child,&bounds);
            MapWindowPoints(nullptr,h,(POINT*)&bounds,2);
            int saved=SaveDC(dc);
            IntersectClipRect(dc,bounds.left,bounds.top,bounds.right,bounds.bottom);
            SetViewportOrgEx(dc,bounds.left,bounds.top,nullptr);
            SendMessageW(child,WM_PRINT,(WPARAM)dc,PRF_CLIENT|PRF_CHILDREN|PRF_NONCLIENT|PRF_ERASEBKGND);
            RestoreDC(dc,saved);
        }
        GdiFlush();
        BITMAPFILEHEADER file={};
        file.bfType=0x4d42;file.bfOffBits=sizeof(file)+sizeof(header);
        file.bfSize=file.bfOffBits+rc.right*rc.bottom*4;
        auto out=fopen(path,"wb");assert(out);
        fwrite(&file,1,sizeof(file),out);fwrite(&header,1,sizeof(header),out);fwrite(bits,1,rc.right*rc.bottom*4,out);fclose(out);
        };
        capture("shelf.bmp");
        assert(app.goods.size()==5 && app.goods[2].desired==1 && app.goods[0].desired==8);
        auto original=app.list;
        app.setPage(products);
        Product added=original.items()[0];added.id="TEST-001";added.category="肉类";
        assert(app.list.append(added));app.refreshData();app.setPage(reports);
        assert(app.goods[2].desired==2 && app.goods[2].amount==1);
        app.advanceGoods(300);assert(app.goods[2].amount==2);
        app.setPage(products);app.list=original;app.refreshData();app.setPage(reports);
        assert(app.goods[2].desired==1 && app.goods[2].amount==2);
        app.advanceGoods(300);assert(app.goods[2].items.size()==1);
        app.setPage(labPage);
        assert(!(GetWindowLongW(table,GWL_STYLE)&WS_VISIBLE));
        assert(GetWindowLongW(app.controls[labRun],GWL_STYLE)&WS_VISIBLE);
        for(int t=0;t<5;t++){
            app.command(labFirst+t,BN_CLICKED);
            app.command(labRun,BN_CLICKED);
            assert(app.task.valid());
            app.task.wait();
            MSG done{};
            assert(PeekMessageW(&done,h,WM_APP+52,WM_APP+52,PM_REMOVE));
            DispatchMessageW(&done);
            assert(!app.task.valid() && app.measurements.size()==5);
            app.labMouse(app.sampleX(3),app.plotArea().top+4,true);
            assert(app.chosenSample==3 && app.hoverSample==3);
            if(!t)capture("lab.bmp");
            if(t==1)capture("sort.bmp");
        }
        app.choices={{1,4,0,3}};app.clearLab();
        app.command(labRun,BN_CLICKED);
        app.task.wait();MSG live{};
        assert(PeekMessageW(&live,h,WM_APP+52,WM_APP+52,PM_REMOVE));
        DispatchMessageW(&live);
        assert(app.measurements.back().n==app.list.count() && app.config.live);
        app.command(labReset,BN_CLICKED);
        assert(app.measurements.empty());
        app.command(labRun,BN_CLICKED);app.command(labRun,BN_CLICKED);
        app.task.wait();MSG done{};
        assert(PeekMessageW(&done,h,WM_APP+52,WM_APP+52,PM_REMOVE));DispatchMessageW(&done);
        assert(app.measurements.empty());
        app.setPage(reports);
        assert(GetWindowLongW(table,GWL_STYLE)&WS_VISIBLE);
        SelectObject(dc,old);DeleteObject(bm);DeleteDC(dc);
        SetWindowPos(h,nullptr,0,0,app.scale.pixels(800),app.scale.pixels(640),SWP_NOMOVE|SWP_NOZORDER);
        app.scrollRack(1);assert(app.rack().first>0);
        app.chooseBasket(app.rack().first);
        assert(app.currentBasket()==app.rack().first);
    }
};
} int main(){
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    const INITCOMMONCONTROLSEX controls={sizeof(controls),ICC_LISTVIEW_CLASSES|ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    wchar_t path[MAX_PATH]={};
    GetModuleFileNameW(nullptr,path,MAX_PATH);
    assert(std::wstring(path).find(L"\\build\\check\\")!=std::wstring::npos);
    std::wstring folder=std::wstring(path).substr(0,std::wstring(path).find_last_of(L"\\")+1);
    if(GetFileAttributesW((folder+L"inventory-admin.bin").c_str())!=INVALID_FILE_ATTRIBUTES)stage=1;
    Dashboard app;
    HWND h=app.create(GetModuleHandleW(nullptr),SW_HIDE);
    assert(h && GetMenu(h));
    ShelfTest::run(app,h);
    SendMessageW(h,WM_COMMAND,products,0);
    HWND table=GetDlgItem(h,inventoryTable);
    assert(!app.animationTimer());
    assert(ListView_GetItemCount(table)>0 && IsWindowEnabled(GetDlgItem(h,writeOffItem)));
    UINT_PTR timer=SetTimer(nullptr,0,120,clickDialog);
    SendMessageW(h,WM_COMMAND,writeOffItem,0);
    assert(stage==2);
    NMITEMACTIVATE click={};click.hdr.hwndFrom=table;click.hdr.code=NM_CLICK;click.iItem=0;
    SendMessageW(h,WM_NOTIFY,0,(LPARAM)&click);
    MSG msg;
    assert(PeekMessageW(&msg,h,WM_APP+37,WM_APP+37,PM_REMOVE));
    DispatchMessageW(&msg);
    assert(stage==3);
    SendMessageW(h,WM_COMMAND,editItem,0);
    assert(stage==4);
    KillTimer(nullptr,timer);
    DestroyWindow(h);
    std::cout<<"Window checks passed\n";
}
