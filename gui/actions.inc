    bool admin=false;
    int pending=-1;
    int minQty=0,maxQty=MAX_STOCK;
    long long minPrice=0,maxPrice=MAX_PRICE_FEN;
    std::vector<ProductList> undo,redo;
    void info(const std::wstring& msg){MessageBoxW(window,msg.c_str(),L"库存管理",MB_OK);}
    void menus(){
        HMENU bar=CreateMenu(),stock=CreatePopupMenu(),analysis=CreatePopupMenu(),account=CreatePopupMenu();
        auto add=[](HMENU menu,int id,const wchar_t* name){AppendMenuW(menu,MF_STRING,id,name);};
        add(stock,501,L"组合筛选…"); add(stock,502,L"清除筛选");
        add(stock,503,L"盘点选中商品…"); add(stock,504,L"移至回收站");
        add(stock,505,L"回收站与恢复…"); add(stock,506,L"撤销资料修改");add(stock,507,L"重做资料修改");
        add(stock,508,L"从 Excel 导入…");add(stock,509,L"导出 Excel…");
        add(analysis,510,L"智能补货建议");add(analysis,511,L"到期日与临期预警");
        add(analysis,512,L"选中商品库存趋势");add(analysis,513,L"算法性能实验中心");
        add(account,514,L"管理员登录 / 首次设置");add(account,515,L"切换为只读访客");
        add(analysis,516,L"商品图标授权…");
        AppendMenuW(bar,MF_POPUP,(UINT_PTR)stock,L"库存工具");
        AppendMenuW(bar,MF_POPUP,(UINT_PTR)analysis,L"分析与预警");
        AppendMenuW(bar,MF_POPUP,(UINT_PTR)account,L"账户");
        SetMenu(window,bar);
    }
    bool authorized(){
        if(!admin) admin=authenticate(window);
        if(!admin) info(L"未登录，当前为只读访客。");
        else SetWindowTextW(window,L"超市商品库存管理系统 · 管理员");
        return admin;
    }
    void resetSteps(){undo.clear();redo.clear();}
    void remember(ProductList previous){
        if(undo.size()>=8) undo.erase(undo.begin());
        undo.push_back(std::move(previous));redo.clear();
    }
    void excel(bool exporting){
        wchar_t path[32768]={};
        OPENFILENAMEW of={}; of.lStructSize=sizeof(of);of.hwndOwner=window;
        of.lpstrFile=path;of.nMaxFile=32768;of.lpstrFilter=L"Excel (*.xlsx)\0*.xlsx\0\0";
        of.lpstrDefExt=L"xlsx";of.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(exporting?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
        if(!(exporting?GetSaveFileNameW(&of):GetOpenFileNameW(&of)))return;
        if(!exporting && !confirmDiscard(L"导入 Excel"))return;
        wchar_t dir[MAX_PATH],tmp[MAX_PATH];
        DWORD length=GetTempPathW(MAX_PATH,dir);
        if(!length||length>=MAX_PATH||!GetTempFileNameW(dir,L"inv",0,tmp))return info(L"无法创建临时文件");
        wchar_t interpreter[32768]={};
        DWORD len=GetEnvironmentVariableW(L"INVENTORY_PYTHON",interpreter,32768);
        std::wstring python=(len>0 && len<32768 && interpreter[1]==L':' &&
            (interpreter[2]==L'\\'||interpreter[2]==L'/'))?interpreter:PYTHON_EXE;
        std::wstring cmd=L"\""+python+L"\" -P excel_bridge.py "+(exporting?L"export":L"import")+L" \""+tmp+L"\" \""+path+L"\"";
        STARTUPINFOW si={};si.cb=sizeof(si);PROCESS_INFORMATION pi={};
        DWORD code=1;
        if((!exporting||saveToFile(list,utf8(tmp))==Status::Ok) &&
            CreateProcessW(python.c_str(),&cmd[0],nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)){
            WaitForSingleObject(pi.hProcess,INFINITE);GetExitCodeProcess(pi.hProcess,&code);
            CloseHandle(pi.hProcess);CloseHandle(pi.hThread);
        }
        if(!code && !exporting){
            ProductList incoming;
            if(loadFromFile(incoming,utf8(tmp))!=Status::Ok) code=1;
            else{
                resetSteps();
                list=std::move(incoming);
                lossRequests.clear();
                movements.clear();
                dirty=true;
                inventoryReady=false;
                historyReady=false;
                source=L"Excel 导入";refreshData();
            }
        }
        DeleteFileW(tmp);
        info(code?L"转换失败。请使用本程序导出的表头，检查数据、文件占用及 Python 依赖。":
            exporting?L"已导出 Excel，包含回收站。":L"导入成功，旧库存流水已清空。请先保存为库存文本再进行出入库。");
    }
    void action(int id){
        pending=-1;
        if(id==514){authorized();return;}
        if(id==515){
            if(dirty)return info(L"请先保存商品资料。");
            admin=false;resetSteps();SetWindowTextW(window,L"超市商品库存管理系统 · 只读访客");return;
        }
        if(id>=503 && id<=509 && !authorized()) return;
        if(id==508||id==509)return excel(id==509);
        if(id==513)return setPage(labPage);
        if(id==501 || id==502){
            if(id==501){
                ToolDialog d(L"组合筛选",L"以空格分隔最低价、最高价（分）、最少库存、最多库存。可叠加名称和类别。",true);
                d.value=std::to_wstring(minPrice)+L" "+std::to_wstring(maxPrice)+L" "+std::to_wstring(minQty)+L" "+std::to_wstring(maxQty);
                if(!d.show(window))return;
                long long a,b;int c,e;std::wstring extra;
                std::wistringstream in(d.value);
                if(!(in>>a>>b>>c>>e)||in>>extra||a<0||b<a||b>MAX_PRICE_FEN||c<0||e<c||e>MAX_STOCK)return info(L"请输入四个有效范围值。");
                minPrice=a;maxPrice=b;minQty=c;maxQty=e;
            }else{
                minPrice=minQty=0;maxPrice=MAX_PRICE_FEN;maxQty=MAX_STOCK;
                SetWindowTextW(controls[searchField],L"");SendMessageW(controls[categoryField],CB_SETCURSEL,0,0);
            }
            setPage(products);refreshTable();notice=id==501?L"已启用价格和库存筛选":L"筛选已清除";InvalidateRect(window,nullptr,FALSE);return;
        }
        if(id==510){
            std::wstring s=L"按库存相对预警线的比例排序，建议补至预警值 + 1（不超过库存上限）。\r\n";
            for(auto& p:list.replenish()) s+=wide(p.id+"  "+p.name)+L"    库存 "+number(p.stock)+L"    预警 "+number(p.warningStock)+L"    建议补 "+number(std::min(MAX_STOCK,p.warningStock+1)-p.stock)+L"\r\n";
            ToolDialog(L"智能补货建议",s).show(window);return;
        }
        if(id==511){
            std::wstring s=L"按到期日排序，未来 7 天内到期标为临期。未设置日期的商品不列出。\r\n";
            auto today=datePlus(0),end=datePlus(7);
            std::multimap<std::wstring,std::wstring> dates;
            for(auto& p:list.items()) if(!p.expiry.empty()) dates.emplace(wide(p.expiry),wide(p.id+"  "+p.name));
            for(auto& entry:dates)s+=entry.first+(entry.first<today?L"   已过期   ":entry.first<=end?L"   临期   ":L"   正常   ")+entry.second+L"\r\n";
            ToolDialog(L"保质期管理",s).show(window);return;
        }
        if(id==506||id==507){
            auto& from=id==506?undo:redo;auto& to=id==506?redo:undo;
            if(from.empty())return info(L"没有可用的操作记录。");
            to.push_back(std::move(list));list=std::move(from.back());from.pop_back();
            dirty=true;refreshData();return;
        }
        if(id==505){
            if(list.trash().empty())return info(L"回收站为空。");
            std::wstring s;
            for(auto& pair:list.trash())s+=wide(pair.first+"   "+pair.second.name)+L"    库存 "+number(pair.second.stock)+L"\r\n";
            ToolDialog(L"回收站",s).show(window);
            ToolDialog d(L"恢复商品",L"请输入要恢复的商品编号，或取消退出。",true);
            if(!d.show(window))return;
            if(list.trash().count(utf8(d.value))){
                ProductList next=list;
                if(!next.restore(utf8(d.value)))return info(L"无法恢复，请检查容量及编号。");
                remember(std::move(list));list=std::move(next);dirty=true;refreshData();return;
            }
            return info(L"回收站中没有此编号。");
        }
        int row=ListView_GetNextItem(table(),-1,LVNI_SELECTED);
        if(!isProductPage()||row<0||row>=int(visible.size()))return info(L"请先在商品表中选中一项。");
        Product p=visible[row];
        if(id==512){
            ToolDialog d(L"库存趋势 · "+wide(p.name),L"时间顺序    库存变动后数量\r\n");
            for(auto& m:movements)if(m.productId==p.id){
                if(d.points.empty())d.points.push_back(m.quantityBefore);
                d.points.push_back(m.quantityAfter);
                d.description+=wide(m.createdAt)+L"    "+number(m.quantityAfter)+L"\r\n";
            }
            if(d.points.empty())return info(L"该商品尚无库存流水。");
            d.show(window);
        }else if(id==504){
            for(auto& r:lossRequests)if(r.productId==p.id&&r.state==LossRequestState::Pending)return info(L"请先处理待审核的报损申请。");
            if(MessageBoxW(window,wide(p.name).c_str(),L"移至回收站？",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
            remember(list);list.removeAt(list.locate(p.id));dirty=true;refreshData();
        }else if(id==503){
            ToolDialog d(L"库存盘点",wide(p.name)+L"  账面库存 "+number(p.stock)+L"。请输入实际数量，差额将记入流水。",true);
            if(!d.show(window))return;
            int n;std::wstring extra;std::wistringstream in(d.value);
            if(!(in>>n)||in>>extra||n<0||n>MAX_STOCK)return info(L"数量无效。");
            if(n==p.stock)return info(L"账实一致。");
            if(persistStockChange(p.id,n>p.stock?MovementKind::StockIn:MovementKind::StockOut,std::abs(n-p.stock),"库存盘点")!=Status::Ok)return info(L"盘点失败，请检查库存和流水文件。");
            dirty=false;resetSteps();refreshData();
        }
    }
