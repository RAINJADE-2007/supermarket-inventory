#include "inventory.h"

#include <algorithm>
#include <cstdio>
#include <climits>
#include <cerrno>
#include <cwchar>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <ctime>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {

const char* const FILE_HEADER = "id\tname\tcategory\tprice_fen\tstock\twarning_stock";
const char* const HISTORY_HEADER =
    "type\tid\tproduct_id\tquantity\treason\tstatus\tcreated_at\treviewed_at\t"
    "movement_id\tmovement_type\tquantity_before\tquantity_after\tloss_request_id";
const char* const BACKUP_MANIFEST = "backup-manifest.txt";

bool isBlank(const std::string& value) {
    for (unsigned char character : value) {
        if (character != ' ' && character != '\t' && character != '\r'
            && character != '\n' && character != '\f' && character != '\v') {
            return false;
        }
    }
    return true;
}

bool parseNonNegativeInteger(const std::string& field, long long& value) {
    if (field.empty()) return false;

    long long parsed = 0;
    for (unsigned char character : field) {
        if (character < '0' || character > '9') return false;
        const int digit = character - '0';
        if (parsed > (LLONG_MAX - digit) / 10) return false;
        parsed = parsed * 10 + digit;
    }
    value = parsed;
    return true;
}

bool splitFields(const std::string& line, std::vector<std::string>& fields) {
    fields.clear();
    std::size_t start = 0;
    while (true) {
        const std::size_t tab = line.find('\t', start);
        fields.push_back(line.substr(start,
            tab == std::string::npos ? tab : tab - start));
        if (tab == std::string::npos) return fields.size() == 6 || fields.size() == 8;
        start = tab + 1;
    }
}

bool splitHistoryFields(const std::string& line, std::vector<std::string>& fields) {
    fields.clear();
    std::size_t start = 0;
    while (true) {
        const std::size_t tab = line.find('\t', start);
        fields.push_back(line.substr(start,
            tab == std::string::npos ? tab : tab - start));
        if (tab == std::string::npos) return fields.size() == 13;
        start = tab + 1;
    }
}

bool containsRecordDelimiter(const std::string& value) {
    return value.find('\t') != std::string::npos
        || value.find('\r') != std::string::npos
        || value.find('\n') != std::string::npos;
}

bool parsePositiveInt(const std::string& field, int& value) {
    long long parsed = 0;
    if (!parseNonNegativeInteger(field, parsed) || parsed < 1 || parsed > INT_MAX)
        return false;
    value = static_cast<int>(parsed);
    return true;
}

const char* requestStateName(LossRequestState state) {
    switch (state) {
        case LossRequestState::Pending: return "pending";
        case LossRequestState::Approved: return "approved";
        case LossRequestState::Rejected: return "rejected";
    }
    return "";
}

bool parseRequestState(const std::string& field, LossRequestState& state) {
    if (field == "pending") state = LossRequestState::Pending;
    else if (field == "approved") state = LossRequestState::Approved;
    else if (field == "rejected") state = LossRequestState::Rejected;
    else return false;
    return true;
}

const char* movementKindName(MovementKind kind) {
    switch (kind) {
        case MovementKind::StockIn: return "in";
        case MovementKind::StockOut: return "out";
        case MovementKind::WriteOff: return "writeoff";
    }
    return "";
}

bool parseMovementKind(const std::string& field, MovementKind& kind) {
    if (field == "in") kind = MovementKind::StockIn;
    else if (field == "out") kind = MovementKind::StockOut;
    else if (field == "writeoff") kind = MovementKind::WriteOff;
    else return false;
    return true;
}

#ifdef _WIN32
using NativePath = std::wstring;
#else
using NativePath = std::string;
#endif

bool toNativePath(const std::string& filename, NativePath& path) {
    if (isBlank(filename) || filename.find('\0') != std::string::npos) return false;

#ifdef _WIN32
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                         filename.c_str(), -1, nullptr, 0);
    if (size == 0) return false;
    path.resize(size);
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, filename.c_str(), -1,
                            &path[0], size) == 0) return false;
    path.pop_back();
#else
    path = filename;
#endif
    return true;
}

bool replaceFile(const NativePath& temporaryName, const NativePath& filename) {
#ifdef _WIN32
    return MoveFileExW(temporaryName.c_str(), filename.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return std::rename(temporaryName.c_str(), filename.c_str()) == 0;
#endif
}

NativePath joinNativePath(const NativePath& directory, const std::string& leaf) {
    NativePath result = directory;
    if (!result.empty() && result.back() != static_cast<NativePath::value_type>('/')
        && result.back() != static_cast<NativePath::value_type>('\\')) {
#ifdef _WIN32
        result.push_back(L'\\');
#else
        result.push_back('/');
#endif
    }
#ifdef _WIN32
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                         leaf.c_str(), -1, nullptr, 0);
    if (size == 0) return NativePath();
    const std::size_t oldSize = result.size();
    result.resize(oldSize + static_cast<std::size_t>(size));
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, leaf.c_str(), -1,
                            &result[oldSize], size) == 0) return NativePath();
    result.pop_back();
#else
    result += leaf;
#endif
    return result;
}

std::string nativePathToUtf8(const NativePath& path) {
#ifdef _WIN32
    const int size = WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1,
                                         nullptr, 0, nullptr, nullptr);
    if (size <= 1) return std::string();
    std::string result(static_cast<std::size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1,
                            &result[0], size, nullptr, nullptr) == 0) return std::string();
    result.pop_back();
    return result;
#else
    return path;
#endif
}

