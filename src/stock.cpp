#include "inventory.h"

// 第1人：出入库与库存预警。
// 商品查找统一调用 A1，不另建第二份商品表或另一套编号规则。
// 只访问 [0, size)；失败时原表和输出参数均保持原值。

Status stockIn(ProductList& list, const std::string& id, int quantity) {
    if (quantity < 1 || quantity > MAX_STOCK) {
        return Status::InvalidInput;
    }

    int index = -1;
    Status findStatus = findById(list, id, index);
    if (findStatus != Status::Ok) {
        return findStatus;
    }

    // 防止溢出：不能直接做 stock + quantity > MAX_STOCK
    if (list.data[index].stock > MAX_STOCK - quantity) {
        return Status::CapacityExceeded;
    }

    list.data[index].stock += quantity;
    return Status::Ok;
}

Status stockOut(ProductList& list, const std::string& id, int quantity) {
    if (quantity < 1 || quantity > MAX_STOCK) {
        return Status::InvalidInput;
    }

    int index = -1;
    Status findStatus = findById(list, id, index);
    if (findStatus != Status::Ok) {
        return findStatus;
    }

    if (list.data[index].stock < quantity) {
        return Status::InsufficientStock;
    }

    list.data[index].stock -= quantity;
    return Status::Ok;
}

Status findLowStock(const ProductList& list, std::vector<Product>& result) {
    if (list.size < 0 || list.size > MAX_PRODUCTS) {
        return Status::InvalidInput;
    }

    std::vector<Product> temp;

    for (int i = 0; i < list.size; i++) {
        if (list.data[i].stock <= list.data[i].warningStock) {
            temp.push_back(list.data[i]);
        }
    }

    result = temp;
    return Status::Ok;
}
