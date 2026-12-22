#ifndef SUPERMARKET_INVENTORY_H
#define SUPERMARKET_INVENTORY_H

#include <string>
#include <vector>
#include <map>
#include <set>
#include <queue>
#include <unordered_map>
#include <algorithm>

// 商品存放在顺序表中，查询和排序通过 vector 返回结果副本。
constexpr int MAX_PRODUCTS = 90000;
constexpr int MAX_STOCK = 1000000;
constexpr long long MAX_PRICE_FEN = 100000000;

struct Product {
    std::string id;                  // 唯一编号，例如 "1001"，不允许修改编号
    std::string name;
    std::string category;
    long long priceFen = 0;          // 金额统一按“分”保存，300 表示 3.00 元
    int stock = 0;                  // 0 <= stock <= MAX_STOCK
    int warningStock = 0;           // 0 <= warningStock <= MAX_STOCK
    std::string expiry;
};

bool validExpiry(const std::string& date);

// 90000 * MAX_STOCK * MAX_PRICE_FEN fits signed 64-bit totals.
class InventoryManager {
    std::vector<Product> rows;
    std::unordered_map<std::string,int> ids;
    std::map<std::string,std::set<int>> categories;
    std::set<int> low;
    std::set<std::pair<long long,int>> prices;
    void index(int i);
    std::map<std::string,Product> recycled;
public:
    int count() const {return int(rows.size());}
    const std::vector<Product>& items() const {return rows;}
    int locate(const std::string& id) const;
    bool append(const Product& p);
    bool replace(int i,const Product& p);
    void removeAt(int i);
    const std::map<std::string,Product>& trash() const {return recycled;}
    bool archive(const Product& product);
    bool restore(const std::string& id);
    std::vector<Product> range(long long from,long long to,int minimum,int maximum) const;
    std::vector<Product> category(const std::string& key) const;
    std::vector<Product> alerts() const;
    std::vector<Product> replenish() const;
};
using ProductList = InventoryManager;

enum class Status {
    Ok,
    NotFound,
    DuplicateId,
    InvalidInput,
    CapacityExceeded,
    InsufficientStock,
    FileError
};

enum class SortKey { Price, Stock };

struct Statistics {
    int productKinds = 0;           // 商品记录数，不是所有商品库存数量之和
    long long totalStock = 0;
    long long totalValueFen = 0;
};

struct CategoryStatistics {
    std::string category;
    Statistics totals;
};

enum class LossRequestState { Pending, Approved, Rejected };
enum class MovementKind { StockIn, StockOut, WriteOff };

struct LossRequest {
    int requestId = 0;
    std::string productId;
    int quantity = 0;
    std::string reason;
    LossRequestState state = LossRequestState::Pending;
    std::string submittedAt;
    std::string reviewedAt;
    int movementId = 0;
};

struct StockMovement {
    int movementId = 0;
    std::string productId;
    MovementKind kind = MovementKind::StockIn;
    int quantity = 0;
    int quantityBefore = 0;
    int quantityAfter = 0;
    std::string reason;
    std::string createdAt;
    int lossRequestId = 0;
};

struct AutoBackupStatus {
    std::string lastAttemptDate;
    std::string lastAttemptAt;
    std::string result;
    std::string backupPath;
    std::string message;
};

// 全部接口统一约定：
// 1. 成功返回 Ok；失败返回具体原因，不能只打印提示后返回 Ok。
// 2. index/result 等输出参数，仅在返回 Ok 时有效。
// 3. 输入不合法或失败时，保留原商品表；查询/统计/排序不修改原表。
// 4. 查询成功但没有匹配项时，返回 Ok，并给出空结果。
// 5. 商品文本字段不能全为空白，也不能包含制表符、回车或换行。
// 6. 价格范围为 0..MAX_PRICE_FEN；库存及预警值范围为 0..MAX_STOCK。

// ========== 第1人：商品管理 src/product.cpp，A1—A3 ==========
bool isValidProduct(const Product& product);
Status findById(const ProductList& list, const std::string& id, int& index);
Status addProduct(ProductList& list, const Product& product);
Status updateProductInfo(ProductList& list, const std::string& id,
                         const std::string& name, const std::string& category,
                         long long priceFen, int warningStock);

// ========== 第1人：库存操作 src/stock.cpp，B1—B3 ==========
Status stockIn(ProductList& list, const std::string& id, int quantity);
Status stockOut(ProductList& list, const std::string& id, int quantity);
Status findLowStock(const ProductList& list, std::vector<Product>& result);
Status submitLossRequest(const ProductList& list, std::vector<LossRequest>& requests,
                         const std::string& productId, int quantity,
                         const std::string& reason, int& requestId);
Status approveLossRequest(ProductList& list, std::vector<LossRequest>& requests,
                          std::vector<StockMovement>& movements, int requestId);
Status rejectLossRequest(std::vector<LossRequest>& requests, int requestId);
Status recordStockMovement(ProductList& list, std::vector<StockMovement>& movements,
                           const std::string& productId, MovementKind kind,
                           int quantity, const std::string& reason = "");

// ========== 第2人：查询统计 src/query.cpp，C1—C5 ==========
Status queryByName(const ProductList& list, const std::string& keyword,
                   std::vector<Product>& result);
Status queryByCategory(const ProductList& list, const std::string& category,
                       std::vector<Product>& result);
Status sortProducts(const ProductList& list, SortKey key, bool ascending,
                    std::vector<Product>& result);
Status calculateStatistics(const ProductList& list, Statistics& result);
Status calculateCategoryStatistics(const ProductList& list,
                                  std::vector<CategoryStatistics>& result);

// ========== 第2人：文件与随机数据 src/data_io.cpp，D1—D3 ==========
// 文件路径使用 UTF-8 编码。
// 文件导入：全部读取和校验成功后，替换当前商品表；失败时保留原表。
Status loadFromFile(ProductList& list, const std::string& filename);
Status saveToFile(const ProductList& list, const std::string& filename);
Status loadHistory(std::vector<LossRequest>& requests,
                   std::vector<StockMovement>& movements,
                   const std::string& filename);
Status saveHistory(const std::vector<LossRequest>& requests,
                   const std::vector<StockMovement>& movements,
                   const std::string& filename);
Status loadActiveInventoryPath(std::string& filename,
                               const std::string& configFilename);
Status saveActiveInventoryPath(const std::string& filename,
                               const std::string& configFilename);
Status createBackupFolder(const std::string& inventoryFilename,
                          const std::string& historyFilename,
                          const std::string& configFilename,
                          const std::string& destinationDirectory,
                          const std::string& folderPrefix,
                          std::string& createdFolder);
Status validateBackupFolder(const std::string& backupFolder,
                            std::string& inventoryFilename);
Status loadAutoBackupStatus(AutoBackupStatus& status,
                            const std::string& statusFilename);
Status saveAutoBackupStatus(const AutoBackupStatus& status,
                            const std::string& statusFilename);
Status runDailyAutoBackup(const std::string& inventoryFilename,
                          const std::string& historyFilename,
                          const std::string& configFilename,
                          const std::string& backupDirectory,
                          const std::string& statusFilename,
                          AutoBackupStatus& status,
                          bool& backupCreated);
// 随机生成：向原表追加 count 条商品；容量不足或输入无效时不追加。
Status generateRandomProducts(ProductList& list, int count);

#endif