bool makeDirectory(const NativePath& directory) {
#ifdef _WIN32
    if (_wmkdir(directory.c_str()) == 0) return true;
    if (errno != EEXIST) return false;
    const DWORD attributes = GetFileAttributesW(directory.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES
        && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    if (mkdir(directory.c_str(), 0777) == 0) return true;
    struct stat info;
    return stat(directory.c_str(), &info) == 0 && (info.st_mode & S_IFDIR) != 0;
#endif
}

bool copyFile(const NativePath& source, const NativePath& destination) {
    std::ifstream input(source.c_str(), std::ios::binary);
    if (!input.is_open()) return false;
    std::ofstream output(destination.c_str(), std::ios::binary | std::ios::trunc);
    if (!output.is_open()) return false;
    char buffer[16384];
    while (input) {
        input.read(buffer, sizeof(buffer));
        const std::streamsize count = input.gcount();
        if (count > 0) output.write(buffer, count);
    }
    output.flush();
    const bool succeeded = !input.bad() && output.good();
    output.close();
    return succeeded && !output.fail();
}

bool writeEmptyHistory(const NativePath& destination) {
    std::ofstream output(destination.c_str(), std::ios::binary | std::ios::trunc);
    if (!output.is_open()) return false;
    output << HISTORY_HEADER << '\n';
    output.flush();
    const bool succeeded = output.good();
    output.close();
    return succeeded && !output.fail();
}

bool writePathFile(const NativePath& destination, const std::string& inventoryFilename) {
    std::ofstream output(destination.c_str(), std::ios::binary | std::ios::trunc);
    if (!output.is_open()) return false;
    output << inventoryFilename << '\n';
    output.flush();
    const bool succeeded = output.good();
    output.close();
    return succeeded && !output.fail();
}

bool fileFingerprint(const NativePath& filename, unsigned long long& size,
                     unsigned long long& hash) {
    std::ifstream input(filename.c_str(), std::ios::binary);
    if (!input.is_open()) return false;
    size = 0;
    hash = 14695981039346656037ULL;
    char buffer[16384];
    while (input) {
        input.read(buffer, sizeof(buffer));
        const std::streamsize count = input.gcount();
        for (std::streamsize i = 0; i < count; ++i) {
            hash ^= static_cast<unsigned char>(buffer[i]);
            hash *= 1099511628211ULL;
        }
        size += static_cast<unsigned long long>(count);
    }
    return !input.bad();
}

std::string fingerprintHex(unsigned long long value) {
    std::ostringstream output;
    output << std::hex << value;
    return output.str();
}

bool parseHex(const std::string& field, unsigned long long& value) {
    if (field.empty()) return false;
    unsigned long long parsed = 0;
    for (unsigned char character : field) {
        unsigned int digit;
        if (character >= '0' && character <= '9') digit = character - '0';
        else if (character >= 'a' && character <= 'f') digit = character - 'a' + 10;
        else return false;
        if (parsed > (ULLONG_MAX - digit) / 16) return false;
        parsed = parsed * 16 + digit;
    }
    value = parsed;
    return true;
}

std::string timestampForFolder() {
    const std::time_t now = std::time(nullptr);
    std::tm localTime = {};
#ifdef _WIN32
    localtime_s(&localTime, &now);
#else
    localtime_r(&now, &localTime);
#endif
    char buffer[32];
    if (std::strftime(buffer, sizeof(buffer), "%Y%m%d-%H%M%S", &localTime) == 0)
        return "unknown-time";
    return buffer;
}

std::string currentDateAndTime(std::string& date) {
    const std::time_t now = std::time(nullptr);
    std::tm localTime = {};
#ifdef _WIN32
    localtime_s(&localTime, &now);
#else
    localtime_r(&now, &localTime);
#endif
    char dateBuffer[16];
    char timeBuffer[24];
    if (std::strftime(dateBuffer, sizeof(dateBuffer), "%Y-%m-%d", &localTime) == 0
        || std::strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", &localTime) == 0) {
        date = "unknown-date";
        return "unknown-time";
    }
    date = dateBuffer;
    return timeBuffer;
}

bool removeAutoBackupFolder(const NativePath& directory) {
    const char* const files[] = {
        "inventory.tsv", "history.tsv", "active_path.txt", BACKUP_MANIFEST
    };
    for (const char* file : files) {
        const NativePath path = joinNativePath(directory, file);
#ifdef _WIN32
        if (!DeleteFileW(path.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND)
            return false;
#else
        if (std::remove(path.c_str()) != 0 && errno != ENOENT) return false;
#endif
    }
#ifdef _WIN32
    return RemoveDirectoryW(directory.c_str()) != 0;
#else
    return rmdir(directory.c_str()) == 0;
#endif
}

Status pruneAutoBackupFolders(const std::string& rootDirectory, std::size_t keepCount) {
    NativePath root;
    if (!toNativePath(rootDirectory, root)) return Status::InvalidInput;
    std::vector<std::string> folderNames;
#ifdef _WIN32
    const NativePath pattern = joinNativePath(root, "auto-*");
    WIN32_FIND_DATAW entry;
    HANDLE search = FindFirstFileW(pattern.c_str(), &entry);
    if (search != INVALID_HANDLE_VALUE) {
        do {
            if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0
                && wcscmp(entry.cFileName, L".") != 0
                && wcscmp(entry.cFileName, L"..") != 0) {
                NativePath name(entry.cFileName);
                folderNames.push_back(nativePathToUtf8(name));
            }
        } while (FindNextFileW(search, &entry));
        FindClose(search);
    } else if (GetLastError() != ERROR_FILE_NOT_FOUND) {
        return Status::FileError;
    }
#else
    DIR* directory = opendir(root.c_str());
    if (!directory) return Status::FileError;
    dirent* entry;
    while ((entry = readdir(directory)) != nullptr) {
        const std::string name(entry->d_name);
        if (name.compare(0, 5, "auto-") != 0) continue;
        const NativePath candidate = joinNativePath(root, name);
        struct stat info;
        if (stat(candidate.c_str(), &info) == 0 && S_ISDIR(info.st_mode))
            folderNames.push_back(name);
    }
    closedir(directory);
#endif
    if (folderNames.size() <= keepCount) return Status::Ok;
    std::sort(folderNames.begin(), folderNames.end());
    const std::size_t removeCount = folderNames.size() - keepCount;
    for (std::size_t i = 0; i < removeCount; ++i) {
        if (folderNames[i].compare(0, 5, "auto-") != 0) return Status::InvalidInput;
        const NativePath folder = joinNativePath(root, folderNames[i]);
        if (!removeAutoBackupFolder(folder)) return Status::FileError;
    }
    return Status::Ok;
}

void removeTemporaryFile(const NativePath& filename) {
#ifdef _WIN32
    DeleteFileW(filename.c_str());
#else
    std::remove(filename.c_str());
#endif
}

NativePath makeTemporaryName(const NativePath& filename, std::mt19937& engine) {
    std::uniform_int_distribution<unsigned long long> suffix(0, ULLONG_MAX);
    const std::string extension = ".tmp." + std::to_string(suffix(engine));
    return filename + NativePath(extension.begin(), extension.end());
}

} // namespace

