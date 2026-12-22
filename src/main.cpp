#include "inventory.h"

#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

#ifdef _WIN32
class ConsoleOutputUtf8 {
public:
    ConsoleOutputUtf8() {
        DWORD mode;
        if (GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode)) {
            const UINT codePage = GetConsoleOutputCP();
            if (codePage != CP_UTF8 && SetConsoleOutputCP(CP_UTF8)) {
                originalCodePage = codePage;
            }
        }
    }

    ~ConsoleOutputUtf8() {
        if (originalCodePage != 0) {
            std::cout.flush();
            SetConsoleOutputCP(originalCodePage);
        }
    }

private:
    UINT originalCodePage = 0;
};

bool readConsoleLine(HANDLE console, std::string& value) {
    std::wstring line;
    wchar_t buffer[256];
    DWORD count;
    do {
        if (!ReadConsoleW(console, buffer, 256, &count, nullptr) || count == 0) {
            return false;
        }
        line.append(buffer, count);
    } while (line.back() != L'\n');

    if (line.front() == L'\x1a') {
        return false;
    }
    line.pop_back();
    if (!line.empty() && line.back() == L'\r') {
        line.pop_back();
    }
    value.clear();
    if (line.empty()) {
        return true;
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, line.data(),
                                         static_cast<int>(line.size()), nullptr, 0, nullptr, nullptr);
    if (size == 0) {
        return false;
    }
    value.resize(size);
    return WideCharToMultiByte(CP_UTF8, 0, line.data(), static_cast<int>(line.size()),
                               &value[0], size, nullptr, nullptr) == size;
}
#endif

bool readText(const std::string& prompt, std::string& value) {
    std::cout << prompt;
    bool read = false;
#ifdef _WIN32
    DWORD mode;
    const HANDLE console = GetStdHandle(STD_INPUT_HANDLE);
    if (GetConsoleMode(console, &mode)) {
        std::cout.flush();
        read = readConsoleLine(console, value);
    } else
#endif
    {
        read = static_cast<bool>(std::getline(std::cin, value));
    }
    if (read) {
        return true;
    }
    std::cout << "\n输入结束，程序退出。\n";
    return false;
}

template <typename T>
bool readNumber(const std::string& prompt, T& value) {
    std::string line;
    while (readText(prompt, line)) {
        std::istringstream input(line);
        T candidate;
        if (input >> candidate) {
            input >> std::ws;
            if (input.eof()) {
                value = candidate;
                return true;
            }
        }
        std::cout << "请输入范围内的完整整数。\n";
    }
    return false;
}

void printMoney(long long fen) {
    std::cout << fen / 100 << '.' << std::setw(2) << std::setfill('0')
              << fen % 100 << std::setfill(' ');
}

void printProduct(const Product& p) {
    std::cout << p.id << " | " << p.name << " | " << p.category << " | 单价 ";
    printMoney(p.priceFen);
    std::cout << " 元 | 库存 " << p.stock << " | 预警值 " << p.warningStock << '\n';
}

void printProducts(const std::vector<Product>& products) {
    if (products.empty()) {
        std::cout << "没有匹配的商品。\n";
        return;
    }
    for (const Product& p : products) {
        printProduct(p);
    }
}

void printStatistics(const Statistics& value) {
    std::cout << "商品种类数：" << value.productKinds
              << "；库存总数量：" << value.totalStock << "；库存总金额：";
    printMoney(value.totalValueFen);
    std::cout << " 元\n";
}

bool reportStatus(Status status) {
    switch (status) {
        case Status::Ok:
            std::cout << "操作成功。\n";
            return true;
        case Status::NotFound:
            std::cout << "没有找到该编号的商品。\n";
            break;
        case Status::DuplicateId:
            std::cout << "商品编号重复。\n";
            break;
        case Status::InvalidInput:
            std::cout << "输入不合法，请检查字段和数值范围。\n";
            break;
        case Status::CapacityExceeded:
            std::cout << "商品表容量或单项库存数量超过上限。\n";
            break;
        case Status::InsufficientStock:
            std::cout << "库存不足，无法出库。\n";
            break;
        case Status::FileError:
            std::cout << "文件打开、读写或替换失败。\n";
            break;
    }
    return false;
}

