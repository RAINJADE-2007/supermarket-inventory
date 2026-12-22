    // All positions are device-independent, shared by drawing and hit testing.
    struct ShelfLayout {
        int x,y,w,h,slots,first;
        int right() const {return x+w;}
        int slot(int i) const {return x+w*i/slots;}
    };
    int shelfStart=0, hotBasket=-1;
    std::string selectedCategory;
    std::vector<float> lift;
    struct Contents {
        std::vector<int> items;
        int desired=0;
        float amount=0;
    };
    std::vector<Contents> goods;
    std::map<std::string,std::vector<int>> lastSeen;
    static int iconFor(int kind,const Product& p,int index){
        static const int offsets[]={0,8,16,20,28,35},variants[]={8,8,4,8,7,4};
        static const char* words[]={"可乐","果汁","牛奶","咖啡","茶","啤酒","香槟","米酒","面包","鸡蛋","米饭","法棍","奶酪","牛角","面条","玉米","牛","鸡","排骨","培根","饼干","巧克力","糖","爆米花","甜甜圈","纸杯蛋糕","冰淇淋","蛋糕","洗衣","纸巾","肥皂","海绵","牙刷","扫帚","篮"};
        int base=offsets[kind];
        if(kind<5)for(int i=base;i<base+variants[kind];i++)
            if(p.name.find(words[i])!=std::string::npos)return i;
        return base+index%variants[kind];
    }
    void syncGoods(){
        goods.clear();
        std::map<std::string,int> slot;
        for(const auto& c:shelf){slot[c.category]=int(goods.size());goods.emplace_back();}
        for(auto& p:list.items()){
            auto& group=goods[slot.at(p.category)];
            if(group.desired>=8)continue;
            group.items.push_back(iconFor(basketId(p.category),p,group.desired++));
        }
        bool changed=false;
        for(size_t i=0;i<goods.size();++i){
            auto& g=goods[i];
            auto it=lastSeen.find(shelf[i].category);
            g.amount=it==lastSeen.end()?g.desired:it->second.size();
            if(g.amount!=g.desired)changed=true;
            if(g.amount>g.desired){
                auto old=it->second;
                for(int v:g.items){
                    auto pos=std::find(old.begin(),old.end(),v);
                    if(pos!=old.end())old.erase(pos);
                }
                for(int v:old)if(g.items.size()<size_t(g.amount))g.items.push_back(v);
            }
        }
        if(page==reports && changed)startAnimation();
    }
    bool advanceGoods(float elapsed){
        bool done=true;
        for(size_t i=0;i<goods.size();i++){
            auto& g=goods[i];
            float step=elapsed/145.f;
            if(g.amount<g.desired)g.amount=std::min(float(g.desired),g.amount+step);
            if(g.amount>g.desired)g.amount=std::max(float(g.desired),g.amount-step);
            if(g.amount!=g.desired)done=false;
            else g.items.resize(g.desired);
        }
        return done;
    }
    void rememberShelf(){
        lastSeen.clear();
        for(size_t i=0;i<goods.size();i++){
            auto& g=goods[i];
            lastSeen[shelf[i].category].assign(g.items.begin(),g.items.begin()+g.desired);
        }
    }
    std::vector<CategoryStatistics> shelf;
    int shelfHeight() const {
        return std::max(112,std::min({322,height-395,bodyWidth()/5+105}));
    }
    ShelfLayout rack() const {
        int n=int(shelf.size());
        int capacity=std::max(1,std::min(5,(bodyWidth()-42)/142));
        int slots=std::max(1,std::min(n,capacity));
        int pad=n>slots?38:22;
        return {left()+pad,cardTop(),bodyWidth()-2*pad,shelfHeight(),slots,
                std::max(0,std::min(shelfStart,n-slots))};
    }
    static int basketId(const std::string& key){
        const char* names[]={"饮料","食品","肉类","零食","日用品"};
        for(int i=0;i<5;i++)if(key==names[i])return i;
        return 5;
    }
    int currentBasket() const {
        for(int i=0;i<int(shelf.size());++i)if(shelf[i].category==selectedCategory)return i;
        return -1;
    }
    void revealCategory(){
        const auto r=rack();
        int i=currentBasket();
        shelfStart=i<0?0:std::max(0,std::min(i,std::max(r.first,i-r.slots+1)));
    }
    void rebuildShelf(){
        shelf=categories;
        std::stable_sort(shelf.begin(),shelf.end(),[](const CategoryStatistics& a,const CategoryStatistics& b){
            return basketId(a.category)<basketId(b.category);
        });
        if(currentBasket()<0)selectedCategory=shelf.empty()?"":shelf.front().category;
        syncGoods();
        lift.assign(shelf.size(),0.f);
        hotBasket=-1;
        revealCategory();
    }
    int shelfHit(int x,int y) const {
        auto r=rack();
        if(page!=reports || shelf.empty() || y<r.y || y>=r.y+r.h || x<left() || x>=left()+bodyWidth())return -1;
        if(x<r.x)return r.first>0?-2:-1;
        if(x>=r.right())return r.first+r.slots<int(shelf.size())?-3:-1;
        for(int j=0;j<r.slots;j++)if(x<r.slot(j+1))return r.first+j;
        return -1;
    }
    void scrollRack(int step){
        auto r=rack();
        shelfStart=std::max(0,std::min(int(shelf.size())-r.slots,r.first+step));
        hotBasket=-1;
        InvalidateRect(window,nullptr,FALSE);
        startAnimation();
    }
    void chooseBasket(int hit){
        if(hit==-2 || hit==-3){scrollRack(hit==-2?-1:1);return;}
        if(hit<0 || hit>=int(shelf.size()))return;
        selectedCategory=shelf[hit].category;
        hotBasket=hit;startAnimation();refreshTable();
    }
    void drawShelf(){
        auto r=rack();
        panel(area(left(),r.y,bodyWidth(),r.h),false);
        if(shelf.empty()){
            surface.text(area(left(),r.y,bodyWidth(),r.h),L"暂无商品分类",Lettering::Body,muted,DWRITE_TEXT_ALIGNMENT_CENTER);
            return;
        }
        const int base=r.y+r.h-52;
        for(int x:{r.x-9,r.right()+1}){
            surface.box(area(x,r.y+12,8,r.h-24),RGB(188,194,199));
            surface.outline(area(x,r.y+12,8,r.h-24),muted,0);
            for(int y=r.y+19;y<base;y+=18)surface.box(area(x+2,y,4,7),ink);
        }
        RECT beam=area(r.x-13,base,r.w+26,34);
        surface.box(area(r.x-9,base+5,r.w+18,34),ink,0,.13f);
        surface.box(beam,RGB(208,212,216));
        surface.box(area(r.x-13,base,r.w+26,4),tableStripe);
        surface.box(area(r.x-13,base+30,r.w+26,4),RGB(163,170,177));
        surface.outline(beam,ink,0);
        for(int x:{r.x-6,r.right()+6})surface.box(area(x-2,base+15,5,5),muted,2);
        for(int j=0;j<r.slots;++j){
            int i=r.first+j;
            const auto& c=shelf[i];
            int x=r.slot(j),w=r.slot(j+1)-x,cx=x+w/2;
            const bool active=c.category==selectedCategory;
            float motion=lift[i];
            int size=std::min(w-6,r.h-78);
            float rise=(active?6.f:0.f)+motion*9.f;
            surface.box(area(cx-size*3/8,base-7,size*3/4,7),ink,4,.16f+motion*.09f);
            surface.basket(area(cx-size/2,base-6-size,size,size),goods[i].items,active?1.f:motion,rise,goods[i].amount);
            int labelW=std::min(w-6,158);
            auto label=area(cx-labelW/2,base+2,labelW,30);
            surface.box(label,active||hotBasket==i?accent:panelBase,2);
            surface.outline(label,ink,2);
            surface.text(area(label.left+3,base+2,labelW-6,30),wide(c.category)+L"  "+number(c.totals.productKinds)+L"种",
                         Lettering::Body,ink,DWRITE_TEXT_ALIGNMENT_CENTER);
            if(active)for(int k=0;k<8;++k)surface.box(area(cx-8+k,base+37+k,16-2*k,1),ink);
        }
        if(r.first>0)surface.text(area(left(),r.y,26,r.h),L"‹",Lettering::PageTitle,ink,DWRITE_TEXT_ALIGNMENT_CENTER);
        if(r.first+r.slots<int(shelf.size()))surface.text(area(r.right()+12,r.y,26,r.h),L"›",Lettering::PageTitle,ink,DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    std::wstring shelfTotals() const {
        int i=currentBasket();
        if(i<0)return L"";
        const auto& t=shelf[i].totals;
        return L"库存总量 "+number(t.totalStock)+L" 件     库存金额 "+money(t.totalValueFen);
    }