Status loadFromFile(ProductList& list, const std::string& filename) {
    NativePath path;
    if (!toNativePath(filename, path)) return Status::InvalidInput;

    std::ifstream input(path.c_str(), std::ios::binary);
    if (!input.is_open()) return Status::FileError;

    std::string line;
    if (!std::getline(input, line))
        return input.bad() ? Status::FileError : Status::InvalidInput;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.size() >= 3
        && static_cast<unsigned char>(line[0]) == 0xEF
        && static_cast<unsigned char>(line[1]) == 0xBB
        && static_cast<unsigned char>(line[2]) == 0xBF) {
        line.erase(0, 3);
    }
    const bool extended=line==std::string(FILE_HEADER)+"\texpiry\tdeleted";
    if (!extended && line != FILE_HEADER) return Status::InvalidInput;

    ProductList imported;
    std::set<std::string> ids;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> fields;
        if (!splitFields(line, fields)) return Status::InvalidInput;
        

        Product product;
        if(fields.size()!=(extended?8u:6u)) return Status::InvalidInput;
        if(extended){
            product.expiry=fields[6];
            if(!validExpiry(product.expiry)||(fields[7]!="0" && fields[7]!="1")) return Status::InvalidInput;
        }
        product.id = fields[0];
        product.name = fields[1];
        product.category = fields[2]=="meat"?"肉类":fields[2];
        long long stock = 0;
        long long warningStock = 0;
        if (!parseNonNegativeInteger(fields[3], product.priceFen)
            || !parseNonNegativeInteger(fields[4], stock)
            || !parseNonNegativeInteger(fields[5], warningStock)
            || product.priceFen > MAX_PRICE_FEN
            || stock > MAX_STOCK || warningStock > MAX_STOCK) {
            return Status::InvalidInput;
        }
        product.stock = static_cast<int>(stock);
        product.warningStock = static_cast<int>(warningStock);
        if (!isValidProduct(product)) return Status::InvalidInput;
        if (!ids.insert(product.id).second) return Status::DuplicateId;
        if(extended && fields[7]=="1"){if(!imported.archive(product))return Status::InvalidInput;}
        else if(imported.count()>=MAX_PRODUCTS)return Status::CapacityExceeded;
        else if (!imported.append(product)) return Status::InvalidInput;
    }
    if (input.bad()) return Status::FileError;

    list = imported;
    return Status::Ok;
}

Status saveToFile(const ProductList& list, const std::string& filename) {
    NativePath path;
    if (list.count() < 0 || list.count() > MAX_PRODUCTS || !toNativePath(filename, path)) {
        return Status::InvalidInput;
    }

    std::set<std::string> ids;
    for (int i = 0; i < list.count(); ++i) {
        if (!isValidProduct(list.items()[i])) return Status::InvalidInput;
        if (!ids.insert(list.items()[i].id).second) return Status::DuplicateId;
    }

    std::random_device seed;
    std::mt19937 engine(seed());
    NativePath temporaryName;
    std::ofstream output;
    for (int attempt = 0; attempt < 10 && !output.is_open(); ++attempt) {
        temporaryName = makeTemporaryName(path, engine);
        std::ifstream existing(temporaryName.c_str(), std::ios::binary);
        if (existing.good()) continue;
        output.open(temporaryName.c_str(),
                    std::ios::out | std::ios::binary | std::ios::trunc);
    }
    if (!output.is_open()) return Status::FileError;

    bool extended=!list.trash().empty();
    for(const auto& p:list.items())if(!p.expiry.empty())extended=true;
    output << FILE_HEADER << (extended?"\texpiry\tdeleted":"") << '\n';
    auto writeRow=[&](const Product& p,bool deleted){
        output << p.id << '\t' << p.name << '\t' << p.category << '\t'
               << p.priceFen << '\t' << p.stock << '\t' << p.warningStock;
        if(extended) output << '\t' << p.expiry << '\t' << deleted;
        output << '\n';
    };
    for(const auto& p:list.items())writeRow(p,false);
    for(const auto& pair:list.trash())writeRow(pair.second,true);
    output.flush();
    bool writeSucceeded = output.good();
    output.close();
    writeSucceeded = writeSucceeded && !output.fail();
    if (!writeSucceeded) {
        removeTemporaryFile(temporaryName);
        return Status::FileError;
    }

    if (!replaceFile(temporaryName, path)) {
        removeTemporaryFile(temporaryName);
        return Status::FileError;
    }
    return Status::Ok;
}

