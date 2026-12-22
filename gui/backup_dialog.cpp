#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include "backup_dialog.h"

#include <commdlg.h>
#include <shlobj.h>

#include <algorithm>
#include <array>

namespace {

const COLORREF dialogCanvas = RGB(218, 221, 224);
const COLORREF dialogWhite = RGB(255, 255, 255);
const COLORREF dialogInk = RGB(25, 27, 29);
const COLORREF dialogMuted = RGB(80, 88, 92);
const COLORREF dialogAccent = RGB(255, 200, 0);
const COLORREF dialogDanger = RGB(179, 18, 27);

std::wstring toWide(const std::string& value);

bool snapshotTargetFile(const std::string& targetPath, std::wstring& snapshotPath,
                        bool& targetExisted) {
    const std::wstring target = toWide(targetPath);
    if (target.empty()) return false;
    const DWORD attributes = GetFileAttributesW(target.c_str());
    targetExisted = attributes != INVALID_FILE_ATTRIBUTES;
    if (!targetExisted) {
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) return false;

    snapshotPath = target + L".restore-rollback-" + std::to_wstring(GetTickCount64()) + L".tmp";
    return CopyFileW(target.c_str(), snapshotPath.c_str(), TRUE) != FALSE;
}

bool restoreTargetFile(const std::string& targetPath, const std::wstring& snapshotPath,
                       bool targetExisted) {
    const std::wstring target = toWide(targetPath);
    if (target.empty()) return false;
    if (!targetExisted) {
        if (DeleteFileW(target.c_str())) return true;
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    if (snapshotPath.empty()) return false;
    if (MoveFileExW(snapshotPath.c_str(), target.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    if (!CopyFileW(snapshotPath.c_str(), target.c_str(), FALSE)) return false;
    return DeleteFileW(snapshotPath.c_str()) != FALSE;
}

enum DialogControlId {
    statusTextId = 500,
    backupButtonId,
    validateButtonId,
    restoreButtonId,
    closeButtonId
};

std::wstring toWide(const std::string& value) {
    if (value.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        value.c_str(), -1, nullptr, 0);
    if (length <= 1) return {};
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.c_str(), -1,
        &result[0], length) == 0) return {};
    result.pop_back();
    return result;
}

std::string toUtf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
        value.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (length <= 1) return {};
    std::string result(static_cast<std::size_t>(length), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.c_str(), -1,
        &result[0], length, nullptr, nullptr) == 0) return {};
    result.pop_back();
    return result;
}

std::string joinPath(const std::string& directory, const std::string& filename) {
    if (directory.empty()) return filename;
    const char last = directory.back();
    return directory + ((last == '/' || last == '\\') ? "" : "\\") + filename;
}

std::string parentDirectory(const std::string& path) {
    const std::size_t separator = path.find_last_of("/\\");
    if (separator == std::string::npos) return ".";
    if (separator == 0) return path.substr(0, 1);
    return path.substr(0, separator);
}

const wchar_t* statusMessage(Status status) {
    switch (status) {
        case Status::Ok: return L"操作成功。";
        case Status::NotFound: return L"找不到指定的数据或备份。";
        case Status::DuplicateId: return L"数据中存在重复商品编号。";
        case Status::InvalidInput: return L"备份内容无效或完整性校验失败。";
        case Status::CapacityExceeded: return L"数据超过系统容量限制。";
        case Status::InsufficientStock: return L"库存不足，无法完成操作。";
        case Status::FileError: return L"文件读写失败，请检查路径、权限和磁盘空间。";
    }
    return L"操作失败。";
}

std::wstring backupSummary(const AutoBackupStatus& status) {
    if (status.lastAttemptAt.empty()) return L"自动备份尚无执行记录。";
    std::wstring result = L"最近自动备份\n时间  " + toWide(status.lastAttemptAt)
        + L"\n结果  " + (status.result == "success" ? L"成功" : L"失败");
    if (!status.backupPath.empty()) result += L"\n位置  " + toWide(status.backupPath);
    if (!status.message.empty()) result += L"\n说明  " + toWide(status.message);
    return result;
}

std::string chooseDirectory(HWND owner, const wchar_t* title) {
    BROWSEINFOW browser{};
    browser.hwndOwner = owner;
    browser.lpszTitle = title;
    browser.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE selected = SHBrowseForFolderW(&browser);
    if (!selected) return {};
    std::array<wchar_t, MAX_PATH * 4> path{};
    const bool copied = SHGetPathFromIDListW(selected, path.data()) != FALSE;
    CoTaskMemFree(selected);
    return copied ? toUtf8(path.data()) : std::string();
}

