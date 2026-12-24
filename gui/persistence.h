#ifndef SUPERMARKET_PERSISTENCE_H
#define SUPERMARKET_PERSISTENCE_H

#include "inventory.h"

#include <functional>
#include <string>
#include <vector>

// Applies an in-memory operation and persists the resulting inventory state.
// When persistence fails, the in-memory state and both files are restored.
// saveProducts controls whether the inventory file participates in the commit.
Status persistInventoryState(
    ProductList& products,
    std::vector<LossRequest>& requests,
    std::vector<StockMovement>& movements,
    const std::string& inventoryPath,
    const std::string& historyPath,
    bool saveProducts,
    const std::function<Status()>& operation,
    bool* rollbackSucceeded = nullptr);

#endif