Status loadHistory(std::vector<LossRequest>& requests,
                   std::vector<StockMovement>& movements,
                   const std::string& filename) {
    NativePath path;
    if (!toNativePath(filename, path)) return Status::InvalidInput;

    errno = 0;
    std::ifstream input(path.c_str(), std::ios::binary);
    if (!input.is_open()) return errno == ENOENT ? Status::NotFound : Status::FileError;

    std::string line;
    if (!std::getline(input, line))
        return input.bad() ? Status::FileError : Status::InvalidInput;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.size() >= 3
        && static_cast<unsigned char>(line[0]) == 0xEF
        && static_cast<unsigned char>(line[1]) == 0xBB
        && static_cast<unsigned char>(line[2]) == 0xBF) {
        line.erase(0, 3);
    }
    if (line != HISTORY_HEADER) return Status::InvalidInput;

    std::vector<LossRequest> loadedRequests;
    std::vector<StockMovement> loadedMovements;
    std::set<int> requestIds;
    std::set<int> movementIds;
    int previousRequestId = 0;
    int previousMovementId = 0;

    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> fields;
        if (!splitHistoryFields(line, fields)) return Status::InvalidInput;

        if (fields[0] == "REQUEST") {
            LossRequest request;
            if (!parsePositiveInt(fields[1], request.requestId)
                || request.requestId <= previousRequestId
                || !requestIds.insert(request.requestId).second
                || fields[2].empty() || containsRecordDelimiter(fields[2])
                || !parsePositiveInt(fields[3], request.quantity)
                || request.quantity > MAX_STOCK
                || isBlank(fields[4]) || containsRecordDelimiter(fields[4])
                || !parseRequestState(fields[5], request.state)
                || isBlank(fields[6]) || containsRecordDelimiter(fields[6])
                || containsRecordDelimiter(fields[7])
                || !fields[9].empty() || !fields[10].empty()
                || !fields[11].empty() || !fields[12].empty()) {
                return Status::InvalidInput;
            }
            if (request.state == LossRequestState::Pending) {
                if (!fields[7].empty() || !fields[8].empty()) return Status::InvalidInput;
            } else if (request.state == LossRequestState::Approved) {
                if (isBlank(fields[7]) || !parsePositiveInt(fields[8], request.movementId))
                    return Status::InvalidInput;
            } else {
                if (isBlank(fields[7]) || !fields[8].empty()) return Status::InvalidInput;
            }
            request.productId = fields[2];
            request.reason = fields[4];
            request.submittedAt = fields[6];
            request.reviewedAt = fields[7];
            loadedRequests.push_back(request);
            previousRequestId = request.requestId;
        } else if (fields[0] == "MOVEMENT") {
            StockMovement movement;
            int before = 0;
            int after = 0;
            int lossRequestId = 0;
            if (!parsePositiveInt(fields[1], movement.movementId)
                || movement.movementId <= previousMovementId
                || !movementIds.insert(movement.movementId).second
                || fields[2].empty() || containsRecordDelimiter(fields[2])
                || !parsePositiveInt(fields[3], movement.quantity)
                || movement.quantity > MAX_STOCK
                || containsRecordDelimiter(fields[4])
                || !fields[5].empty()
                || isBlank(fields[6]) || containsRecordDelimiter(fields[6])
                || !fields[7].empty() || !fields[8].empty()
                || !parseMovementKind(fields[9], movement.kind)) {
                return Status::InvalidInput;
            }
            long long parsedBefore = 0;
            long long parsedAfter = 0;
            long long parsedRequestId = 0;
            if (!parseNonNegativeInteger(fields[10], parsedBefore)
                || !parseNonNegativeInteger(fields[11], parsedAfter)
                || !parseNonNegativeInteger(fields[12], parsedRequestId)
                || parsedBefore > MAX_STOCK || parsedAfter > MAX_STOCK
                || parsedRequestId > INT_MAX) {
                return Status::InvalidInput;
            }
            before = static_cast<int>(parsedBefore);
            after = static_cast<int>(parsedAfter);
            lossRequestId = static_cast<int>(parsedRequestId);
            if ((movement.kind == MovementKind::StockIn
                    && (before > MAX_STOCK - movement.quantity
                        || after != before + movement.quantity || lossRequestId != 0))
                || ((movement.kind == MovementKind::StockOut
                        || movement.kind == MovementKind::WriteOff)
                    && (before < movement.quantity
                        || after != before - movement.quantity))
                || (movement.kind == MovementKind::StockOut && lossRequestId != 0)
                || (movement.kind == MovementKind::WriteOff && lossRequestId == 0)) {
                return Status::InvalidInput;
            }
            movement.productId = fields[2];
            movement.reason = fields[4];
            movement.createdAt = fields[6];
            movement.quantityBefore = before;
            movement.quantityAfter = after;
            movement.lossRequestId = lossRequestId;
            loadedMovements.push_back(movement);
            previousMovementId = movement.movementId;
        } else {
            return Status::InvalidInput;
        }
    }
    if (input.bad()) return Status::FileError;

    std::map<int, const LossRequest*> requestsById;
    for (const LossRequest& request : loadedRequests)
        requestsById[request.requestId] = &request;
    std::map<int, const StockMovement*> movementsById;
    for (const StockMovement& movement : loadedMovements)
        movementsById[movement.movementId] = &movement;
    for (const LossRequest& request : loadedRequests) {
        if (request.state == LossRequestState::Approved) {
            const auto movement = movementsById.find(request.movementId);
            if (movement == movementsById.end()
                || movement->second->kind != MovementKind::WriteOff
                || movement->second->lossRequestId != request.requestId
                || movement->second->productId != request.productId
                || movement->second->quantity != request.quantity) {
                return Status::InvalidInput;
            }
        }
    }
    for (const StockMovement& movement : loadedMovements) {
        if (movement.kind == MovementKind::WriteOff) {
            const auto request = requestsById.find(movement.lossRequestId);
            if (request == requestsById.end()
                || request->second->state != LossRequestState::Approved
                || request->second->movementId != movement.movementId) {
                return Status::InvalidInput;
            }
        }
    }

    requests.swap(loadedRequests);
    movements.swap(loadedMovements);
    return Status::Ok;
}

