#pragma once
#include "inventory.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <future>
#include <numeric>
#include <random>
#include <stdexcept>

namespace experiments {
struct Options {
    int tab=0, limit=10000, repeat=3, hit=80;
    bool live=false;
};
struct Metric {
    std::wstring name,complexity;
    double micros=0,buildMs=0,kib=0;
    bool skipped=false;
    Metric(std::wstring n,std::wstring c):name(n),complexity(c){}
};
struct Sample {int n;std::vector<Metric> rows;};
using Result=std::vector<Sample>;
using Clock=std::chrono::steady_clock;
inline double us(Clock::time_point start){
    return std::chrono::duration<double,std::micro>(Clock::now()-start).count();
}

// Count only allocations requested by the index container, including nodes and buckets.
struct Bytes {size_t live=0,peak=0;};
template<class T> struct Meter {
    using value_type=T;
    Bytes* stats;
    explicit Meter(Bytes& b):stats(&b){}
    template<class U> Meter(const Meter<U>& o):stats(o.stats){}
    T* allocate(size_t n){
        T* p=std::allocator<T>().allocate(n);
        stats->live+=n*sizeof(T);stats->peak=std::max(stats->peak,stats->live);return p;
    }
    void deallocate(T* p,size_t n){stats->live-=n*sizeof(T);std::allocator<T>().deallocate(p,n);}
    template<class U> bool operator==(const Meter<U>& b)const{return stats==b.stats;}
    template<class U> bool operator!=(const Meter<U>& b)const{return !(*this==b);}
};
using Key=const std::string*;
struct Hash {size_t operator()(Key k) const{return std::hash<std::string>()(*k);}};
struct Equal {bool operator()(Key a,Key b)const{return *a==*b;}};
struct Less {bool operator()(Key a,Key b)const{return *a<*b;}};
using Pair=std::pair<const Key,int>;
using HashIndex=std::unordered_map<Key,int,Hash,Equal,Meter<Pair>>;
using Tree=std::map<Key,int,Less,Meter<Pair>>;
using Seq=std::vector<int,Meter<int>>;

inline void quick(std::vector<int>& a,int lo,int hi){
    while(lo<hi){
        int i=lo,j=hi,p=a[(lo+hi)/2];
        while(i<=j){
            while(a[i]<p)++i;
            while(a[j]>p)--j;
            if(i<=j)std::swap(a[i++],a[j--]);
        }
        if(j-lo<hi-i){quick(a,lo,j);lo=i;}else{quick(a,i,hi);hi=j;}
    }
}
inline void mergeSort(std::vector<int>& a,std::vector<int>& tmp,int lo,int hi){
    if(hi-lo<2)return;
    int mid=(lo+hi)/2;
    mergeSort(a,tmp,lo,mid);mergeSort(a,tmp,mid,hi);
    std::merge(a.begin()+lo,a.begin()+mid,a.begin()+mid,a.begin()+hi,tmp.begin()+lo);
    std::copy(tmp.begin()+lo,tmp.begin()+hi,a.begin()+lo);
}
struct Cancelled{};
inline void check(const std::atomic<bool>& stop){if(stop.load())throw Cancelled{};}
inline void verify(bool ok){if(!ok)throw std::runtime_error("result mismatch");}

inline Result run(Options o,std::vector<Product> data,const std::atomic<bool>& stop){
    std::mt19937 rng(20261222);
    if(!o.live){
        data.clear();data.reserve(o.limit);
        for(int i=0;i<o.limit;i++){
            Product p;p.id="SKU-"+std::to_string(100000+i);p.category="C"+std::to_string(i%32);
            p.stock=rng()%500;p.warningStock=100;p.priceFen=rng()%100000;
            data.push_back(p);
        }
    }
    int maxN=std::min(o.limit,int(data.size()));
    if(maxN<=0 || o.repeat<1)return {};
    std::shuffle(data.begin(),data.end(),rng);
    std::vector<int> sizes;
    for(int n:{1,5,10,20,50,100,500,1000,5000,10000,50000})
        if(n<maxN && (maxN<100 || n>=100))sizes.push_back(n);
    sizes.push_back(maxN);
    Result results;
    for(int n:sizes){
        check(stop);
        Sample sample{n,{}};
        auto& rows=sample.rows;
        if(o.tab==0)rows={{L"顺序查找",L"O(n)"},{L"二分查找",L"O(log n)"},{L"哈希查找",L"O(1)"}};
        if(o.tab==1)rows={{L"冒泡排序",L"O(n²)"},{L"插入排序",L"O(n²)"},{L"快速排序",L"O(n log n)"},{L"归并排序",L"O(n log n)"},{L"STL 排序",L"O(n log n)"}};
        if(o.tab==2)rows={{L"顺序分组",L"O(nk)"},{L"有序映射",L"O(n log k)"},{L"哈希映射",L"O(n)"}};
        if(o.tab==3)rows={{L"全量排序",L"O(m log m)"},{L"优先队列",L"O(m log m)"}};
        if(o.tab==4)rows={{L"顺序索引",L"O(n)"},{L"有序树索引",L"O(n)"},{L"哈希索引",L"O(n)"}};
        std::vector<int> base,expected;
        std::vector<std::string> queries;
        std::map<std::string,int> groups;
        if(o.tab==0){
            for(int i=0;i<200;i++){
                int k=i%100<o.hit?int(rng()%n):-1;
                expected.push_back(k);
                queries.push_back(k<0?std::string(1,'\0')+std::to_string(i):data[k].id);
            }
        }
        for(int i=0;i<n;++i){
            if(o.tab==1)base.push_back(data[i].stock);
            if(o.tab==2)groups[data[i].category]++;
            if(o.tab==3 && data[i].stock<=data[i].warningStock && data[i].stock<MAX_STOCK)base.push_back(i);
        }
        auto priority=[&](int i,int j){
            const auto &a=data[i],&b=data[j];
            long long d=1LL*a.stock*(b.warningStock+1)-1LL*b.stock*(a.warningStock+1);
            if(d)return d<0;
            int gap=a.warningStock-a.stock-b.warningStock+b.stock;
            return gap?gap>0:a.id<b.id;
        };
        if(o.tab==1){expected=base;std::sort(expected.begin(),expected.end());}
        if(o.tab==3){expected=base;std::sort(expected.begin(),expected.end(),priority);}
        for(int mode=0;mode<int(rows.size());mode++){
            auto& row=rows[mode];
            if(o.tab==1&&mode<2&&n>5000){row.skipped=true;continue;}
            for(int rep=0;rep<o.repeat;rep++){
                check(stop);
                Bytes bytes;
                Seq seq{Meter<int>(bytes)};
                Tree tree{Less(),Meter<Pair>(bytes)};
                HashIndex hash(0,Hash(),Equal(),Meter<Pair>(bytes));
                if(o.tab==0 || o.tab==4){
                    auto begin=Clock::now();
                    if((o.tab==0&&mode==1)||(o.tab==4&&mode==0)){
                        seq.resize(n);std::iota(seq.begin(),seq.end(),0);
                        if(o.tab==0)std::sort(seq.begin(),seq.end(),[&](int i,int j){return data[i].id<data[j].id;});
                    }else if(mode==2){
                        hash.reserve(n);
                        for(int i=0;i<n;i++)hash.emplace(&data[i].id,i);
                    }else if(o.tab==4){
                        for(int i=0;i<n;i++)tree.emplace(&data[i].id,i);
                    }
                    double construction=us(begin);
                    if(o.tab==4){
                        verify(seq.size()+tree.size()+hash.size()==size_t(n));
                        row.micros+=construction;
                    }else{
                        if(mode)row.buildMs+=construction/1000;
                        std::vector<int> found(queries.size(),-1);
                        begin=Clock::now();
                        for(size_t j=0;j<queries.size();++j){
                            const auto& key=queries[j];
                            if(mode==0){
                                for(int i=0;i<n;++i)if(data[i].id==key){found[j]=i;break;}
                            }else if(mode==1){
                                auto it=std::lower_bound(seq.begin(),seq.end(),key,[&](int i,const std::string& s){return data[i].id<s;});
                                if(it!=seq.end()&&data[*it].id==key)found[j]=*it;
                            }else{
                                auto it=hash.find(&key);if(it!=hash.end())found[j]=it->second;
                            }
                        }
                        row.micros+=us(begin)/queries.size();verify(found==expected);
                    }
                }else if(o.tab==1){
                    auto a=base;
                    std::vector<int> tmp;
                    auto begin=Clock::now();
                    if(mode==0){
                        for(int end=n-1;end>0;--end){
                            bool moved=false;
                            for(int i=0;i<end;++i)if(a[i]>a[i+1]){std::swap(a[i],a[i+1]);moved=true;}
                            if(!moved)break;
                        }
                    }else if(mode==1){
                        for(int i=1;i<n;i++){
                            int x=a[i],j=i;
                            while(j>0&&a[j-1]>x){a[j]=a[j-1];--j;}
                            a[j]=x;
                        }
                    }else if(mode==2)quick(a,0,n-1);
                    else if(mode==3){tmp.resize(n);mergeSort(a,tmp,0,n);}
                    else std::sort(a.begin(),a.end());
                    row.micros+=us(begin);verify(a==expected);
                    bytes.peak=tmp.capacity()*sizeof(int);
                }else if(o.tab==2){
                    std::vector<std::pair<Key,int>,Meter<std::pair<Key,int>>> linear{Meter<std::pair<Key,int>>(bytes)};
                    auto begin=Clock::now();
                    for(int i=0;i<n;i++){
                        if(i%256==0)check(stop);
                        auto key=&data[i].category;
                        if(mode==0){
                            auto it=std::find_if(linear.begin(),linear.end(),[&](const std::pair<Key,int>& e){return *e.first==*key;});
                            if(it==linear.end())linear.emplace_back(key,1);else ++it->second;
                        }else if(mode==1)tree[key]++;
                        else hash[key]++;
                    }
                    row.micros+=us(begin);
                    std::map<std::string,int> actual;
                    for(auto& x:linear)actual[*x.first]=x.second;
                    for(auto& x:tree)actual[*x.first]=x.second;
                    for(auto& x:hash)actual[*x.first]=x.second;
                    verify(actual==groups);
                }else{
                    std::vector<int> output;output.reserve(base.size());
                    auto later=[&](int i,int j){return priority(j,i);};
                    auto begin=Clock::now();
                    if(!mode){
                        output=base;std::sort(output.begin(),output.end(),priority);
                    }else{
                        std::priority_queue<int,Seq,decltype(later)> queue(later,std::move(seq));
                        for(int i:base)queue.push(i);
                        while(!queue.empty()){output.push_back(queue.top());queue.pop();}
                    }
                    row.micros+=us(begin);verify(output==expected);
                }
                row.kib+=bytes.peak/1024.;
            }
            row.micros/=o.repeat;row.buildMs/=o.repeat;row.kib/=o.repeat;
        }
        results.push_back(std::move(sample));
    }
    return results;
}
}
