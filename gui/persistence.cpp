#include "persistence.h"

Status persistInventoryState(
    ProductList& products,
    std::vector<LossRequest>& requests,
    std::vector<StockMovement>& movements,
    const std::string& inventoryPath,
    const std::string& historyPath,
    bool saveProducts,
    const std::function<Status()>& operation,
    bool* rollbackSucceeded) {
    if (rollbackSucceeded) *rollbackSucceeded = true;

    const ProductList previousProducts = products;
    const std::vector<LossRequest> previousRequests = requests;
    const std::vector<StockMovement> previousMovements = movements;

    Status status = operation();
    if (status != Status::Ok) return status;

    if (saveProducts) status = saveToFile(products, inventoryPath);
    if (status == Status::Ok)
        status = saveHistory(requests, movements, historyPath);
    if (status == Status::Ok) return Status::Ok;

    bool restored = true;
    if (saveProducts && saveToFile(previousProducts, inventoryPath) != Status::Ok)
        restored = false;
    if (saveHistory(previousRequests, previousMovements, historyPath) != Status::Ok)
        restored = false;

    products = previousProducts;
    requests = previousRequests;
    movements = previousMovements;
    if (rollbackSucceeded) *rollbackSucceeded = restored;
    return status;
}