Status saveHistory(const std::vector<LossRequest>& requests,
                   const std::vector<StockMovement>& movements,
                   const std::string& filename) {
    NativePath path;
    if (!toNativePath(filename, path)) return Status::InvalidInput;

    std::set<int> requestIds;
    std::set<int> movementIds;
    std::map<int, const LossRequest*> requestsById;
    std::map<int, const StockMovement*> movementsById;
    int previousRequestId = 0;
    int previousMovementId = 0;
    for (const LossRequest& request : requests) {
        if (request.requestId <= previousRequestId || request.quantity < 1
            || request.quantity > MAX_STOCK || request.productId.empty()
            || isBlank(request.reason) || containsRecordDelimiter(request.productId)
            || containsRecordDelimiter(request.reason) || isBlank(request.submittedAt)
            || containsRecordDelimiter(request.submittedAt)
            || !requestIds.insert(request.requestId).second) return Status::InvalidInput;
        if (request.state == LossRequestState::Pending) {
            if (request.movementId != 0 || !request.reviewedAt.empty()) return Status::InvalidInput;
        } else if (request.state == LossRequestState::Approved) {
            if (isBlank(request.reviewedAt) || request.movementId <= 0) return Status::InvalidInput;
        } else if (request.state == LossRequestState::Rejected) {
            if (isBlank(request.reviewedAt) || request.movementId != 0) return Status::InvalidInput;
        } else {
            return Status::InvalidInput;
        }
        previousRequestId = request.requestId;
        requestsById[request.requestId] = &request;
    }
    for (const StockMovement& movement : movements) {
        if (movement.movementId <= previousMovementId || movement.quantity < 1
            || movement.quantity > MAX_STOCK || movement.quantityBefore < 0
            || movement.quantityBefore > MAX_STOCK || movement.quantityAfter < 0
            || movement.quantityAfter > MAX_STOCK || movement.productId.empty()
            || isBlank(movement.createdAt) || containsRecordDelimiter(movement.productId)
            || containsRecordDelimiter(movement.reason)
            || containsRecordDelimiter(movement.createdAt)
            || !movementIds.insert(movement.movementId).second) return Status::InvalidInput;
        if (movement.kind == MovementKind::StockIn) {
            if (movement.quantityBefore > MAX_STOCK - movement.quantity
                || movement.quantityAfter != movement.quantityBefore + movement.quantity
                || movement.lossRequestId != 0) return Status::InvalidInput;
        } else {
            if (movement.quantityBefore < movement.quantity
                || movement.quantityAfter != movement.quantityBefore - movement.quantity)
                return Status::InvalidInput;
            if (movement.kind == MovementKind::StockOut && movement.lossRequestId != 0)
                return Status::InvalidInput;
            if (movement.kind == MovementKind::WriteOff && movement.lossRequestId <= 0)
                return Status::InvalidInput;
        }
        previousMovementId = movement.movementId;
        movementsById[movement.movementId] = &movement;
    }
    for (const LossRequest& request : requests) {
        if (request.state == LossRequestState::Approved) {
            const auto movement = movementsById.find(request.movementId);
            if (movement == movementsById.end()
                || movement->second->kind != MovementKind::WriteOff
                || movement->second->lossRequestId != request.requestId
                || movement->second->productId != request.productId
                || movement->second->quantity != request.quantity) return Status::InvalidInput;
        }
    }
    for (const StockMovement& movement : movements) {
        if (movement.kind == MovementKind::WriteOff) {
            const auto request = requestsById.find(movement.lossRequestId);
            if (request == requestsById.end()
                || request->second->state != LossRequestState::Approved
                || request->second->movementId != movement.movementId) return Status::InvalidInput;
        }
    }

    std::random_device seed;
    std::mt19937 engine(seed());
    NativePath temporaryName;
    std::ofstream output;
    for (int attempt = 0; attempt < 10 && !output.is_open(); ++attempt) {
        temporaryName = makeTemporaryName(path, engine);
        std::ifstream existing(temporaryName.c_str(), std::ios::binary);
        if (existing.good()) continue;
        output.open(temporaryName.c_str(),
                    std::ios::out | std::ios::binary | std::ios::trunc);
    }
    if (!output.is_open()) return Status::FileError;

    output << HISTORY_HEADER << '\n';
    for (const LossRequest& request : requests) {
        output << "REQUEST\t" << request.requestId << '\t' << request.productId << '\t'
               << request.quantity << '\t' << request.reason << '\t'
               << requestStateName(request.state) << '\t' << request.submittedAt << '\t'
               << request.reviewedAt << '\t'
               << (request.state == LossRequestState::Approved
                       ? std::to_string(request.movementId) : std::string())
               << "\t\t\t\t\n";
    }
    for (const StockMovement& movement : movements) {
        output << "MOVEMENT\t" << movement.movementId << '\t' << movement.productId << '\t'
               << movement.quantity << '\t' << movement.reason << "\t\t"
               << movement.createdAt << "\t\t\t" << movementKindName(movement.kind) << '\t'
               << movement.quantityBefore << '\t' << movement.quantityAfter << '\t'
               << movement.lossRequestId << '\n';
    }
    output.flush();
    bool writeSucceeded = output.good();
    output.close();
    writeSucceeded = writeSucceeded && !output.fail();
    if (!writeSucceeded) {
        removeTemporaryFile(temporaryName);
        return Status::FileError;
    }
    if (!replaceFile(temporaryName, path)) {
        removeTemporaryFile(temporaryName);
        return Status::FileError;
    }
    return Status::Ok;
}