const char* lossRequestStateLabel(LossRequestState state) {
    switch (state) {
        case LossRequestState::Pending: return "待审核";
        case LossRequestState::Approved: return "已通过";
        case LossRequestState::Rejected: return "已驳回";
    }
    return "未知状态";
}

void printLossRequests(const std::vector<LossRequest>& requests) {
    if (requests.empty()) {
        std::cout << "当前没有报损申请。\n";
        return;
    }
    for (const LossRequest& request : requests) {
        std::cout << "申请编号 " << request.requestId
                  << " | 商品编号 " << request.productId
                  << " | 报损数量 " << request.quantity
                  << " | 原因 " << request.reason
                  << " | 状态 " << lossRequestStateLabel(request.state)
                  << " | 申请时间 " << request.submittedAt;
        if (!request.reviewedAt.empty())
            std::cout << " | 审核时间 " << request.reviewedAt;
        if (request.movementId != 0)
            std::cout << " | 库存流水号 " << request.movementId;
        std::cout << '\n';
    }
}

const char* movementKindLabel(MovementKind kind) {
    switch (kind) {
        case MovementKind::StockIn: return "入库";
        case MovementKind::StockOut: return "普通出库";
        case MovementKind::WriteOff: return "报损出库";
    }
    return "未知操作";
}

void printMovements(const std::vector<StockMovement>& movements) {
    if (movements.empty()) {
        std::cout << "当前没有库存流水。\n";
        return;
    }
    for (const StockMovement& movement : movements) {
        std::cout << "流水号 " << movement.movementId
                  << " | 时间 " << movement.createdAt
                  << " | 商品编号 " << movement.productId
                  << " | 类型 " << movementKindLabel(movement.kind)
                  << " | 变化 " << (movement.quantityAfter>movement.quantityBefore?"+":"") << movement.quantityAfter-movement.quantityBefore << " | 库存 " << movement.quantityBefore << " -> "
                  << movement.quantityAfter;
        if (!movement.reason.empty()) std::cout << " | 原因 " << movement.reason;
        if (movement.lossRequestId != 0)
            std::cout << " | 报损申请号 " << movement.lossRequestId;
        std::cout << '\n';
    }
}

std::string joinPath(const std::string& directory, const std::string& leaf) {
    if (directory.empty()) return leaf;
    const char last = directory.back();
    return directory + ((last == '/' || last == '\\') ? "" : "\\") + leaf;
}

std::string parentDirectory(const std::string& path) {
    const std::size_t separator = path.find_last_of("/\\");
    if (separator == std::string::npos) return ".";
    if (separator == 0) return path.substr(0, 1);
    return path.substr(0, separator);
}

void printAutoBackupStatus(const AutoBackupStatus& status) {
    if (status.lastAttemptAt.empty()) {
        std::cout << "尚无自动备份尝试记录。\n";
        return;
    }
    std::cout << "最近尝试时间：" << status.lastAttemptAt << '\n'
              << "结果：" << (status.result == "success" ? "成功" : "失败") << '\n';
    if (!status.backupPath.empty()) std::cout << "备份位置：" << status.backupPath << '\n';
    if (!status.message.empty()) std::cout << "状态说明：" << status.message << '\n';
}

Status persistInventoryAndHistory(
    ProductList& list, std::vector<LossRequest>& requests,
    std::vector<StockMovement>& movements, const ProductList& previousList,
    const std::vector<LossRequest>& previousRequests,
    const std::vector<StockMovement>& previousMovements,
    const std::string& inventoryPath, const std::string& historyPath) {
    const Status inventoryStatus = saveToFile(list, inventoryPath);
    if (inventoryStatus != Status::Ok) {
        list = previousList;
        requests = previousRequests;
        movements = previousMovements;
        return inventoryStatus;
    }

    const Status historyStatus = saveHistory(requests, movements, historyPath);
    if (historyStatus == Status::Ok) return Status::Ok;

    const Status rollbackStatus = saveToFile(previousList, inventoryPath);
    list = previousList;
    requests = previousRequests;
    movements = previousMovements;
    if (rollbackStatus != Status::Ok) {
        std::cout << "警告：历史文件保存失败，且库存文件回滚失败，请立即检查数据文件。\n";
    }
    return historyStatus;
}

