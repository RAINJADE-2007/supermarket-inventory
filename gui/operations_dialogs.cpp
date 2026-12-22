#ifndef UNICODE
#define UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <commctrl.h>

#include "operations_dialogs.h"

#include <algorithm>
#include <string>
#include <vector>

namespace {
const COLORREF panelColor = RGB(255, 255, 255);
const COLORREF inkColor = RGB(25, 27, 29);

enum { listId = 401, statusId, approveId, rejectId, closeId };

std::wstring wide(const std::string& value) {
    if (value.empty()) return {};
    const int count = MultiByteToWideChar(CP_UTF8, 0, value.data(),
        static_cast<int>(value.size()), nullptr, 0);
    if (count <= 0) return {};
    std::wstring result(static_cast<std::size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                        &result[0], count);
    return result;
}

HFONT makeFont(UINT dpi) {
    return CreateFontW(-MulDiv(15, static_cast<int>(dpi), 96), 0, 0, 0,
        FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
}

HWND createChild(HWND parent, const wchar_t* className, const wchar_t* title,
                 int id, DWORD style, DWORD exStyle = 0) {
    return CreateWindowExW(exStyle, className, title, WS_CHILD | WS_VISIBLE | style,
        0, 0, 0, 0, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr), nullptr);
}

void place(HWND control, UINT dpi, int x, int y, int width, int height) {
    MoveWindow(control, MulDiv(x, dpi, 96), MulDiv(y, dpi, 96),
        MulDiv(width, dpi, 96), MulDiv(height, dpi, 96), TRUE);
}

void setFont(HWND control, HFONT font) {
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}

void addColumn(HWND list, int index, const wchar_t* title, int width, int format = LVCFMT_LEFT) {
    LVCOLUMNW column{};
    column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
    column.pszText = const_cast<wchar_t*>(title);
    column.cx = width;
    column.fmt = format;
    ListView_InsertColumn(list, index, &column);
}

void setCell(HWND list, int row, int column, const std::wstring& value) {
    ListView_SetItemText(list, row, column, const_cast<wchar_t*>(value.c_str()));
}

int productIndex(const ProductList& products, const std::string& id) {
    int index = -1;
    return findById(products, id, index) == Status::Ok ? index : -1;
}

const wchar_t* statusText(Status status) {
    switch (status) {
        case Status::Ok: return L"操作成功。";
        case Status::NotFound: return L"找不到申请或商品。";
        case Status::DuplicateId: return L"商品编号重复。";
        case Status::InvalidInput: return L"申请状态或数据无效。";
        case Status::CapacityExceeded: return L"库存或流水数量超过上限。";
        case Status::InsufficientStock: return L"当前库存不足，无法通过报损。";
        case Status::FileError: return L"商品或历史文件保存失败。";
    }
    return L"操作失败。";
}

const wchar_t* movementLabel(MovementKind kind) {
    switch (kind) {
        case MovementKind::StockIn: return L"入库";
        case MovementKind::StockOut: return L"普通出库";
        case MovementKind::WriteOff: return L"报损出库";
    }
    return L"未知";
}

const wchar_t* lossStateLabel(LossRequestState state) {
    switch (state) {
        case LossRequestState::Pending: return L"待审核";
        case LossRequestState::Approved: return L"已通过";
        case LossRequestState::Rejected: return L"已驳回";
    }
    return L"未知";
}

Status decideAndPersist(ProductList& products, std::vector<LossRequest>& requests,
                        std::vector<StockMovement>& movements, int requestId,
                        bool approve, const std::string& inventoryPath,
                        const std::string& historyPath) {
    const ProductList oldProducts = products;
    const std::vector<LossRequest> oldRequests = requests;
    const std::vector<StockMovement> oldMovements = movements;
    Status result = approve ? approveLossRequest(products, requests, movements, requestId)
                            : rejectLossRequest(requests, requestId);
    if (result != Status::Ok) return result;

    if (approve) {
        result = saveToFile(products, inventoryPath);
        if (result != Status::Ok) {
            products = oldProducts;
            requests = oldRequests;
            movements = oldMovements;
            return result;
        }
    }
    result = saveHistory(requests, movements, historyPath);
    if (result == Status::Ok) return Status::Ok;

    bool rollbackOk = true;
    if (approve && saveToFile(oldProducts, inventoryPath) != Status::Ok) rollbackOk = false;
    if (saveHistory(oldRequests, oldMovements, historyPath) != Status::Ok) rollbackOk = false;
    products = oldProducts;
    requests = oldRequests;
    movements = oldMovements;
    if (!rollbackOk) {
        MessageBoxW(nullptr,
            L"数据文件回滚没有全部成功，请检查商品文件和库存流水文件。",
            L"数据回滚警告", MB_OK | MB_ICONERROR);
    }
    return result;
}

struct ReviewDialog {
    HWND owner;
    HINSTANCE instance;
    ProductList& products;
    std::vector<LossRequest>& requests;
    std::vector<StockMovement>& movements;
    const std::string& inventoryPath;
    const std::string& historyPath;
    HWND window = nullptr;
    HWND list = nullptr;
    HWND status = nullptr;
    HWND approve = nullptr;
    HWND reject = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    std::vector<int> rows;

