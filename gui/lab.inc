    int experimentTab=0,hoverSample=-1,chosenSample=-1;
    experiments::Result measurements;
    experiments::Options config;
    std::future<experiments::Result> task;
    std::atomic<bool> cancelLab{false};
    std::wstring labStatus=L"选择参数后运行实验";
    static std::wstring decimal(double x){
        wchar_t buf[64];swprintf(buf,64,x>0&&x<.01?L"%.4f":L"%.2f",x);return buf;
    }
    std::array<std::vector<std::wstring>,4> options;
    std::array<int,4> choices{};
    int comboValue(int id)const{return choices[id-labSource];}
    void labelOptions(){
        for(int i=0;i<4;i++){
            auto label=(i==3&&experimentTab!=0?std::wstring(L"—"):options[i][choices[i]])+L"  ▾";
            SetWindowTextW(controls[labSource+i],label.c_str());
        }
    }
    void chooseOption(int id){
        const auto& labels=options[id-labSource];
        HMENU menu=CreatePopupMenu();
        for(int i=0;i<int(labels.size());i++)
            AppendMenuW(menu,MF_STRING|(i==comboValue(id)?MF_CHECKED:0),i+1,labels[i].c_str());
        RECT b;GetWindowRect(controls[id],&b);
        int selected=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_LEFTALIGN|TPM_NONOTIFY,b.left,b.bottom,0,window,nullptr);
        DestroyMenu(menu);
        if(selected && selected-1!=comboValue(id)){
            choices[id-labSource]=selected-1;clearLab();
        }
    }
    void initLab(){
        controls[labPage]=child(window,L"BUTTON",L"算法实验",labPage,BS_OWNERDRAW|WS_TABSTOP);
        const wchar_t* titles[]={L"查找算法",L"排序算法",L"分类统计",L"补货推荐",L"内存占用",L"重置",L"运行实验"};
        for(int id=labFirst;id<=labRun;id++)
            controls[id]=child(window,L"BUTTON",titles[id-labFirst],id,BS_OWNERDRAW|WS_TABSTOP);
        auto combo=[&](int id,std::initializer_list<const wchar_t*> labels){
            controls[id]=child(window,L"BUTTON",L"",id,BS_OWNERDRAW|WS_TABSTOP);
            options[id-labSource].assign(labels.begin(),labels.end());
        };
        combo(labSource,{L"模拟商品",L"当前库存"});
        combo(labSize,{L"100",L"500",L"1,000",L"5,000",L"10,000",L"50,000",L"90,000"});
        combo(labRepeat,{L"1",L"3",L"5",L"10",L"20"});
        combo(labHits,{L"0%",L"50%",L"80%",L"100%"});
        resetLab();
    }
    void resetLab(){
        choices={{0,4,1,2}};
        clearLab();
    }
    void clearLab(){
        measurements.clear();hoverSample=chosenSample=-1;
        labStatus=L"选择参数后运行实验";
        EnableWindow(controls[labHits],experimentTab==0);
        labelOptions();
        InvalidateRect(window,nullptr,FALSE);
    }
    void busyLab(bool running){
        for(int id=labFirst;id<=labHits;id++)if(id!=labRun)
            EnableWindow(controls[id],!running && (id!=labHits||experimentTab==0));
        SetWindowTextW(controls[labRun],running?L"取消实验":L"运行实验");
    }
    void labCommand(int id,int code){
        if(code!=BN_CLICKED)return;
        if(task.valid()){
            if(id==labRun){cancelLab=true;labStatus=L"正在停止…";InvalidateRect(window,nullptr,FALSE);}
            return;
        }
        if(id<=labFirst+4){experimentTab=id-labFirst;clearLab();RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_NOERASE);return;}
        if(id==labReset){resetLab();return;}
        if(id!=labRun){chooseOption(id);return;}
        static const int limits[]={100,500,1000,5000,10000,50000,90000},repeats[]={1,3,5,10,20},hits[]={0,50,80,100};
        config.tab=experimentTab;config.live=comboValue(labSource)==1;
        config.limit=limits[comboValue(labSize)];config.repeat=repeats[comboValue(labRepeat)];config.hit=hits[comboValue(labHits)];
        clearLab();
        if(config.live&&!list.count()){labStatus=L"当前库存为空，请改用模拟商品";return;}
        cancelLab=false;busyLab(true);
        labStatus=L"实验运行中，可切换页面";
        try{
            std::vector<Product> snapshot;
            if(config.live)snapshot=list.items();
            auto run=[this](experiments::Options opts,std::vector<Product> items){
                try{
                    auto result=experiments::run(opts,std::move(items),cancelLab);
                    PostMessageW(window,WM_APP+52,0,0);return result;
                }catch(...){PostMessageW(window,WM_APP+52,0,0);throw;}
            };
            task=std::async(std::launch::async,run,config,std::move(snapshot));
        }catch(...){busyLab(false);labStatus=L"无法启动实验，请降低数据规模";}
    }
    void finishLab(){
        if(!task.valid())return;
        try{
            auto completed=task.get();
            if(cancelLab)throw experiments::Cancelled{};
            measurements=std::move(completed);chosenSample=int(measurements.size())-1;
            labStatus=std::wstring(config.live?L"库存快照":L"模拟商品")+L" · "+number(config.repeat)+L" 轮";
        }catch(experiments::Cancelled&){labStatus=L"实验已取消";}
        catch(...){labStatus=L"实验失败，未采用本次结果";}
        busyLab(false);
        if(page==labPage)InvalidateRect(window,nullptr,FALSE);
    }
    int labCell()const{return bodyWidth()/4;}
    int labLabel()const{return bodyWidth()<700?32:66;}
    int labRow()const{return std::max(17,std::min(30,(height-333)/6));}
    int labSplit()const{return height-45-36-labRow()*(experimentTab==1?6:4);}
    bool legend()const{return bodyWidth()>785 && labSplit()>408;}
    RECT plotArea()const{return area(left()+68,209,bodyWidth()-(legend()?235:98),std::max(33,labSplit()-251));}
    int sampleX(int i)const{
        auto p=plotArea();
        return measurements.size()<=1?(p.left+p.right)/2:p.left+int(i*(p.right-p.left)/(measurements.size()-1));
    }
    void labMouse(int x,int y,bool click){
        auto p=plotArea();int nearest=-1;
        if(x>=p.left-12 && x<=p.right+12 && y>=p.top && y<=p.bottom+19){
            for(int i=0;i<int(measurements.size());i++)if(nearest<0||std::abs(x-sampleX(i))<std::abs(x-sampleX(nearest)))nearest=i;
        }
        if(nearest>=0){
            SetCursor(LoadCursorW(nullptr,IDC_HAND));
            if(click)chosenSample=nearest;
            if(!trackingPointer){TRACKMOUSEEVENT m={sizeof(m),TME_LEAVE,window,0};trackingPointer=TrackMouseEvent(&m)!=FALSE;}
        }
        if(hoverSample!=nearest||click){hoverSample=nearest;InvalidateRect(window,nullptr,FALSE);}
    }
    void drawLab(){
        const int x=left(),w=bodyWidth(),split=labSplit(),rh=labRow();
        const auto center=DWRITE_TEXT_ALIGNMENT_CENTER,right=DWRITE_TEXT_ALIGNMENT_TRAILING;
        surface.text(area(x,10,w-245,46),L"算法性能实验中心",w<650?Lettering::Heading:Lettering::PageTitle,ink);
        const wchar_t* full[]={L"数据来源",L"规模上限",L"重复次数",L"命中率"};
        const wchar_t* shortNames[]={L"来源",L"上限",L"轮次",L"命中"};
        for(int i=0;i<4;i++)surface.text(area(x+i*labCell(),115,labLabel(),30),w<700?shortNames[i]:full[i],Lettering::Small,ink);
        panel(area(x,155,w,split-165),false);
        const wchar_t* titles[]={L"商品编号查找",L"按库存排序",L"按类别统计种数",L"低库存商品优先级排序",L"索引容器峰值分配"};
        const wchar_t* units[]={L"μs / 次",L"μs / 轮",L"μs / 轮",L"μs / 轮",L"KiB"};
        surface.text(area(x+14,159,w-210,28),std::wstring(titles[experimentTab])+L"  ·  "+units[experimentTab],Lettering::Heading,ink);
        surface.text(area(x+w-206,159,192,28),labStatus,Lettering::Small,muted,right);
        panel(area(x,split,w,height-split-39),false);
        const wchar_t* hints[]={L"每轮 200 次查询，构建索引单独计时。",L"超过 5,000 种时跳过冒泡和插入排序。",L"k 为类别数，各算法使用同一组商品。",L"m 为待补货种数，按相同规则生成完整清单。",L"统计索引容器申请的峰值字节，不含商品原始数据和调用栈。"};
        surface.text(area(x,height-34,w,28),hints[experimentTab],Lettering::Small,muted);
        if(measurements.empty()){
            surface.text(area(x,191,w,split-205),task.valid()?L"计算中…":L"点击「运行实验」生成曲线",Lettering::Body,muted,center);
            surface.text(area(x+14,split+5,w-28,26),L"实验明细",Lettering::Heading,ink);
            surface.text(area(x,split+35,w,height-split-82),L"运行后悬停查看数值，点击选择商品规模",Lettering::Body,muted,center);
            return;
        }
        auto p=plotArea();
        int selected=hoverSample>=0?hoverSample:chosenSample;
        const auto& sample=measurements[selected];
        const COLORREF palette[]={RGB(215,148,0),ink,RGB(42,103,158),RGB(153,59,83),RGB(22,122,97)};
        auto value=[&](const experiments::Metric& m){return experimentTab==4?m.kib:m.micros;};
        double minimum=1e12,maximum=.001;
        int count=int(sample.rows.size());
        if(legend()){
            int lx=p.right+35;
            surface.outline(area(lx,206,121,count*27+14),border,0);
            for(int i=0;i<count;i++){
                int y=226+i*27;
                surface.line(lx+8,y,lx+36,y,palette[i],2);
                surface.box(area(lx+18,y-4,8,8),palette[i],i%2?0:4);
                surface.text(area(lx+43,y-12,74,24),sample.rows[i].name,Lettering::Small,ink);
            }
        }
        for(auto& s:measurements)for(auto& m:s.rows)if(!m.skipped){
            maximum=std::max(maximum,value(m));minimum=std::min(minimum,std::max(.001,value(m)));
        }
        int hi=int(std::ceil(std::log10(maximum))),lo=std::min(hi-1,int(std::floor(std::log10(minimum))));
        auto py=[&](double v){return int(p.bottom-((std::log10(std::max(.001,v))-lo)/(hi-lo))*(p.bottom-p.top));};
        for(int j=lo;j<=hi;j++){
            auto tick=std::pow(10.,j);int y=py(tick);
            surface.line(p.left,y,p.right,y,chartTrack,1);
            if(j==lo||j==hi||(p.bottom-p.top)/(hi-lo)>=16)
                surface.text(area(x+1,y-10,58,20),j>=0?number((long long)tick):decimal(tick),Lettering::Small,muted,right);
        }
        for(int i=0;i<int(measurements.size());i++){
            int sx=sampleX(i);
            if(i==selected)surface.line(sx,p.top,sx,p.bottom,RGB(141,151,158),1);
            if(measurements.size()<2||sampleX(1)-sampleX(0)>51||i==selected||i%2==0)
                surface.text(area(sx-30,p.bottom+1,60,21),number(measurements[i].n),Lettering::Small,ink,center);
        }
        for(int j=0;j<count;j++){
            int prev=-1;
            for(int i=0;i<int(measurements.size());i++){
                auto& m=measurements[i].rows[j];if(m.skipped)continue;
                int sx=sampleX(i),sy=py(value(m));
                if(prev>=0)surface.line(sampleX(prev),py(value(measurements[prev].rows[j])),sx,sy,palette[j],2);
                int radius=i==selected?5:3;
                surface.box(area(sx-radius,sy-radius,2*radius,2*radius),palette[j],j%2?0:radius);
                prev=i;
            }
        }
        surface.text(area(x+12,split+4,w-24,26),L"实验明细  ·  "+number(sample.n)+L" 种商品",Lettering::Heading,ink);
        surface.text(area(x+w-170,split+4,155,26),L"商品种数 · 对数纵轴",Lettering::Small,muted,right);
        const wchar_t* header[]={L"算法",experimentTab==4?L"构建 (μs)":L"耗时 (μs)",L"建索引 (ms)",L"峰值 (KiB)",experimentTab==4?L"空间复杂度":L"平均复杂度"};
        for(int i=-1;i<count;i++){
            int y=split+34+(i+1)*rh;
            if(i<0||i%2)surface.box(area(x+1,y,w-2,rh),i<0?chartTrack:tableStripe);
            for(int k=0;k<5;k++){
                std::wstring label=header[k];
                if(i>=0){
                    auto& m=sample.rows[i];
                    if(k==0)surface.box(area(x+8,y+rh/2-4,8,8),palette[i],i%2?0:4);
                    label=k==0?m.name:k==4?m.complexity:m.skipped?L"跳过":k==1?decimal(m.micros):
                        k==2?(experimentTab==0?decimal(m.buildMs):L"—"):decimal(m.kib);
                }
                surface.text(area(x+k*w/5+(k==0?14:0),y,w/5-(k==0?14:0),rh),label,Lettering::Small,ink,center);
            }
        }
        if(hoverSample>=0 && split>199+count*21){
            int sx=sampleX(selected),tw=177,th=27+count*21;
            int tx=sx+tw+12>p.right?sx-tw-9:sx+9,ty=std::max(158,int((p.top+p.bottom-th)/2));
            auto tip=area(tx,ty,tw,th);
            surface.box(tip,panelBase);surface.outline(tip,ink,0);
            surface.text(area(tx+9,ty,tw-18,25),number(sample.n)+L" 种商品",Lettering::Body,ink);
            for(int j=0;j<count;j++){
                auto& m=sample.rows[j];int y=ty+23+j*21;
                surface.text(area(tx+8,y,80,21),m.name,Lettering::Small,palette[j]);
                surface.text(area(tx+85,y,tw-92,21),m.skipped?L"跳过":decimal(value(m))+(experimentTab==4?L" KiB":L" μs"),Lettering::Small,ink,right);
            }
        }
    }