Status persistHistoryOnly(std::vector<LossRequest>& requests,
                          std::vector<StockMovement>& movements,
                          const std::vector<LossRequest>& previousRequests,
                          const std::vector<StockMovement>& previousMovements,
                          const std::string& historyPath) {
    const Status status = saveHistory(requests, movements, historyPath);
    if (status != Status::Ok) {
        requests = previousRequests;
        movements = previousMovements;
    }
    return status;
}

void showAdminPermissions() {
    std::cout << "当前身份：管理员（本版本固定为管理员，不提供登录）\n"
              << "已开放权限：\n"
              << "- 查看成本价\n"
              << "- 查看销售价\n"
              << "- 查看报表\n"
              << "- 导出数据\n"
              << "- 执行报损\n"
              << "- 审核报损\n"
              << "商品数据目前只有一个单价字段，成本价与销售价尚未分别存储。\n";
}

bool readProductFields(Product& product, bool includeStock) {
    if (!readText("商品编号：", product.id)
        || !readText("商品名称：", product.name)
        || !readText("商品类别：", product.category)
        || !readNumber("单价（分，例如 300 表示 3.00 元）：", product.priceFen)) {
        return false;
    }
    if (includeStock && !readNumber("初始库存数量：", product.stock)) {
        return false;
    }
    return readNumber("预警数量：", product.warningStock);
}

void showMenu() {
    std::cout << "\n===== 超市商品库存管理系统（当前身份：管理员）=====\n"
              << " 1. 新增商品（人工输入）\n"
              << " 2. 修改商品名称、类别、价格和预警值\n"
              << " 3. 按编号查询\n"
              << " 4. 商品入库\n"
              << " 5. 普通出库（非报损）\n"
              << " 6. 低库存预警\n"
              << " 7. 按名称查询\n"
              << " 8. 按类别查询\n"
              << " 9. 排序显示\n"
              << "10. 总体统计\n"
              << "11. 分类统计\n"
              << "12. 文件导入（成功后替换当前商品表）\n"
              << "13. 保存到文件\n"
              << "14. 随机生成商品（追加）\n"
              << "15. 查看全部商品\n"
              << "16. 提交报损申请\n"
              << "17. 审核报损申请\n"
              << "18. 查看管理员权限清单\n"
              << "19. 查看库存流水\n"
              << "20. 手动创建备份\n"
              << "21. 校验备份文件夹\n"
              << "22. 从备份恢复（恢复前自动备份）\n"
              << "23. 查看自动备份状态\n"
              << " 0. 退出\n";
}

} // namespace