    ReviewDialog(HWND parent, HINSTANCE module, ProductList& inventory,
                 std::vector<LossRequest>& lossRequests,
                 std::vector<StockMovement>& stockMovements,
                 const std::string& inventoryFile, const std::string& historyFile)
        : owner(parent), instance(module), products(inventory), requests(lossRequests),
          movements(stockMovements), inventoryPath(inventoryFile), historyPath(historyFile) {}
    ~ReviewDialog() { if (font) DeleteObject(font); }

    static INT_PTR CALLBACK proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
        ReviewDialog* self = reinterpret_cast<ReviewDialog*>(GetWindowLongPtrW(hwnd, DWLP_USER));
        if (message == WM_INITDIALOG) {
            self = reinterpret_cast<ReviewDialog*>(lp);
            self->window = hwnd;
            SetWindowLongPtrW(hwnd, DWLP_USER, reinterpret_cast<LONG_PTR>(self));
            self->initialize();
            return FALSE;
        }
        return self ? self->handle(message, wp, lp) : FALSE;
    }

    void initialize() {
        dpi = GetDpiForWindow(window);
        font = makeFont(dpi);
        SetWindowTextW(window, L"报损审核");
        list = createChild(window, WC_LISTVIEWW, L"", listId,
            LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP, WS_EX_CLIENTEDGE);
        setFont(list, font);
        ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER |
                                                 LVS_EX_GRIDLINES | LVS_EX_LABELTIP);
        ListView_SetBkColor(list, panelColor);
        ListView_SetTextColor(list, inkColor);
        ListView_SetTextBkColor(list, panelColor);
        addColumn(list, 0, L"申请号", MulDiv(70, dpi, 96), LVCFMT_RIGHT);
        addColumn(list, 1, L"商品编号", MulDiv(100, dpi, 96));
        addColumn(list, 2, L"商品名称", MulDiv(140, dpi, 96));
        addColumn(list, 3, L"数量", MulDiv(62, dpi, 96), LVCFMT_RIGHT);
        addColumn(list, 4, L"原因", MulDiv(150, dpi, 96));
        addColumn(list, 5, L"申请时间", MulDiv(145, dpi, 96));
        addColumn(list, 6, L"状态", MulDiv(80, dpi, 96));
        status = createChild(window, L"STATIC", L"", statusId, SS_LEFT | SS_CENTERIMAGE);
        approve = createChild(window, L"BUTTON", L"审核通过", approveId, BS_DEFPUSHBUTTON | WS_TABSTOP);
        reject = createChild(window, L"BUTTON", L"驳回申请", rejectId, BS_PUSHBUTTON | WS_TABSTOP);
        HWND close = createChild(window, L"BUTTON", L"关闭", closeId, BS_PUSHBUTTON | WS_TABSTOP);
        for (HWND control : {status, approve, reject, close}) setFont(control, font);
        place(list, dpi, 18, 18, 838, 385);
        place(status, dpi, 20, 414, 540, 34);
        place(approve, dpi, 560, 412, 116, 36);
        place(reject, dpi, 686, 412, 96, 36);
        place(close, dpi, 792, 412, 64, 36);
        RECT ownerRect{};
        GetWindowRect(owner, &ownerRect);
        const int width = MulDiv(874, dpi, 96);
        const int height = MulDiv(470, dpi, 96);
        SetWindowPos(window, nullptr, (ownerRect.left + ownerRect.right - width) / 2,
            (ownerRect.top + ownerRect.bottom - height) / 2,
            width, height, SWP_NOZORDER | SWP_NOACTIVATE);
        populate();
    }

    void populate() {
        rows.clear();
        for (std::size_t i = 0; i < requests.size(); ++i) rows.push_back(static_cast<int>(i));
        std::stable_sort(rows.begin(), rows.end(), [this](int a, int b) {
            const LossRequest& left = requests[a];
            const LossRequest& right = requests[b];
            if (left.state != right.state) return left.state == LossRequestState::Pending;
            return left.requestId > right.requestId;
        });
        ListView_DeleteAllItems(list);
        int row = 0;
        for (int index : rows) {
            const LossRequest& request = requests[index];
            LVITEMW item{};
            item.mask = LVIF_TEXT | LVIF_PARAM;
            item.iItem = row;
            const std::wstring id = std::to_wstring(request.requestId);
            item.pszText = const_cast<wchar_t*>(id.c_str());
            item.lParam = index;
            ListView_InsertItem(list, &item);
            const int found = productIndex(products, request.productId);
            setCell(list, row, 1, wide(request.productId));
            setCell(list, row, 2, found >= 0 ? wide(products.items()[found].name) : L"商品已不存在");
            setCell(list, row, 3, std::to_wstring(request.quantity));
            setCell(list, row, 4, wide(request.reason));
            setCell(list, row, 5, wide(request.submittedAt));
            setCell(list, row, 6, lossStateLabel(request.state));
            ++row;
        }
        SetWindowTextW(status, requests.empty() ? L"当前没有报损申请。"
            : L"待审核申请排在前面。审核通过会立即扣减库存并保存流水。");
        updateButtons();
    }

    int selectedIndex() const {
        const int row = ListView_GetNextItem(list, -1, LVNI_SELECTED);
        if (row < 0) return -1;
        LVITEMW item{};
        item.mask = LVIF_PARAM;
        item.iItem = row;
        if (!ListView_GetItem(list, &item)) return -1;
        const int index = static_cast<int>(item.lParam);
        return index >= 0 && index < static_cast<int>(requests.size()) ? index : -1;
    }

    void updateButtons() {
        const int index = selectedIndex();
        const bool pending = index >= 0 && requests[index].state == LossRequestState::Pending;
        EnableWindow(approve, pending);
        EnableWindow(reject, pending);
    }

    void review(bool allow) {
        const int index = selectedIndex();
        if (index < 0 || requests[index].state != LossRequestState::Pending) return;
        const LossRequest request = requests[index];
        std::wstring prompt = allow ? L"通过报损申请 " : L"驳回报损申请 ";
        prompt += std::to_wstring(request.requestId) + L"？\n商品 " + wide(request.productId) +
                  L"，数量 " + std::to_wstring(request.quantity);
        const int found = productIndex(products, request.productId);
        if (allow && found >= 0) {
            prompt += L"\n当前库存 " + std::to_wstring(products.items()[found].stock);
            if (products.items()[found].stock >= request.quantity)
                prompt += L"，审核后库存 " + std::to_wstring(products.items()[found].stock - request.quantity);
        }
        if (MessageBoxW(window, prompt.c_str(), L"确认报损审核",
            MB_YESNO | MB_DEFBUTTON2 | (allow ? MB_ICONWARNING : MB_ICONQUESTION)) != IDYES) return;
        const Status result = decideAndPersist(products, requests, movements, request.requestId,
            allow, inventoryPath, historyPath);
        if (result != Status::Ok) {
            SetWindowTextW(status, statusText(result));
            MessageBoxW(window, statusText(result), L"审核未保存", MB_OK | MB_ICONWARNING);
            return;
        }
        SetWindowTextW(status, allow ? L"报损已通过，库存与流水已保存。"
                                     : L"报损已驳回，审核记录已保存。");
        populate();
    }

    INT_PTR handle(UINT message, WPARAM wp, LPARAM lp) {
        if (message == WM_COMMAND) {
            switch (LOWORD(wp)) {
                case approveId: review(true); return TRUE;
                case rejectId: review(false); return TRUE;
                case closeId: EndDialog(window, IDOK); return TRUE;
            }
        }
        if (message == WM_NOTIFY) {
            const NMHDR& header = *reinterpret_cast<const NMHDR*>(lp);
            if (header.hwndFrom == list && header.code == LVN_ITEMCHANGED) updateButtons();
        }
        if (message == WM_CLOSE) {
            EndDialog(window, IDCANCEL);
            return TRUE;
        }
        return FALSE;
    }
};

