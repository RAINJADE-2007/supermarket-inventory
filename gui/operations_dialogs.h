#ifndef SUPERMARKET_OPERATIONS_DIALOGS_H
#define SUPERMARKET_OPERATIONS_DIALOGS_H

#include <windows.h>

#include "inventory.h"

#include <string>
#include <vector>

bool showWriteOffReviewDialog(HWND owner, HINSTANCE instance,
                              ProductList& products,
                              std::vector<LossRequest>& requests,
                              std::vector<StockMovement>& movements,
                              const std::string& inventoryFilename,
                              const std::string& historyFilename);

bool showMovementHistoryDialog(HWND owner, HINSTANCE instance,
                               const ProductList& products,
                               const std::vector<LossRequest>& requests,
                               const std::vector<StockMovement>& movements);

#endif
