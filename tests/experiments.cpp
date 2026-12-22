#include "experiments.h"
#include <cassert>
#include <iostream>
int main(){
    std::atomic<bool> stop(false);
    experiments::Options o;
    o.limit=10000;o.repeat=1;
    for(int tab=0;tab<5;tab++){
        o.tab=tab;
        auto r=experiments::run(o,{},stop);
        assert(r.size()==5 && r.back().n==10000);
        for(auto& row:r.back().rows)std::cout<<tab<<" "<<row.micros<<" "<<row.kib<<" "<<row.skipped<<"\n";
        if(tab==1)assert(r.back().rows[0].skipped);
        if(tab==4)assert(r.back().rows[0].kib>0);
    }
    o.live=true;
    ProductList inventory;assert(loadFromFile(inventory,"tests/fixture.tsv")==Status::Ok);
    for(int tab=0;tab<5;tab++){
        o.tab=tab;
        auto r=experiments::run(o,inventory.items(),stop);
        assert(r.back().n==inventory.count());
    }
    o.tab=0;
    for(int h:{0,100}){o.hit=h;experiments::run(o,inventory.items(),stop);}
    stop=true;
    try{experiments::run(o,inventory.items(),stop);assert(false);}catch(experiments::Cancelled&){}
}