struct HistoryDialog {
    HWND owner;
    const ProductList& products;
    const std::vector<StockMovement>& movements;
    HWND window = nullptr;
    HWND list = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;

    HistoryDialog(HWND parent, const ProductList& inventory,
                  const std::vector<StockMovement>& stockMovements)
        : owner(parent), products(inventory), movements(stockMovements) {}
    ~HistoryDialog() { if (font) DeleteObject(font); }

    static INT_PTR CALLBACK proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
        HistoryDialog* self = reinterpret_cast<HistoryDialog*>(GetWindowLongPtrW(hwnd, DWLP_USER));
        if (message == WM_INITDIALOG) {
            self = reinterpret_cast<HistoryDialog*>(lp);
            self->window = hwnd;
            SetWindowLongPtrW(hwnd, DWLP_USER, reinterpret_cast<LONG_PTR>(self));
            self->initialize();
            return FALSE;
        }
        if (self && message == WM_COMMAND && LOWORD(wp) == closeId) {
            EndDialog(hwnd, IDOK);
            return TRUE;
        }
        if (message == WM_CLOSE) {
            EndDialog(hwnd, IDCANCEL);
            return TRUE;
        }
        return FALSE;
    }

    void initialize() {
        dpi = GetDpiForWindow(window);
        font = makeFont(dpi);
        SetWindowTextW(window, L"库存流水");
        list = createChild(window, WC_LISTVIEWW, L"", listId,
            LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP, WS_EX_CLIENTEDGE);
        setFont(list, font);
        ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER |
                                                 LVS_EX_GRIDLINES | LVS_EX_LABELTIP);
        ListView_SetBkColor(list, panelColor);
        ListView_SetTextColor(list, inkColor);
        ListView_SetTextBkColor(list, panelColor);
        addColumn(list, 0, L"流水号", MulDiv(68, dpi, 96), LVCFMT_RIGHT);
        addColumn(list, 1, L"时间", MulDiv(145, dpi, 96));
        addColumn(list, 2, L"商品编号", MulDiv(90, dpi, 96));
        addColumn(list, 3, L"商品名称", MulDiv(126, dpi, 96));
        addColumn(list, 4, L"类型", MulDiv(82, dpi, 96));
        addColumn(list, 5, L"变化", MulDiv(62, dpi, 96), LVCFMT_RIGHT);
        addColumn(list, 6, L"变动前", MulDiv(62, dpi, 96), LVCFMT_RIGHT);
        addColumn(list, 7, L"变动后", MulDiv(62, dpi, 96), LVCFMT_RIGHT);
        addColumn(list, 8, L"报损申请", MulDiv(76, dpi, 96), LVCFMT_RIGHT);
        HWND close = createChild(window, L"BUTTON", L"关闭", closeId, BS_DEFPUSHBUTTON | WS_TABSTOP);
        setFont(close, font);
        place(list, dpi, 18, 18, 838, 385);
        place(close, dpi, 784, 414, 72, 36);
        RECT ownerRect{};
        GetWindowRect(owner, &ownerRect);
        const int width = MulDiv(874, dpi, 96);
        const int height = MulDiv(470, dpi, 96);
        SetWindowPos(window, nullptr, (ownerRect.left + ownerRect.right - width) / 2,
            (ownerRect.top + ownerRect.bottom - height) / 2, width, height,
            SWP_NOZORDER | SWP_NOACTIVATE);
        populate();
    }

    void populate() {
        std::vector<const StockMovement*> sorted;
        for (const StockMovement& movement : movements) sorted.push_back(&movement);
        std::sort(sorted.begin(), sorted.end(), [](const StockMovement* a, const StockMovement* b) {
            return a->movementId > b->movementId;
        });
        int row = 0;
        for (const StockMovement* movement : sorted) {
            LVITEMW item{};
            item.mask = LVIF_TEXT;
            item.iItem = row;
            const std::wstring id = std::to_wstring(movement->movementId);
            item.pszText = const_cast<wchar_t*>(id.c_str());
            ListView_InsertItem(list, &item);
            const int found = productIndex(products, movement->productId);
            setCell(list, row, 1, wide(movement->createdAt));
            setCell(list, row, 2, wide(movement->productId));
            setCell(list, row, 3, found >= 0 ? wide(products.items()[found].name) : L"商品已不存在");
            setCell(list, row, 4, movement->reason=="库存盘点"? L"盘点":movementLabel(movement->kind));
            setCell(list, row, 5, (movement->quantityAfter>movement->quantityBefore?L"+":L"")+std::to_wstring(movement->quantityAfter-movement->quantityBefore));
            setCell(list, row, 6, std::to_wstring(movement->quantityBefore));
            setCell(list, row, 7, std::to_wstring(movement->quantityAfter));
            setCell(list, row, 8, movement->lossRequestId == 0
                ? L"—" : std::to_wstring(movement->lossRequestId));
            ++row;
        }
        if (sorted.empty()) {
            LVITEMW item{};
            item.mask = LVIF_TEXT;
            item.iItem = 0;
            item.pszText = const_cast<wchar_t*>(L"当前没有库存流水");
            ListView_InsertItem(list, &item);
        }
    }
};

