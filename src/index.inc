bool validExpiry(const std::string& d) {
    if(d.empty()) return true;
    if(d.size()!=10 || d[4]!='-' || d[7]!='-') return false;
    for(int i=0;i<10;i++) if(i!=4 && i!=7 && (d[i]<'0'||d[i]>'9')) return false;
    int y=std::stoi(d),m=std::stoi(d.substr(5)),day=std::stoi(d.substr(8));
    int days[]={0,31,28,31,30,31,30,31,31,30,31,30,31};
    if(y%4==0 && (y%100!=0 || y%400==0)) days[2]++;
    return y>=1 && m>=1 && m<=12 && day>=1 && day<=days[m];
}

int InventoryManager::locate(const std::string& id) const {
    auto it=ids.find(id);
    return it==ids.end()?-1:it->second;
}
void InventoryManager::index(int i){
    const auto& p=rows[i];
    ids[p.id]=i;
    categories[p.category].insert(i);
    prices.emplace(p.priceFen,i);
    if(p.stock<=p.warningStock) low.insert(i);
}
bool InventoryManager::append(const Product& p){
    if(count()>=MAX_PRODUCTS || locate(p.id)>=0 || !isValidProduct(p) || !validExpiry(p.expiry)) return false;
    if(recycled.count(p.id)) return false;
    rows.push_back(p);
    index(count()-1);
    return true;
}
bool InventoryManager::replace(int i,const Product& p){
    if(i<0 || i>=count() || rows[i].id!=p.id || !isValidProduct(p) || !validExpiry(p.expiry)) return false;
    const auto& old=rows[i];
    prices.erase({old.priceFen,i});
    categories[old.category].erase(i);
    if(categories[old.category].empty()) categories.erase(old.category);
    low.erase(i);
    rows[i]=p;
    index(i);
    return true;
}
bool InventoryManager::archive(const Product& p){
    return locate(p.id)<0 && isValidProduct(p) && validExpiry(p.expiry) && recycled.emplace(p.id,p).second;
}
bool InventoryManager::restore(const std::string& id){
    auto it=recycled.find(id);
    if(it==recycled.end() || count()>=MAX_PRODUCTS)return false;
    Product p=it->second;
    recycled.erase(it);
    return append(p);
}
void InventoryManager::removeAt(int i){
    if(i<0 || i>=count()) return;
    recycled.emplace(rows[i].id,rows[i]);
    rows.erase(rows.begin()+i);
    ids.clear(); categories.clear(); prices.clear(); low.clear();
    for(int j=0;j<count();++j) index(j);
}
std::vector<Product> InventoryManager::range(long long from,long long to,int minimum,int maximum) const {
    std::vector<Product> result;
    for(auto it=prices.lower_bound({from,0});it!=prices.end() && it->first<=to;++it){
        const Product& p=rows[it->second];
        if(p.stock>=minimum && p.stock<=maximum) result.push_back(p);
    }
    return result;
}
std::vector<Product> InventoryManager::category(const std::string& key) const {
    std::vector<Product> result;
    auto it=categories.find(key);
    if(it!=categories.end()) for(int i:it->second) result.push_back(rows[i]);
    return result;
}
std::vector<Product> InventoryManager::alerts() const {
    std::vector<Product> result;
    for(int i:low) result.push_back(rows[i]);
    return result;
}
std::vector<Product> InventoryManager::replenish() const {
    auto less=[this](int i,int j){
        const auto &a=rows[i], &b=rows[j];
        long long diff=1LL*a.stock*(b.warningStock+1)-1LL*b.stock*(a.warningStock+1);
        if(diff) return diff>0;
        int gap=a.warningStock-a.stock-(b.warningStock-b.stock);
        return gap?gap<0:a.id>b.id;
    };
    std::priority_queue<int,std::vector<int>,decltype(less)> q(less);
    for(int i:low) if(rows[i].stock<MAX_STOCK) q.push(i);
    std::vector<Product> result;
    while(!q.empty()){ result.push_back(rows[q.top()]); q.pop(); }
    return result;
}