Status loadActiveInventoryPath(std::string& filename,
                               const std::string& configFilename) {
    NativePath path;
    if (!toNativePath(configFilename, path)) return Status::InvalidInput;
    errno = 0;
    std::ifstream input(path.c_str(), std::ios::binary);
    if (!input.is_open()) return errno == ENOENT ? Status::NotFound : Status::FileError;

    std::string loadedPath;
    if (!std::getline(input, loadedPath))
        return input.bad() ? Status::FileError : Status::InvalidInput;
    if (!loadedPath.empty() && loadedPath.back() == '\r') loadedPath.pop_back();
    if (loadedPath.size() >= 3
        && static_cast<unsigned char>(loadedPath[0]) == 0xEF
        && static_cast<unsigned char>(loadedPath[1]) == 0xBB
        && static_cast<unsigned char>(loadedPath[2]) == 0xBF) {
        loadedPath.erase(0, 3);
    }
    std::string extraLine;
    if (isBlank(loadedPath) || containsRecordDelimiter(loadedPath)
        || loadedPath.find('\0') != std::string::npos
        || std::getline(input, extraLine) || input.bad()) {
        return Status::InvalidInput;
    }
    filename = loadedPath;
    return Status::Ok;
}

Status saveActiveInventoryPath(const std::string& filename,
                               const std::string& configFilename) {
    NativePath path;
    if (isBlank(filename) || containsRecordDelimiter(filename)
        || filename.find('\0') != std::string::npos
        || !toNativePath(configFilename, path)) return Status::InvalidInput;

    std::random_device seed;
    std::mt19937 engine(seed());
    NativePath temporaryName;
    std::ofstream output;
    for (int attempt = 0; attempt < 10 && !output.is_open(); ++attempt) {
        temporaryName = makeTemporaryName(path, engine);
        std::ifstream existing(temporaryName.c_str(), std::ios::binary);
        if (existing.good()) continue;
        output.open(temporaryName.c_str(),
                    std::ios::out | std::ios::binary | std::ios::trunc);
    }
    if (!output.is_open()) return Status::FileError;
    output << filename << '\n';
    output.flush();
    bool writeSucceeded = output.good();
    output.close();
    writeSucceeded = writeSucceeded && !output.fail();
    if (!writeSucceeded) {
        removeTemporaryFile(temporaryName);
        return Status::FileError;
    }
    if (!replaceFile(temporaryName, path)) {
        removeTemporaryFile(temporaryName);
        return Status::FileError;
    }
    return Status::Ok;
}

Status createBackupFolder(const std::string& inventoryFilename,
                          const std::string& historyFilename,
                          const std::string& configFilename,
                          const std::string& destinationDirectory,
                          const std::string& folderPrefix,
                          std::string& createdFolder) {
    NativePath sourceInventory;
    NativePath sourceHistory;
    NativePath sourceConfig;
    NativePath destination;
    if (isBlank(inventoryFilename) || isBlank(destinationDirectory)
        || isBlank(folderPrefix) || containsRecordDelimiter(folderPrefix)
        || !toNativePath(inventoryFilename, sourceInventory)
        || !toNativePath(historyFilename, sourceHistory)
        || !toNativePath(configFilename, sourceConfig)
        || !toNativePath(destinationDirectory, destination)) return Status::InvalidInput;

    ProductList products;
    if (loadFromFile(products, inventoryFilename) != Status::Ok) return Status::FileError;
    std::vector<LossRequest> requests;
    std::vector<StockMovement> movements;
    const Status historyStatus = loadHistory(requests, movements, historyFilename);
    if (historyStatus != Status::Ok && historyStatus != Status::NotFound)
        return historyStatus;
    std::string configuredInventory;
    const Status configStatus = loadActiveInventoryPath(configuredInventory, configFilename);
    if (configStatus != Status::Ok && configStatus != Status::NotFound)
        return configStatus;
    if (configStatus == Status::Ok && configuredInventory != inventoryFilename)
        return Status::InvalidInput;

    const std::string folderName = folderPrefix + timestampForFolder();
    NativePath backupDirectory = joinNativePath(destination, folderName);
    if (backupDirectory.empty() || !makeDirectory(backupDirectory)) return Status::FileError;

    const NativePath backupInventory = joinNativePath(backupDirectory, "inventory.tsv");
    const NativePath backupHistory = joinNativePath(backupDirectory, "history.tsv");
    const NativePath backupPathConfig = joinNativePath(backupDirectory, "active_path.txt");
    const NativePath manifestPath = joinNativePath(backupDirectory, BACKUP_MANIFEST);
    if (backupInventory.empty() || backupHistory.empty() || backupPathConfig.empty()
        || manifestPath.empty() || !copyFile(sourceInventory, backupInventory))
        return Status::FileError;

    bool historyCopied = false;
    {
        std::ifstream existing(sourceHistory.c_str(), std::ios::binary);
        if (existing.is_open()) historyCopied = copyFile(sourceHistory, backupHistory);
        else historyCopied = writeEmptyHistory(backupHistory);
    }
    if (!historyCopied) return Status::FileError;

    bool pathCopied = false;
    {
        std::ifstream existing(sourceConfig.c_str(), std::ios::binary);
        if (existing.is_open()) pathCopied = copyFile(sourceConfig, backupPathConfig);
        else pathCopied = writePathFile(backupPathConfig, inventoryFilename);
    }
    if (!pathCopied) return Status::FileError;

    const NativePath payloads[] = {backupInventory, backupHistory, backupPathConfig};
    const char* const payloadNames[] = {"inventory.tsv", "history.tsv", "active_path.txt"};
    unsigned long long sizes[3];
    unsigned long long hashes[3];
    for (int i = 0; i < 3; ++i) {
        if (!fileFingerprint(payloads[i], sizes[i], hashes[i])) return Status::FileError;
    }

    std::ofstream manifest(manifestPath.c_str(), std::ios::binary | std::ios::trunc);
    if (!manifest.is_open()) return Status::FileError;
    manifest << "SUPERMARKET_BACKUP_V1\n";
    for (int i = 0; i < 3; ++i)
        manifest << payloadNames[i] << '\t' << sizes[i] << '\t'
                 << fingerprintHex(hashes[i]) << '\n';
    manifest.flush();
    bool manifestSaved = manifest.good();
    manifest.close();
    manifestSaved = manifestSaved && !manifest.fail();
    if (!manifestSaved) return Status::FileError;

    const std::string nativeFolder = nativePathToUtf8(backupDirectory);
    if (nativeFolder.empty()) return Status::FileError;
    createdFolder = nativeFolder;
    return Status::Ok;
}