template <typename Context>
INT_PTR showDialog(HWND owner, HINSTANCE instance, Context& context,
                   DLGPROC procedure, int width, int height) {
    struct DialogTemplate {
        DLGTEMPLATE dialog;
        WORD menu;
        WORD windowClass;
        WORD caption;
    } definition{};
    definition.dialog.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    definition.dialog.dwExtendedStyle = WS_EX_DLGMODALFRAME;
    definition.dialog.cx = static_cast<short>(width * 3 / 5);
    definition.dialog.cy = static_cast<short>(height * 3 / 5);
    return DialogBoxIndirectParamW(instance, &definition.dialog, owner, procedure,
                                   reinterpret_cast<LPARAM>(&context));
}
} // namespace

bool showWriteOffReviewDialog(HWND owner, HINSTANCE instance,
                              ProductList& products,
                              std::vector<LossRequest>& requests,
                              std::vector<StockMovement>& movements,
                              const std::string& inventoryFilename,
                              const std::string& historyFilename) {
    ReviewDialog dialog(owner, instance, products, requests, movements,
                        inventoryFilename, historyFilename);
    return showDialog(owner, instance, dialog, ReviewDialog::proc, 874, 470) == IDOK;
}

bool showMovementHistoryDialog(HWND owner, HINSTANCE instance,
                               const ProductList& products,
                               const std::vector<LossRequest>& requests,
                               const std::vector<StockMovement>& movements) {
    (void)requests;
    HistoryDialog dialog(owner, products, movements);
    return showDialog(owner, instance, dialog, HistoryDialog::proc, 874, 470) == IDOK;
}
