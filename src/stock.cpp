#include "inventory.h"

#include <climits>
#include <ctime>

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

namespace {

bool isValidLossReason(const std::string& reason) {
    bool hasNonWhitespace = false;
    for (unsigned char character : reason) {
        if (character == '\t' || character == '\r' || character == '\n') return false;
        if (character != ' ' && character != '\f' && character != '\v')
            hasNonWhitespace = true;
    }
    return hasNonWhitespace;
}

int findLossRequest(const std::vector<LossRequest>& requests, int requestId) {
    for (std::size_t i = 0; i < requests.size(); ++i) {
        if (requests[i].requestId == requestId) return static_cast<int>(i);
    }
    return -1;
}

std::string currentTimestamp() {
    const std::time_t now = std::time(nullptr);
    std::tm localTime = {};
#ifdef _WIN32
    localtime_s(&localTime, &now);
#else
    localtime_r(&now, &localTime);
#endif
    char buffer[20];
    if (std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &localTime) == 0)
        return "unknown-time";
    return buffer;
}

bool nextMovementId(const std::vector<StockMovement>& movements, int& movementId) {
    if (movements.size() >= static_cast<std::size_t>(INT_MAX)) return false;
    if (movements.empty()) {
        movementId = 1;
        return true;
    }
    if (movements.back().movementId < 1 || movements.back().movementId == INT_MAX)
        return false;
    movementId = movements.back().movementId + 1;
    return true;
}

} // namespace

Status submitLossRequest(const ProductList& list, std::vector<LossRequest>& requests,
                         const std::string& productId, int quantity,
                         const std::string& reason, int& requestId) {
    if (quantity < 1 || quantity > MAX_STOCK || !isValidLossReason(reason)
        || requests.size() >= static_cast<std::size_t>(INT_MAX)) {
        return Status::InvalidInput;
    }

    int productIndex = -1;
    const Status findStatus = findById(list, productId, productIndex);
    if (findStatus != Status::Ok) return findStatus;
    if (list.data[productIndex].stock < quantity) return Status::InsufficientStock;
    if (!requests.empty() && requests.back().requestId == INT_MAX)
        return Status::CapacityExceeded;

    LossRequest request;
    request.requestId = requests.empty() ? 1 : requests.back().requestId + 1;
    request.productId = productId;
    request.quantity = quantity;
    request.reason = reason;
    request.submittedAt = currentTimestamp();
    requests.push_back(request);
    requestId = request.requestId;
    return Status::Ok;
}

Status approveLossRequest(ProductList& list, std::vector<LossRequest>& requests,
                          std::vector<StockMovement>& movements, int requestId) {
    const int index = findLossRequest(requests, requestId);
    if (index < 0) return Status::NotFound;
    if (requests[index].state != LossRequestState::Pending) return Status::InvalidInput;

    int productIndex = -1;
    Status status = findById(list, requests[index].productId, productIndex);
    if (status != Status::Ok) return status;
    int movementId = 0;
    if (!nextMovementId(movements, movementId)) return Status::CapacityExceeded;
    const int before = list.data[productIndex].stock;
    status = stockOut(list, requests[index].productId, requests[index].quantity);
    if (status != Status::Ok) return status;

    StockMovement movement;
    movement.movementId = movementId;
    movement.productId = requests[index].productId;
    movement.kind = MovementKind::WriteOff;
    movement.quantity = requests[index].quantity;
    movement.quantityBefore = before;
    movement.quantityAfter = list.data[productIndex].stock;
    movement.reason = requests[index].reason;
    movement.createdAt = currentTimestamp();
    movement.lossRequestId = requests[index].requestId;
    movements.push_back(movement);

    requests[index].state = LossRequestState::Approved;
    requests[index].reviewedAt = movement.createdAt;
    requests[index].movementId = movementId;
    return Status::Ok;
}

Status rejectLossRequest(std::vector<LossRequest>& requests, int requestId) {
    const int index = findLossRequest(requests, requestId);
    if (index < 0) return Status::NotFound;
    if (requests[index].state != LossRequestState::Pending) return Status::InvalidInput;
    requests[index].state = LossRequestState::Rejected;
    requests[index].reviewedAt = currentTimestamp();
    return Status::Ok;
}

Status recordStockMovement(ProductList& list, std::vector<StockMovement>& movements,
                           const std::string& productId, MovementKind kind,
                           int quantity, const std::string& reason) {
    if (kind != MovementKind::StockIn && kind != MovementKind::StockOut)
        return Status::InvalidInput;
    if (quantity < 1 || quantity > MAX_STOCK) return Status::InvalidInput;

    int productIndex = -1;
    const Status findStatus = findById(list, productId, productIndex);
    if (findStatus != Status::Ok) return findStatus;

    int movementId = 0;
    if (!nextMovementId(movements, movementId)) return Status::CapacityExceeded;
    const int before = list.data[productIndex].stock;
    const Status movementStatus = kind == MovementKind::StockIn
        ? stockIn(list, productId, quantity)
        : stockOut(list, productId, quantity);
    if (movementStatus != Status::Ok) return movementStatus;

    StockMovement movement;
    movement.movementId = movementId;
    movement.productId = productId;
    movement.kind = kind;
    movement.quantity = quantity;
    movement.quantityBefore = before;
    movement.quantityAfter = list.data[productIndex].stock;
    movement.reason = reason;
    movement.createdAt = currentTimestamp();
    movements.push_back(movement);
    return Status::Ok;
}