Status validateBackupFolder(const std::string& backupFolder,
                            std::string& inventoryFilename) {
    NativePath directory;
    if (!toNativePath(backupFolder, directory)) return Status::InvalidInput;
    const NativePath manifestPath = joinNativePath(directory, BACKUP_MANIFEST);
    const NativePath inventoryPath = joinNativePath(directory, "inventory.tsv");
    const NativePath historyPath = joinNativePath(directory, "history.tsv");
    const NativePath configPath = joinNativePath(directory, "active_path.txt");
    if (manifestPath.empty() || inventoryPath.empty() || historyPath.empty()
        || configPath.empty()) return Status::InvalidInput;

    std::ifstream manifest(manifestPath.c_str(), std::ios::binary);
    if (!manifest.is_open()) return Status::FileError;
    std::string line;
    if (!std::getline(manifest, line) || line != "SUPERMARKET_BACKUP_V1")
        return Status::InvalidInput;
    const NativePath payloads[] = {inventoryPath, historyPath, configPath};
    const char* const payloadNames[] = {"inventory.tsv", "history.tsv", "active_path.txt"};
    for (int i = 0; i < 3; ++i) {
        if (!std::getline(manifest, line)) return Status::InvalidInput;
        std::size_t firstTab = line.find('\t');
        std::size_t secondTab = firstTab == std::string::npos
            ? firstTab : line.find('\t', firstTab + 1);
        if (firstTab == std::string::npos || secondTab == std::string::npos
            || line.find('\t', secondTab + 1) != std::string::npos
            || line.substr(0, firstTab) != payloadNames[i]) return Status::InvalidInput;
        long long expectedSize = 0;
        unsigned long long expectedHash = 0;
        if (!parseNonNegativeInteger(line.substr(firstTab + 1,
                secondTab - firstTab - 1), expectedSize)
            || !parseHex(line.substr(secondTab + 1), expectedHash)) return Status::InvalidInput;
        unsigned long long actualSize = 0;
        unsigned long long actualHash = 0;
        if (!fileFingerprint(payloads[i], actualSize, actualHash)) return Status::FileError;
        if (actualSize != static_cast<unsigned long long>(expectedSize)
            || actualHash != expectedHash) return Status::InvalidInput;
    }
    if (std::getline(manifest, line) || manifest.bad()) return Status::InvalidInput;

    const std::string inventoryPathUtf8 = nativePathToUtf8(inventoryPath);
    const std::string historyPathUtf8 = nativePathToUtf8(historyPath);
    const std::string configPathUtf8 = nativePathToUtf8(configPath);
    if (inventoryPathUtf8.empty() || historyPathUtf8.empty() || configPathUtf8.empty())
        return Status::InvalidInput;
    ProductList products;
    if (loadFromFile(products, inventoryPathUtf8) != Status::Ok)
        return Status::InvalidInput;
    std::vector<LossRequest> requests;
    std::vector<StockMovement> movements;
    if (loadHistory(requests, movements, historyPathUtf8) != Status::Ok)
        return Status::InvalidInput;
    std::string configuredInventory;
    if (loadActiveInventoryPath(configuredInventory, configPathUtf8) != Status::Ok)
        return Status::InvalidInput;
    NativePath targetPath;
    if (!toNativePath(configuredInventory, targetPath)) return Status::InvalidInput;
    inventoryFilename = configuredInventory;
    return Status::Ok;
}

Status loadAutoBackupStatus(AutoBackupStatus& status,
                            const std::string& statusFilename) {
    NativePath path;
    if (!toNativePath(statusFilename, path)) return Status::InvalidInput;
    errno = 0;
    std::ifstream input(path.c_str(), std::ios::binary);
    if (!input.is_open()) return errno == ENOENT ? Status::NotFound : Status::FileError;

    std::string header;
    AutoBackupStatus loaded;
    if (!std::getline(input, header) || header != "SUPERMARKET_AUTO_BACKUP_STATUS_V1"
        || !std::getline(input, loaded.lastAttemptDate)
        || !std::getline(input, loaded.lastAttemptAt)
        || !std::getline(input, loaded.result)
        || !std::getline(input, loaded.backupPath)
        || !std::getline(input, loaded.message)) return Status::InvalidInput;
    std::string extra;
    if (std::getline(input, extra) || input.bad()) return Status::InvalidInput;
    if (loaded.lastAttemptDate.find_first_of("\t\r\n") != std::string::npos
        || loaded.lastAttemptAt.find_first_of("\t\r\n") != std::string::npos
        || loaded.result.find_first_of("\t\r\n") != std::string::npos
        || loaded.backupPath.find_first_of("\t\r\n") != std::string::npos
        || loaded.message.find_first_of("\t\r\n") != std::string::npos
        || (loaded.result != "success" && loaded.result != "failure")) {
        return Status::InvalidInput;
    }
    status = loaded;
    return Status::Ok;
}