std::string chooseBackupFolder(HWND owner, const wchar_t* title) {
    return chooseDirectory(owner, title);
}

bool confirmRestore(HWND owner, const std::string& targetPath) {
    const std::wstring message = L"将覆盖商品文件\n" + toWide(targetPath)
        + L"\n\n并替换库存流水与商品路径配置。\n恢复前会先创建当前数据备份。\n\n继续恢复吗？";
    return MessageBoxW(owner, message.c_str(), L"确认恢复备份",
                       MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES;
}

bool restoreBackup(const std::string& selectedFolder,
                   std::string& currentInventoryPath,
                   const std::string& historyPath,
                   const std::string& pathConfigPath,
                   ProductList& products,
                   std::vector<LossRequest>& requests,
                   std::vector<StockMovement>& movements,
                   HWND owner) {
    std::string targetInventoryPath;
    Status status = validateBackupFolder(selectedFolder, targetInventoryPath);
    if (status != Status::Ok) {
        MessageBoxW(owner, statusMessage(status), L"备份校验失败", MB_ICONWARNING);
        return false;
    }
    if (!confirmRestore(owner, targetInventoryPath)) return false;

    ProductList restoredProducts;
    std::vector<LossRequest> restoredRequests;
    std::vector<StockMovement> restoredMovements;
    status = loadFromFile(restoredProducts, joinPath(selectedFolder, "inventory.tsv"));
    if (status == Status::Ok) {
        status = loadHistory(restoredRequests, restoredMovements,
                             joinPath(selectedFolder, "history.tsv"));
    }
    if (status != Status::Ok) {
        MessageBoxW(owner, statusMessage(status), L"恢复准备失败", MB_ICONWARNING);
        return false;
    }

    const ProductList previousProducts = products;
    const std::vector<LossRequest> previousRequests = requests;
    const std::vector<StockMovement> previousMovements = movements;
    std::string safetyFolder;
    status = createBackupFolder(currentInventoryPath, historyPath, pathConfigPath,
        parentDirectory(selectedFolder), "pre-restore-", safetyFolder);
    if (status != Status::Ok) {
        MessageBoxW(owner, L"恢复前备份未能完成，因此没有更改当前数据。",
                    L"恢复已取消", MB_ICONWARNING);
        return false;
    }

    std::wstring targetSnapshot;
    bool targetExisted = false;
    if (!snapshotTargetFile(targetInventoryPath, targetSnapshot, targetExisted)) {
        MessageBoxW(owner, L"无法为备份指定的商品文件创建恢复回滚点，因此没有更改当前数据。",
                    L"恢复已取消", MB_ICONWARNING);
        return false;
    }

    status = saveToFile(restoredProducts, targetInventoryPath);
    if (status == Status::Ok)
        status = saveHistory(restoredRequests, restoredMovements, historyPath);
    if (status == Status::Ok)
        status = saveActiveInventoryPath(targetInventoryPath, pathConfigPath);
    if (status == Status::Ok) {
        currentInventoryPath = targetInventoryPath;
        products = restoredProducts;
        requests.swap(restoredRequests);
        movements.swap(restoredMovements);
        if (targetExisted && !targetSnapshot.empty()) DeleteFileW(targetSnapshot.c_str());
        const std::wstring successMessage = L"备份恢复完成。恢复前数据保存在\n"
            + toWide(safetyFolder);
        MessageBoxW(owner, successMessage.c_str(), L"恢复完成", MB_ICONINFORMATION);
        return true;
    }

    const bool inventoryRollback = restoreTargetFile(targetInventoryPath, targetSnapshot,
                                                     targetExisted);
    const Status historyRollback = saveHistory(previousRequests, previousMovements, historyPath);
    const Status pathRollback = saveActiveInventoryPath(currentInventoryPath, pathConfigPath);
    products = previousProducts;
    requests = previousRequests;
    movements = previousMovements;

    std::wstring message = L"恢复写入失败。已尝试回滚当前文件。恢复前备份保存在\n"
        + toWide(safetyFolder) + L"\n\n" + statusMessage(status);
    if (!inventoryRollback || historyRollback != Status::Ok
        || pathRollback != Status::Ok) {
        message += L"\n\n部分文件回滚失败，请使用恢复前备份恢复。";
    }
    MessageBoxW(owner, message.c_str(), L"恢复失败", MB_ICONERROR);
    return false;
}

struct BackupDialog {
    HWND owner = nullptr;
    HINSTANCE instance = nullptr;
    std::string& inventoryPath;
    const std::string& historyPath;
    const std::string& pathConfigPath;
    const std::string& backupDirectory;
    const AutoBackupStatus& autoBackupStatus;
    ProductList& products;
    std::vector<LossRequest>& requests;
    std::vector<StockMovement>& movements;
    HWND status = nullptr;
    HFONT font = nullptr;
    HBRUSH canvasBrush = nullptr;
    HBRUSH whiteBrush = nullptr;

    BackupDialog(HWND windowOwner, HINSTANCE appInstance,
                 std::string& activeInventoryPath,
                 const std::string& activeHistoryPath,
                 const std::string& activePathConfigPath,
                 const std::string& activeBackupDirectory,
                 const AutoBackupStatus& lastAutoBackup,
                 ProductList& currentProducts,
                 std::vector<LossRequest>& currentRequests,
                 std::vector<StockMovement>& currentMovements)
        : owner(windowOwner), instance(appInstance), inventoryPath(activeInventoryPath),
          historyPath(activeHistoryPath), pathConfigPath(activePathConfigPath),
          backupDirectory(activeBackupDirectory), autoBackupStatus(lastAutoBackup),
          products(currentProducts), requests(currentRequests), movements(currentMovements) {}

    ~BackupDialog() {
        if (font) DeleteObject(font);
        if (canvasBrush) DeleteObject(canvasBrush);
        if (whiteBrush) DeleteObject(whiteBrush);
    }

    HWND createControl(HWND window, const wchar_t* type, const wchar_t* label, int id,
                       DWORD style, int x, int y, int width, int height) {
        HWND control = CreateWindowExW(0, type, label,
            WS_CHILD | WS_VISIBLE | style, x, y, width, height, window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
        if (control && font) SendMessageW(control, WM_SETFONT,
                                          reinterpret_cast<WPARAM>(font), TRUE);
        return control;
    }

    void initialize(HWND window) {
        SetWindowTextW(window, L"数据备份与恢复");
        const UINT dpi = 96;
        font = CreateFontW(-MulDiv(15, dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE,
            FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        canvasBrush = CreateSolidBrush(dialogCanvas);
        whiteBrush = CreateSolidBrush(dialogWhite);
        status = createControl(window, L"STATIC", backupSummary(autoBackupStatus).c_str(),
            statusTextId, SS_LEFT | SS_NOPREFIX, 24, 22, 520, 124);
        createControl(window, L"BUTTON", L"创建手动备份", backupButtonId,
            BS_PUSHBUTTON | WS_TABSTOP, 24, 162, 160, 40);
        createControl(window, L"BUTTON", L"校验备份", validateButtonId,
            BS_PUSHBUTTON | WS_TABSTOP, 196, 162, 145, 40);
        createControl(window, L"BUTTON", L"从备份恢复", restoreButtonId,
            BS_PUSHBUTTON | WS_TABSTOP, 353, 162, 160, 40);
        createControl(window, L"BUTTON", L"关闭", closeButtonId,
            BS_DEFPUSHBUTTON | WS_TABSTOP, 432, 225, 82, 34);
        RECT client{};
        GetClientRect(window, &client);
        const UINT currentDpi = GetDpiForWindow(window);
        const int width = MulDiv(550, currentDpi, 96);
        const int height = MulDiv(285, currentDpi, 96);
        RECT ownerBounds{};
        GetWindowRect(owner, &ownerBounds);
        SetWindowPos(window, nullptr,
            (ownerBounds.left + ownerBounds.right - width) / 2,
            (ownerBounds.top + ownerBounds.bottom - height) / 2,
            width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    }

    void setStatus(const std::wstring& message, bool failed) {
        SetWindowTextW(status, message.c_str());
        InvalidateRect(status, nullptr, TRUE);
        if (failed) MessageBeep(MB_ICONWARNING);
    }

    void createManualBackup(HWND window) {
        const std::string destination = chooseDirectory(window,
            L"选择手动备份存放目录");
        if (destination.empty()) return;
        std::string created;
        const Status result = createBackupFolder(inventoryPath, historyPath,
            pathConfigPath, destination, "backup-", created);
        if (result != Status::Ok) {
            setStatus(statusMessage(result), true);
            return;
        }
        setStatus(L"手动备份已创建并校验\n位置  " + toWide(created), false);
    }

    void validate(HWND window) {
        const std::string folder = chooseBackupFolder(window, L"选择要校验的备份文件夹");
        if (folder.empty()) return;
        std::string restoreTarget;
        const Status result = validateBackupFolder(folder, restoreTarget);
        if (result != Status::Ok) {
            setStatus(statusMessage(result), true);
            return;
        }
        ProductList checkedProducts;
        std::vector<LossRequest> checkedRequests;
        std::vector<StockMovement> checkedMovements;
        Status loadStatus = loadFromFile(checkedProducts, joinPath(folder, "inventory.tsv"));
        if (loadStatus == Status::Ok) {
            loadStatus = loadHistory(checkedRequests, checkedMovements,
                                     joinPath(folder, "history.tsv"));
        }
        if (loadStatus != Status::Ok) {
            setStatus(statusMessage(loadStatus), true);
            return;
        }
        Statistics summary;
        calculateStatistics(checkedProducts, summary);
        setStatus(L"备份校验通过\n商品种类  " + std::to_wstring(summary.productKinds)
            + L"\n报损申请  " + std::to_wstring(checkedRequests.size())
            + L"\n库存流水  " + std::to_wstring(checkedMovements.size())
            + L"\n恢复目标  " + toWide(restoreTarget), false);
    }

    void restore(HWND window) {
        const std::string folder = chooseBackupFolder(window, L"选择要恢复的备份文件夹");
        if (folder.empty()) return;
        const bool restored = restoreBackup(folder, inventoryPath, historyPath,
            pathConfigPath, products, requests, movements, window);
        if (restored) EndDialog(window, IDOK);
    }

    static INT_PTR CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
        if (message == WM_INITDIALOG) {
            auto* dialog = reinterpret_cast<BackupDialog*>(lp);
            SetWindowLongPtrW(window, DWLP_USER, reinterpret_cast<LONG_PTR>(dialog));
            dialog->initialize(window);
            return TRUE;
        }
        auto* dialog = reinterpret_cast<BackupDialog*>(GetWindowLongPtrW(window, DWLP_USER));
        if (!dialog) return FALSE;
        if (message == WM_CTLCOLORDLG) {
            return reinterpret_cast<INT_PTR>(dialog->canvasBrush);
        }
        if (message == WM_CTLCOLORSTATIC) {
            HDC dc = reinterpret_cast<HDC>(wp);
            SetTextColor(dc, dialogMuted);
            SetBkColor(dc, dialogCanvas);
            return reinterpret_cast<INT_PTR>(dialog->canvasBrush);
        }
        if (message == WM_COMMAND) {
            switch (LOWORD(wp)) {
                case backupButtonId: dialog->createManualBackup(window); return TRUE;
                case validateButtonId: dialog->validate(window); return TRUE;
                case restoreButtonId: dialog->restore(window); return TRUE;
                case closeButtonId:
                case IDCANCEL:
                    EndDialog(window, IDCANCEL);
                    return TRUE;
            }
        }
        return FALSE;
    }

    bool show() {
        struct DialogTemplate {
            DLGTEMPLATE dialog;
            WORD menu;
            WORD windowClass;
            WORD caption;
        } layout{};
        layout.dialog.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
        layout.dialog.cx = 550;
        layout.dialog.cy = 285;
        return DialogBoxIndirectParamW(instance, &layout.dialog, owner, procedure,
            reinterpret_cast<LPARAM>(this)) == IDOK;
    }
};

} // namespace

bool showBackupManagementDialog(HWND owner, HINSTANCE instance,
                                std::string& inventoryPath,
                                const std::string& historyPath,
                                const std::string& pathConfigPath,
                                const std::string& backupDirectory,
                                const AutoBackupStatus& autoBackupStatus,
                                ProductList& products,
                                std::vector<LossRequest>& requests,
                                std::vector<StockMovement>& movements) {
    BackupDialog dialog(owner, instance, inventoryPath, historyPath, pathConfigPath,
        backupDirectory, autoBackupStatus, products, requests, movements);
    return dialog.show();
}
