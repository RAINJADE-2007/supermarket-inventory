#include "inventory.h"
#include <cassert>
#include <iostream>
int main(){
    ProductList l;
    assert(loadFromFile(l,"data/sample_products.txt")==Status::Ok && l.count()>0);
    l=ProductList{};
    Product p;p.id="001";p.name="可乐";p.category="饮料";p.stock=14;p.warningStock=10;p.priceFen=300;
    assert(addProduct(l,p)==Status::Ok);
    assert(addProduct(l,p)==Status::DuplicateId);
    assert(stockOut(l,p.id,15)==Status::InsufficientStock && l.items()[0].stock==14);
    assert(stockOut(l,p.id,4)==Status::Ok && l.alerts().size()==1);
    assert(stockIn(l,p.id,2)==Status::Ok && l.alerts().empty());
    assert(validExpiry("2028-02-29")&&!validExpiry("2027-02-29")&&!validExpiry("2024-13-00"));
    p.id="002";p.expiry="2028-02-29";p.stock=0;
    assert(l.append(p));
    assert(l.range(300,300,0,0).size()==1);
    assert(updateProductInfo(l,"001","绿茶","茶",500,15)==Status::Ok);
    assert(l.category("饮料").size()==1 && l.category("茶").size()==1);
    assert(l.range(301,500,0,20).size()==1);
    assert(l.replenish().size()==2 && l.replenish()[0].id=="002");
    std::vector<StockMovement> moves;std::vector<LossRequest> req;
    int id;
    assert(submitLossRequest(l,req,"001",2,"破损",id)==Status::Ok && l.items()[0].stock==12);
    assert(approveLossRequest(l,req,moves,id)==Status::Ok && l.items()[0].stock==10);
    assert(approveLossRequest(l,req,moves,id)!=Status::Ok && moves.size()==1);
    assert(recordStockMovement(l,moves,"001",MovementKind::StockIn,8,"库存盘点")==Status::Ok);
    assert(saveHistory(req,moves,"build/check/history.tsv")==Status::Ok);
    assert(loadHistory(req,moves,"build/check/history.tsv")==Status::Ok && moves.back().reason=="库存盘点");
    l.removeAt(0);
    assert(l.locate("002")==0 && l.category("茶").empty());
    assert(saveToFile(l,"build/check/test.tsv")==Status::Ok);
    ProductList copy;
    assert(loadFromFile(copy,"build/check/test.tsv")==Status::Ok && copy.items()[0].expiry==p.expiry);
    assert(copy.trash().size()==1 && copy.restore("001") && copy.locate("001")==1);
    assert(!copy.restore("001") && copy.items()[1].stock==18);
    assert(generateRandomProducts(copy,1500)==Status::Ok && copy.count()==1502);
    for(int i=0;i<copy.count();i++)assert(copy.locate(copy.items()[i].id)==i);
    std::cout<<"Core checks passed\n";
}