Status saveAutoBackupStatus(const AutoBackupStatus& status,
                            const std::string& statusFilename) {
    NativePath path;
    if (!toNativePath(statusFilename, path)) return Status::InvalidInput;
    const std::string fields[] = {
        status.lastAttemptDate, status.lastAttemptAt, status.result,
        status.backupPath, status.message
    };
    for (const std::string& field : fields) {
        if (field.find_first_of("\t\r\n") != std::string::npos)
            return Status::InvalidInput;
    }
    if (status.result != "success" && status.result != "failure")
        return Status::InvalidInput;

    std::random_device seed;
    std::mt19937 engine(seed());
    NativePath temporaryName;
    std::ofstream output;
    for (int attempt = 0; attempt < 10 && !output.is_open(); ++attempt) {
        temporaryName = makeTemporaryName(path, engine);
        std::ifstream existing(temporaryName.c_str(), std::ios::binary);
        if (existing.good()) continue;
        output.open(temporaryName.c_str(), std::ios::out | std::ios::binary | std::ios::trunc);
    }
    if (!output.is_open()) return Status::FileError;
    output << "SUPERMARKET_AUTO_BACKUP_STATUS_V1\n"
           << status.lastAttemptDate << '\n'
           << status.lastAttemptAt << '\n'
           << status.result << '\n'
           << status.backupPath << '\n'
           << status.message << '\n';
    output.flush();
    bool succeeded = output.good();
    output.close();
    succeeded = succeeded && !output.fail();
    if (!succeeded) {
        removeTemporaryFile(temporaryName);
        return Status::FileError;
    }
    if (!replaceFile(temporaryName, path)) {
        removeTemporaryFile(temporaryName);
        return Status::FileError;
    }
    return Status::Ok;
}

Status runDailyAutoBackup(const std::string& inventoryFilename,
                          const std::string& historyFilename,
                          const std::string& configFilename,
                          const std::string& backupDirectory,
                          const std::string& statusFilename,
                          AutoBackupStatus& status,
                          bool& backupCreated) {
    backupCreated = false;
    const std::string currentTime = currentDateAndTime(status.lastAttemptDate);
    const std::string currentDate = status.lastAttemptDate;
    if (currentDate == "unknown-date" || currentTime == "unknown-time")
        return Status::FileError;

    AutoBackupStatus previous;
    const Status statusLoad = loadAutoBackupStatus(previous, statusFilename);
    if (statusLoad == Status::Ok && previous.result == "success"
        && previous.lastAttemptDate == currentDate) {
        status = previous;
        return Status::Ok;
    }

    status.lastAttemptDate = currentDate;
    status.lastAttemptAt = currentTime;
    status.result = "failure";
    status.backupPath.clear();
    status.message = statusLoad != Status::Ok && statusLoad != Status::NotFound
        ? "原自动备份状态文件无法读取，本次重新执行备份。" : std::string();

    NativePath backupRoot;
    if (!toNativePath(backupDirectory, backupRoot) || !makeDirectory(backupRoot)) {
        status.message = "无法创建或访问自动备份目录";
    } else if (isBlank(inventoryFilename)) {
        status.message = "当前没有可备份的商品数据文件";
    } else {
        std::string createdFolder;
        const Status backupStatus = createBackupFolder(
            inventoryFilename, historyFilename, configFilename,
            backupDirectory, "auto-", createdFolder);
        if (backupStatus != Status::Ok) {
            status.message = "创建自动备份失败，错误代码 "
                + std::to_string(static_cast<int>(backupStatus));
        } else {
            backupCreated = true;
            status.backupPath = createdFolder;
            std::string ignoredInventory;
            const Status validationStatus = validateBackupFolder(createdFolder, ignoredInventory);
            if (validationStatus != Status::Ok) {
                status.message = "自动备份已生成，但校验失败";
            } else {
                const Status pruneStatus = pruneAutoBackupFolders(backupDirectory, 30);
                if (pruneStatus != Status::Ok) {
                    status.message = "自动备份已生成，但清理旧备份失败";
                } else {
                    status.result = "success";
                    status.message = "每日自动备份成功";
                }
            }
        }
    }
    return saveAutoBackupStatus(status, statusFilename);
}

Status generateRandomProducts(ProductList& list, int count) {
    if (list.count() < 0 || list.count() > MAX_PRODUCTS
        || count <= 0 || count > MAX_PRODUCTS) {
        return Status::InvalidInput;
    }
    if (count > MAX_PRODUCTS - list.count()) return Status::CapacityExceeded;

    std::set<std::string> ids;
    for (int i = 0; i < list.count(); ++i) {
        if (!isValidProduct(list.items()[i])) return Status::InvalidInput;
        if (!ids.insert(list.items()[i].id).second) return Status::DuplicateId;
    }

    static const char* const names[] = {
        "随机饮料", "随机食品", "随机日用品", "随机零食"
    };
    static const char* const categories[] = {"饮料", "食品", "日用品", "零食"};
    std::random_device seed;
    std::mt19937 engine(seed());
    std::uniform_int_distribution<int> nameIndex(0, 3);
    std::uniform_int_distribution<int> price(100, 100000);
    std::uniform_int_distribution<int> stock(0, 1000);
    std::uniform_int_distribution<int> warning(0, 100);
    std::uniform_int_distribution<unsigned long long> idNumber(0, 999999999999ULL);

    for(const auto& p:list.trash()) ids.insert(p.first);
    std::vector<Product> generated;
    generated.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        Product product;
        do {
            std::ostringstream id;
            id << 'R' << idNumber(engine);
            product.id = id.str();
        } while (ids.find(product.id) != ids.end());
        ids.insert(product.id);

        const int selected = nameIndex(engine);
        product.name = names[selected];
        product.category = categories[selected];
        product.priceFen = price(engine);
        product.stock = stock(engine);
        product.warningStock = warning(engine);
        generated.push_back(product);
    }

    for (const Product& product : generated) list.append(product);
    return Status::Ok;
}