int main() {
#ifdef _WIN32
    const ConsoleOutputUtf8 consoleOutput;
#endif
    ProductList list; // 整个系统唯一的商品表，传给所有业务函数。
    std::vector<LossRequest> lossRequests;
    std::vector<StockMovement> movements;
    const std::string historyPath = "库存流水.txt";
    const std::string inventoryPathConfig = "库存数据路径.txt";
    const std::string autoBackupStatusPath = "自动备份状态.txt";
    const std::string autoBackupDirectory = "backups";
    std::string inventoryPath = "库存记录.txt";
    bool inventoryReady = false;
    bool historyReady = false;

    Status startupStatus = loadActiveInventoryPath(inventoryPath, inventoryPathConfig);
    if (startupStatus != Status::Ok && startupStatus != Status::NotFound) {
        inventoryPath.clear();
        std::cout << "当前商品文件路径配置无法读取，请重新导入商品文件。\n";
    } else {
        if (startupStatus == Status::NotFound) inventoryPath = "库存记录.txt";
        startupStatus = loadFromFile(list, inventoryPath);
        if (startupStatus == Status::Ok) {
            inventoryReady = true;
            std::cout << "已自动载入商品数据：" << inventoryPath << '\n';
        } else {
            inventoryPath.clear();
            std::cout << "无法自动载入商品数据，请先使用文件导入载入商品数据。\n";
        }
    }
    startupStatus = loadHistory(lossRequests, movements, historyPath);
    if (startupStatus == Status::Ok || startupStatus == Status::NotFound) {
        historyReady = true;
        if (startupStatus == Status::Ok)
            std::cout << "已载入库存历史：" << historyPath << '\n';
    } else {
        std::cout << "库存历史文件无法读取或格式无效，库存变更将被禁用："
                  << historyPath << '\n';
    }

    AutoBackupStatus autoBackupStatus;
    bool autoBackupCreated = false;
    const Status autoBackupStatusCode = runDailyAutoBackup(
        inventoryReady ? inventoryPath : std::string(),
        historyPath, inventoryPathConfig, autoBackupDirectory,
        autoBackupStatusPath, autoBackupStatus, autoBackupCreated);
    if (autoBackupStatusCode != Status::Ok) {
        std::cout << "自动备份状态无法保存，请检查目录权限和磁盘空间。\n";
    }
    if (autoBackupCreated) {
        if (autoBackupStatus.result == "success")
            std::cout << "今日自动备份已完成：" << autoBackupStatus.backupPath << '\n';
        else
            std::cout << "自动备份失败：" << autoBackupStatus.message << '\n';
    } else if (autoBackupStatus.result == "success") {
        std::cout << "今日自动备份已完成，无需重复备份。\n";
    } else {
        std::cout << "自动备份失败：" << autoBackupStatus.message << '\n';
    }

    while (true) {
        showMenu();
        int choice = 0;
        if (!readNumber("请选择：", choice)) {
            return 0;
        }

        switch (choice) {
            case 0:
                std::cout << "已退出。库存变更已自动保存，商品资料变更可使用保存功能。\n";
                return 0;
            case 1: {
                Product product;
                if (!readProductFields(product, true)) return 0;
                reportStatus(addProduct(list, product));
                break;
            }
            case 2: {
                Product product;
                if (!readProductFields(product, false)) return 0;
                reportStatus(updateProductInfo(list, product.id, product.name,
                             product.category, product.priceFen, product.warningStock));
                break;
            }
            case 3: {
                std::string id;
                int index = -1;
                if (!readText("商品编号：", id)) return 0;
                if (reportStatus(findById(list, id, index))) {
                    // 返回 Ok 时，模块必须保证 index 位于有效数据范围内。
                    if (index >= 0 && index < list.count()) printProduct(list.items()[index]);
                    else std::cout << "无法显示该商品，商品记录位置无效。\n";
                }
                break;
            }
            case 4:
            case 5: {
                if (!inventoryReady || !historyReady) {
                    std::cout << "当前商品数据或库存历史不可用，请先修复文件或重新导入。\n";
                    break;
                }
                std::string id;
                int quantity = 0;
                if (!readText("商品编号：", id)
                    || !readNumber("操作数量：", quantity)) return 0;
                const ProductList previousList = list;
                const std::vector<LossRequest> previousRequests = lossRequests;
                const std::vector<StockMovement> previousMovements = movements;
                const MovementKind kind = choice == 4
                    ? MovementKind::StockIn : MovementKind::StockOut;
                Status status = recordStockMovement(list, movements, id, kind, quantity);
                if (status == Status::Ok) {
                    status = persistInventoryAndHistory(
                        list, lossRequests, movements, previousList, previousRequests,
                        previousMovements, inventoryPath, historyPath);
                }
                reportStatus(status);
                break;
            }
            case 6: {
                std::vector<Product> result;
                if (reportStatus(findLowStock(list, result)))
                    printProducts(result);
                break;
            }
            case 7:
            case 8: {
                std::string text;
                std::vector<Product> result;
                if (!readText(choice == 7 ? "名称关键词：" : "类别名称：", text)) return 0;
                const Status status = choice == 7
                    ? queryByName(list, text, result)
                    : queryByCategory(list, text, result);
                if (reportStatus(status))
                    printProducts(result);
                break;
            }
            case 9: {
                int key = 0;
                int order = 0;
                if (!readNumber("排序字段：1=价格，2=库存：", key)
                    || !readNumber("排序方向：1=升序，0=降序：", order)) return 0;
                if ((key != 1 && key != 2) || (order != 0 && order != 1)) {
                    reportStatus(Status::InvalidInput);
                    break;
                }
                std::vector<Product> result;
                if (reportStatus(sortProducts(list, key == 1 ? SortKey::Price : SortKey::Stock,
                                              order == 1, result)))
                    printProducts(result);
                break;
            }
            case 10: {
                Statistics result;
                if (reportStatus(calculateStatistics(list, result)))
                    printStatistics(result);
                break;
            }
            case 11: {
                std::vector<CategoryStatistics> result;
                if (reportStatus(calculateCategoryStatistics(list, result))) {
                    if (result.empty()) std::cout << "当前没有商品类别。\n";
                    for (const CategoryStatistics& item : result) {
                        std::cout << "类别：" << item.category << '\n';
                        printStatistics(item.totals);
                    }
                }
                break;
            }
            case 12:
            case 13: {
                std::string filename;
                if (!readText("文件路径（示例 data/sample_products.txt）：", filename)) return 0;
                if (choice == 12) {
                    ProductList imported = list;
                    Status status = loadFromFile(imported, filename);
                    if (status == Status::Ok)
                        status = saveActiveInventoryPath(filename, inventoryPathConfig);
                    if (reportStatus(status)) {
                        list = imported;
                        inventoryPath = filename;
                        inventoryReady = true;
                        std::cout << "后续库存变更将自动保存到该文件。\n";
                    }
                } else {
                    Status status = saveToFile(list, filename);
                    if (status == Status::Ok) {
                        status = saveActiveInventoryPath(filename, inventoryPathConfig);
                        if (status != Status::Ok)
                            std::cout << "商品文件已保存，但当前文件路径未能记住。\n";
                    }
                    if (reportStatus(status)) {
                        inventoryPath = filename;
                        inventoryReady = true;
                        std::cout << "后续库存变更将自动保存到该文件。\n";
                    }
                }
                break;
            }
            case 14: {
                int count = 0;
                if (!readNumber("追加随机商品的数量：", count)) return 0;
                reportStatus(generateRandomProducts(list, count));
                break;
            }
            case 15:
                std::cout << "当前商品种类数：" << list.count() << '\n';
                for (int i = 0; i < list.count(); ++i) printProduct(list.items()[i]);
                break;
            case 16: {
                if (!historyReady) {
                    std::cout << "库存历史不可用，请先修复历史文件。\n";
                    break;
                }
                std::string productId;
                std::string reason;
                int quantity = 0;
                int requestId = 0;
                if (!readText("商品编号：", productId)
                    || !readNumber("报损数量：", quantity)
                    || !readText("报损原因（如破损、过期、丢失）：", reason)) return 0;
                {
                    const std::vector<LossRequest> previousRequests = lossRequests;
                    const std::vector<StockMovement> previousMovements = movements;
                    Status status = submitLossRequest(list, lossRequests, productId,
                                                      quantity, reason, requestId);
                    if (status == Status::Ok) {
                        status = persistHistoryOnly(lossRequests, movements,
                            previousRequests, previousMovements, historyPath);
                    }
                    if (reportStatus(status)) {
                        std::cout << "报损申请已保存，申请编号 " << requestId
                                  << "。审核通过前不会扣减库存。\n";
                    }
                }
                break;
            }
            case 17: {
                if (!historyReady) {
                    std::cout << "库存历史不可用，请先修复历史文件。\n";
                    break;
                }
                printLossRequests(lossRequests);
                if (lossRequests.empty()) break;
                int requestId = 0;
                int decision = 0;
                if (!readNumber("申请编号：", requestId)
                    || !readNumber("选择操作：1=审核通过，2=驳回：", decision)) return 0;
                const ProductList previousList = list;
                const std::vector<LossRequest> previousRequests = lossRequests;
                const std::vector<StockMovement> previousMovements = movements;
                Status status = Status::InvalidInput;
                if (decision == 1) {
                    if (!inventoryReady) {
                        std::cout << "当前商品文件不可用，无法审核通过报损。\n";
                        break;
                    }
                    status = approveLossRequest(list, lossRequests, movements, requestId);
                    if (status == Status::Ok) {
                        status = persistInventoryAndHistory(
                            list, lossRequests, movements, previousList, previousRequests,
                            previousMovements, inventoryPath, historyPath);
                    }
                } else if (decision == 2) {
                    status = rejectLossRequest(lossRequests, requestId);
                    if (status == Status::Ok) {
                        status = persistHistoryOnly(lossRequests, movements,
                            previousRequests, previousMovements, historyPath);
                    }
                }
                reportStatus(status);
                break;
            }
            case 18:
                showAdminPermissions();
                break;
            case 19:
                printMovements(movements);
                break;
            case 20: {
                if (!inventoryReady || !historyReady) {
                    std::cout << "商品数据或库存历史不可用，无法创建完整备份。\n";
                    break;
                }
                std::string destination;
                if (!readText("备份存放目录（必须已存在）：", destination)) return 0;
                std::string createdFolder;
                const Status status = createBackupFolder(
                    inventoryPath, historyPath, inventoryPathConfig,
                    destination, "backup-", createdFolder);
                if (reportStatus(status))
                    std::cout << "备份已创建：" << createdFolder << '\n';
                break;
            }
            case 21: {
                std::string backupFolder;
                if (!readText("备份文件夹路径：", backupFolder)) return 0;
                std::string backupInventoryPath;
                const Status status = validateBackupFolder(backupFolder,
                                                           backupInventoryPath);
                if (status == Status::Ok) {
                    ProductList backupProducts;
                    const std::string packagedInventory = joinPath(backupFolder, "inventory.tsv");
                    const Status loadStatus = loadFromFile(backupProducts, packagedInventory);
                    if (loadStatus == Status::Ok) {
                        std::vector<LossRequest> backupRequests;
                        std::vector<StockMovement> backupMovements;
                        const Status historyStatus = loadHistory(
                            backupRequests, backupMovements,
                            joinPath(backupFolder, "history.tsv"));
                        if (historyStatus == Status::Ok) {
                            Statistics totals;
                            calculateStatistics(backupProducts, totals);
                            std::cout << "备份校验通过。商品种类 " << totals.productKinds
                                      << "，报损申请 " << backupRequests.size()
                                      << "，库存流水 " << backupMovements.size()
                                      << "。恢复目标：" << backupInventoryPath << '\n';
                        } else reportStatus(historyStatus);
                    } else reportStatus(loadStatus);
                } else {
                    reportStatus(status);
                }
                break;
            }
            case 22: {
                std::string backupFolder;
                if (!readText("要恢复的备份文件夹路径：", backupFolder)) return 0;
                std::string restoreInventoryPath;
                Status status = validateBackupFolder(backupFolder, restoreInventoryPath);
                if (!reportStatus(status)) break;
                if (!inventoryReady || !historyReady || inventoryPath.empty()) {
                    std::cout << "当前数据不可用，无法先创建恢复前备份，已取消恢复。\n";
                    break;
                }
                std::cout << "将恢复商品文件：" << restoreInventoryPath
                          << "，并替换当前库存流水与路径配置。\n";
                int confirmation = 0;
                if (!readNumber("确认恢复请输入 1，取消请输入 0：", confirmation)) return 0;
                if (confirmation != 1) {
                    std::cout << "已取消恢复。\n";
                    break;
                }

                const std::string backupParent = parentDirectory(backupFolder);
                std::string safetyFolder;
                status = createBackupFolder(inventoryPath, historyPath,
                    inventoryPathConfig, backupParent, "pre-restore-", safetyFolder);
                if (!reportStatus(status)) {
                    std::cout << "恢复前备份未能完成，已取消恢复。\n";
                    break;
                }
                std::cout << "恢复前备份已创建：" << safetyFolder << '\n';

                ProductList restoredProducts;
                std::vector<LossRequest> restoredRequests;
                std::vector<StockMovement> restoredMovements;
                status = loadFromFile(restoredProducts,
                                      joinPath(backupFolder, "inventory.tsv"));
                if (status == Status::Ok) {
                    status = loadHistory(restoredRequests, restoredMovements,
                                         joinPath(backupFolder, "history.tsv"));
                }
                if (status == Status::Ok) {
                    status = saveToFile(restoredProducts, restoreInventoryPath);
                    if (status == Status::Ok)
                        status = saveHistory(restoredRequests, restoredMovements, historyPath);
                    if (status == Status::Ok)
                        status = saveActiveInventoryPath(restoreInventoryPath,
                                                         inventoryPathConfig);
                }
                if (status == Status::Ok) {
                    list = restoredProducts;
                    lossRequests.swap(restoredRequests);
                    movements.swap(restoredMovements);
                    inventoryPath = restoreInventoryPath;
                    std::cout << "备份恢复完成。\n";
                } else {
                    std::cout << "恢复过程中发生错误。恢复前备份保存在："
                              << safetyFolder
                              << "。如需回退，请使用该备份恢复。\n";
                    reportStatus(status);
                }
                break;
            }
            case 23:
                printAutoBackupStatus(autoBackupStatus);
                break;
            default:
                std::cout << "没有这个菜单选项，请输入 0 到 23。\n";
                break;
        }
    }
}
