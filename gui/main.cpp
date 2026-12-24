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
#include <windows.h>
#include <bcrypt.h>
#include <chrono>
#include "python_path.h"
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>

#include "surface.h"
#include "inventory.h"
#include "experiments.h"
#include "operations_dialogs.h"
#include "backup_dialog.h"
#include "persistence.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

const COLORREF canvas = RGB(218, 221, 224);
const COLORREF sidebarBase = RGB(25, 27, 29);
const COLORREF panelBase = RGB(255, 255, 255);
const COLORREF tableBase = RGB(255, 255, 255);
const COLORREF tableStripe = RGB(242, 243, 244);
const COLORREF tableHeader = RGB(255, 255, 255);
const COLORREF ink = RGB(25, 27, 29);
const COLORREF muted = RGB(80, 88, 92);
const COLORREF border = RGB(25, 27, 29);
const COLORREF accent = RGB(255, 200, 0);
const COLORREF amber = RGB(255, 200, 0);
const COLORREF danger = RGB(179, 18, 27);
const COLORREF sideInk = RGB(241, 243, 244);
const COLORREF sideMuted = RGB(164, 174, 180);
const COLORREF chartTrack = RGB(225, 229, 230);
const COLORREF chartColors[] = {RGB(25, 27, 29), RGB(255, 200, 0),
                              RGB(80, 88, 92), RGB(179, 18, 27)};
constexpr UINT_PTR reflectionTimer = 1;

enum ControlId {
    overview = 101, products, alerts, reports,
    importFile, saveFile, sampleFile, addItem, editItem, receiveStock, issueStock,
    randomItems, searchField, categoryField, inventoryTable,
    writeOffItem, reviewWriteOffs, movementHistory, backupManagement,
    writeOffPage, movementPage, backupPage, labPage, labFirst, labSort, labGroup, labRestock, labMemory, labReset, labRun, labSource, labSize, labRepeat, labHits
};

const wchar_t* const windowClass = L"SupermarketInventoryDashboard";

float easeOutCubic(float value) {
    const float remaining = 1.0f - std::max(0.0f, std::min(1.0f, value));
    return 1.0f - remaining * remaining * remaining;
}

std::wstring wide(const std::string& input) {
    if (input.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, input.data(),
                                         static_cast<int>(input.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), &result[0], size);
    return result;
}

std::string utf8(const std::wstring& input) {
    if (input.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, input.data(),
                                         static_cast<int>(input.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), &result[0], size,
                        nullptr, nullptr);
    return result;
}

std::wstring readText(HWND control) {
    const int size = GetWindowTextLengthW(control);
    std::wstring text(size + 1, L'\0');
    text.resize(GetWindowTextW(control, &text[0], size + 1));
    return text;
}

bool readInteger(HWND control, long long maximum, long long& value) {
    std::wistringstream stream(readText(control));
    if (!(stream >> value) || value < 0 || value > maximum) return false;
    stream >> std::ws;
    return stream.eof();
}

const wchar_t* statusText(Status status) {
    switch (status) {
        case Status::Ok: return L"操作成功";
        case Status::NotFound: return L"找不到该商品。";
        case Status::DuplicateId: return L"商品编号已存在，请换一个编号。";
        case Status::InvalidInput: return L"输入或文件内容无效，请检查字段与数值范围。";
        case Status::CapacityExceeded: return L"商品表容量或库存数量超过上限。";
        case Status::InsufficientStock: return L"当前库存不足，无法出库。";
        case Status::FileError: return L"无法打开、读取、写入或替换该文件。";
    }
    return L"操作失败。";
}

std::wstring number(long long value) {
    std::wstring text = std::to_wstring(value);
    for (int position = static_cast<int>(text.size()) - 3; position > 0; position -= 3) {
        text.insert(position, 1, L',');
    }
    return text;
}

std::wstring money(long long fen, bool symbol = true) {
    const std::wstring decimals = std::to_wstring(fen % 100 + 100).substr(1);
    return (symbol ? L"¥ " : L"") + number(fen / 100) + L"." + decimals;
}

RECT area(int x, int y, int width, int height) {
    return {x, y, x + width, y + height};
}

struct Scale {
    UINT dpi = 96;

    int pixels(int value) const { return MulDiv(value, dpi, 96); }
    int logical(int value) const { return MulDiv(value, 96, dpi); }

    RECT rect(const RECT& bounds) const {
        return {pixels(bounds.left), pixels(bounds.top), pixels(bounds.right), pixels(bounds.bottom)};
    }

    void place(HWND control, int x, int y, int width, int height) const {
        const RECT bounds = rect(area(x, y, width, height));
        MoveWindow(control, bounds.left, bounds.top, bounds.right - bounds.left,
                   bounds.bottom - bounds.top, FALSE);
    }

    void map(HDC dc) const {
        SetMapMode(dc, MM_ANISOTROPIC);
        SetWindowExtEx(dc, 96, 96, nullptr);
        SetViewportExtEx(dc, dpi, dpi, nullptr);
    }
};

HFONT font(int pixels, int weight = FW_NORMAL, const wchar_t* name = L"Microsoft YaHei UI") {
    return CreateFontW(-pixels, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH, name);
}

void fill(HDC dc, const RECT& bounds, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &bounds, brush);
    DeleteObject(brush);
}

void styleTitleBar(HWND window) {
    // These DWM attributes are absent from older MinGW headers.
    constexpr DWORD immersiveDarkMode = 20;
    constexpr DWORD captionColor = 35;
    constexpr DWORD textColor = 36;
    const BOOL light = FALSE;
    DwmSetWindowAttribute(window, immersiveDarkMode, &light, sizeof(light));
    DwmSetWindowAttribute(window, captionColor, &canvas, sizeof(canvas));
    DwmSetWindowAttribute(window, textColor, &ink, sizeof(ink));
}

void text(HDC dc, RECT bounds, const std::wstring& value, HFONT type, COLORREF color,
          UINT alignment = DT_LEFT) {
    HGDIOBJ previous = SelectObject(dc, type);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, value.c_str(), -1, &bounds,
              alignment | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, previous);
}

HWND child(HWND owner, const wchar_t* type, const wchar_t* title, int id, DWORD style = 0,
           DWORD extendedStyle = 0) {
    return CreateWindowExW(extendedStyle, type, title, WS_CHILD | WS_VISIBLE | style,
                           0, 0, 0, 0, owner, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                           GetModuleHandleW(nullptr), nullptr);
}

#include "tools.inc"
struct Form {
    enum Mode { Add, Edit, Receive, Issue, Random, WriteOff };
    Mode mode;
    ProductList& list;
    Product product;
    HFONT type;
    Scale scale;
    std::array<HWND, 7> fields{};
    HWND error = nullptr;
    HBRUSH background = CreateSolidBrush(canvas);
    HBRUSH fieldBackground = CreateSolidBrush(tableBase);
    std::function<Status(MovementKind, int)> recordMovement;
    std::function<Status(int, const std::string&)> submitLossRequest;

    Form(Mode operation, ProductList& inventory, const Product& selected, UINT dpi,
         std::function<Status(MovementKind, int)> movementRecorder = {},
         std::function<Status(int, const std::string&)> lossSubmitter = {})
        : mode(operation), list(inventory), product(selected), type(font(MulDiv(15, dpi, 96))) {
        scale.dpi = dpi;
        recordMovement = std::move(movementRecorder);
        submitLossRequest = std::move(lossSubmitter);
    }

    ~Form() {
        DeleteObject(type);
        DeleteObject(background);
        DeleteObject(fieldBackground);
    }

    const wchar_t* title() const {
        switch (mode) {
            case Add: return L"新增商品";
            case Edit: return L"修改商品";
            case Receive: return L"商品入库";
            case Issue: return L"商品出库";
            case Random: return L"随机生成商品";
            case WriteOff: return L"申请报损";
        }
        return L"";
    }

    HWND control(HWND dialog, const wchar_t* typeName, const wchar_t* label, int id, DWORD style,
                 int x, int y, int width, int height, DWORD extended = 0) {
        HWND result = child(dialog, typeName, label, id, style, extended);
        SendMessageW(result, WM_SETFONT, reinterpret_cast<WPARAM>(type), FALSE);
        scale.place(result, x, y, width, height);
        if (id >= 300 && id < 307) {
            SetWindowSubclass(result, inputProcedure, 1,
                              reinterpret_cast<DWORD_PTR>(this));
        }
        return result;
    }

    HWND choices(HWND dialog,int id,int y,std::set<std::wstring> options,const std::wstring& current){
        HWND combo=control(dialog,L"COMBOBOX",L"",id,WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWN|CBS_AUTOHSCROLL,148,y,246,220);
        for(auto& option:options) SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)option.c_str());
        SetWindowTextW(combo,current.c_str());
        return combo;
    }
    void initialize(HWND dialog) {
        SetWindowTextW(dialog, title());
        styleTitleBar(dialog);
        int y = 24;
        if (mode == Add || mode == Edit) {
            const wchar_t* labels[] = {L"商品编号", L"商品名称", L"商品类别", L"单价（分）",
                                       L"初始库存", L"预警数量"};
            const std::wstring values[] = {wide(product.id), wide(product.name), wide(product.category),
                                           std::to_wstring(product.priceFen), std::to_wstring(product.stock),
                                           std::to_wstring(product.warningStock)};
            for (int index = 0; index < 6; ++index) {
                if (mode == Edit && index == 4) continue;
                control(dialog, L"STATIC", labels[index], 0, SS_CENTERIMAGE, 24, y, 116, 32);
                const DWORD editStyle = WS_TABSTOP | ES_AUTOHSCROLL |
                    (mode == Edit && index == 0 ? ES_READONLY : 0);
                if(index==2){
                    std::set<std::wstring> options={L"饮料",L"食品",L"生鲜",L"肉类",L"日用品",L"零食",L"其他"};
                    for(auto& p:list.items())options.insert(wide(p.category));
                    fields[index]=choices(dialog,302,y,options,values[index]);
                }else fields[index] = control(dialog, L"EDIT", values[index].c_str(), 300 + index,
                                        editStyle, 148, y, 246, 32, WS_EX_CLIENTEDGE);
                y += 44;
            }
            control(dialog,L"STATIC",L"到期日（选填）",0,SS_CENTERIMAGE,24,y,124,32);
            fields[6]=control(dialog,L"EDIT",wide(product.expiry).c_str(),306,WS_TABSTOP|ES_AUTOHSCROLL,148,y,246,32,WS_EX_CLIENTEDGE);
            SendMessageW(fields[6],EM_SETCUEBANNER,TRUE,(LPARAM)L"YYYY-MM-DD");
            y+=44;
        } else {
            const std::wstring subject = mode == Random
                ? L"剩余容量 " + number(MAX_PRODUCTS - list.count()) + L" 种"
                : wide(product.id) + L"  ·  " + wide(product.name) + L"  ·  当前库存 " + number(product.stock);
            control(dialog, L"STATIC", subject.c_str(), 0, SS_CENTERIMAGE | SS_ENDELLIPSIS,
                    24, y, 370, 30);
            y += 46;
            control(dialog, L"STATIC", L"操作数量", 0, SS_CENTERIMAGE, 24, y, 116, 32);
            fields[0] = control(dialog, L"EDIT", L"1", 300, WS_TABSTOP | ES_AUTOHSCROLL,
                                148, y, 246, 32, WS_EX_CLIENTEDGE);
            y += 44;
            if (mode == WriteOff) {
                control(dialog, L"STATIC", L"报损原因", 0, SS_CENTERIMAGE,
                        24, y, 116, 32);
                fields[1]=choices(dialog,301,y,{L"破损",L"丢失",L"过期",L"变质",L"运输损坏",L"其他"},L"");
                y += 44;
            }
        }
        error = control(dialog, L"STATIC", L"", 0, 0, 24, y, 370, 42);
        control(dialog, L"BUTTON", L"取消", IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 216, y + 48, 82, 33);
        control(dialog, L"BUTTON", L"确定", IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP, 312, y + 48, 82, 33);
        RECT bounds = scale.rect(area(0, 0, 418, y + 103));
        AdjustWindowRectExForDpi(&bounds, static_cast<DWORD>(GetWindowLongPtrW(dialog, GWL_STYLE)),
                                 FALSE, static_cast<DWORD>(GetWindowLongPtrW(dialog, GWL_EXSTYLE)), scale.dpi);
        RECT owner{};
        GetWindowRect(GetParent(dialog), &owner);
        const int width = bounds.right - bounds.left;
        const int height = bounds.bottom - bounds.top;
        SetWindowPos(dialog, nullptr, (owner.left + owner.right - width) / 2,
                     (owner.top + owner.bottom - height) / 2, width, height, SWP_NOZORDER);
        const HWND first = fields[mode == Edit ? 1 : 0];
        SetFocus(first);
        SendMessageW(first, EM_SETSEL, 0, -1);
    }

    bool validateField(int index) {
        if(index==6)return validExpiry(utf8(readText(fields[6])))||reject(6,L"请按 YYYY-MM-DD 填写有效日期，或留空。");
        if (mode == Edit && index == 0) return true;
        if (mode == Add || mode == Edit) {
            if (index < 3) {
                const std::wstring value = readText(fields[index]);
                bool visible = false;
                for (wchar_t character : value) {
                    if (character == L'\t' || character == L'\r' || character == L'\n') {
                        return reject(index, L"不能包含制表符、回车或换行。\n");
                    }
                    if (character != L' ' && character != L'\f' && character != L'\v')
                        visible = true;
                }
                if (!visible) return reject(index, L"此项不能为空或只包含空白字符。\n");
                if (index == 0) {
                    int existing = -1;
                    const Status status = findById(list, utf8(value), existing);
                    if(list.trash().count(utf8(value)))return reject(index,L"此编号在回收站中，请先恢复商品。");
                    if (status == Status::Ok)
                        return reject(index, statusText(Status::DuplicateId));
                    if (status != Status::NotFound)
                        return reject(index, statusText(status));
                }
            } else {
                long long maximum = index == 3 ? MAX_PRICE_FEN : MAX_STOCK;
                const std::wstring label = index == 3 ? L"单价" :
                    index == 4 ? L"初始库存" : L"预警数量";
                long long value = 0;
                if (!readInteger(fields[index], maximum, value)) {
                    return reject(index, label + L"请输入 0 到 " + number(maximum) + L" 之间的整数。\n");
                }
            }
        } else if (mode == WriteOff) {
            long long quantity = 0;
            if (!readInteger(fields[0], product.stock, quantity) || quantity < 1)
                return reject(0, L"报损数量请输入 1 到当前库存之间的整数。\n");
            const std::wstring reason = readText(fields[1]);
            bool hasText = false;
            for (wchar_t character : reason) {
                if (character == L'\t' || character == L'\r' || character == L'\n')
                    return reject(1, L"报损原因不能包含制表符、回车或换行。\n");
                if (character != L' ' && character != L'\f' && character != L'\v')
                    hasText = true;
            }
            if (!hasText) return reject(1, L"请填写报损原因。\n");
        } else {
            long long maximum = MAX_STOCK;
            if (mode == Receive) maximum = MAX_STOCK - product.stock;
            if (mode == Issue || mode == WriteOff) maximum = product.stock;
            if (mode == Random) maximum = std::min(MAX_PRODUCTS, MAX_PRODUCTS - list.count());
            long long value = 0;
            if (maximum < 1) {
                const std::wstring reason = mode == Random
                    ? L"商品表已满，无法继续生成商品。\n"
                    : mode == Issue ? L"当前库存为 0，无法出库。\n"
                                    : L"库存已达上限，无法继续入库。\n";
                return reject(index, reason);
            }
            if (!readInteger(fields[index], maximum, value) || value < 1) {
                const std::wstring label = mode == Random ? L"生成数量" :
                    mode == Issue ? L"出库数量" : mode == WriteOff ? L"报损数量" : L"入库数量";
                return reject(index, label + L"请输入 1 到 " + number(maximum) + L" 之间的整数。\n");
            }
        }
        SetWindowTextW(error, L"");
        return true;
    }

    bool reject(int index, const std::wstring& message) {
        SetWindowTextW(error, message.c_str());
        SetFocus(fields[index]);
        SendMessageW(fields[index], EM_SETSEL, 0, -1);
        return false;
    }

    bool validateAll() {
        for (int index = 0; index < static_cast<int>(fields.size()); ++index) {
            if (!fields[index] || (mode == Edit && index == 0)) continue;
            if (!validateField(index)) return false;
        }
        return true;
    }

    void enterField(int index, HWND dialog) {
        if (!validateField(index)) return;
        for (int next = index + 1; next < static_cast<int>(fields.size()); ++next) {
            if (fields[next] && !(mode == Edit && next == 0)) {
                SetFocus(fields[next]);
                SendMessageW(fields[next], EM_SETSEL, 0, -1);
                return;
            }
        }
        if (submit()) EndDialog(dialog, IDOK);
    }

    bool submit() {
        if (!validateAll()) return false;
        Status status = Status::InvalidInput;
        if (mode == Add || mode == Edit) {
            long long warning = 0;
            long long stock = product.stock;
            readInteger(fields[3], MAX_PRICE_FEN, product.priceFen);
            readInteger(fields[5], MAX_STOCK, warning);
            if (mode == Add) readInteger(fields[4], MAX_STOCK, stock);
            if (mode == Add) product.id = utf8(readText(fields[0]));
            product.expiry=utf8(readText(fields[6]));
            product.name = utf8(readText(fields[1]));
            product.category = utf8(readText(fields[2]));
            product.stock = static_cast<int>(stock);
            product.warningStock = static_cast<int>(warning);
            status = mode == Add ? addProduct(list, product)
                : (list.replace(list.locate(product.id),product)?Status::Ok:Status::InvalidInput);
        } else {
            long long parsed = 0;
            readInteger(fields[0], MAX_STOCK, parsed);
            const int amount = static_cast<int>(parsed);
            if (mode == Receive && recordMovement)
                status = recordMovement(MovementKind::StockIn, amount);
            else if (mode == Issue && recordMovement)
                status = recordMovement(MovementKind::StockOut, amount);
            else if (mode == WriteOff && submitLossRequest)
                status = submitLossRequest(amount, utf8(readText(fields[1])));
            else if (mode == Receive) status = stockIn(list, product.id, amount);
            else if (mode == Issue) status = stockOut(list, product.id, amount);
            if (mode == Random) status = generateRandomProducts(list, amount);
        }
        if (status == Status::Ok) return true;
        SetWindowTextW(error, statusText(status));
        return false;
    }

    static LRESULT CALLBACK inputProcedure(HWND control, UINT message, WPARAM wp, LPARAM lp,
                                           UINT_PTR subclass, DWORD_PTR reference) {
        auto* form = reinterpret_cast<Form*>(reference);
        if (message == WM_KEYDOWN && wp == VK_RETURN) {
            form->enterField(static_cast<int>(GetDlgCtrlID(control) - 300), GetParent(control));
            return 0;
        }
        if (message == WM_NCDESTROY)
            RemoveWindowSubclass(control, inputProcedure, subclass);
        return DefSubclassProc(control, message, wp, lp);
    }

    static INT_PTR CALLBACK procedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
        if (message == WM_INITDIALOG) {
            auto& form = *reinterpret_cast<Form*>(lp);
            SetWindowLongPtrW(dialog, DWLP_USER, lp);
            form.initialize(dialog);
            return FALSE;
        }
        auto* form = reinterpret_cast<Form*>(GetWindowLongPtrW(dialog, DWLP_USER));
        if (form && (message == WM_CTLCOLORDLG || message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT)) {
            HDC dc = reinterpret_cast<HDC>(wp);
            const HWND child = reinterpret_cast<HWND>(lp);
            const bool input = message == WM_CTLCOLOREDIT || child == form->fields[0];
            SetTextColor(dc, child == form->error ? amber : ink);
            SetBkColor(dc, input ? tableBase : canvas);
            return reinterpret_cast<INT_PTR>(input ? form->fieldBackground : form->background);
        }
        if (message == WM_COMMAND) {
            if (LOWORD(wp) >= 300 && LOWORD(wp) < 306 && HIWORD(wp) == EN_CHANGE && form) {
                SetWindowTextW(form->error, L"");
                return TRUE;
            }
            if (LOWORD(wp) == IDOK && form && form->submit()) EndDialog(dialog, IDOK);
            if (LOWORD(wp) == IDCANCEL) EndDialog(dialog, IDCANCEL);
            return TRUE;
        }
        return FALSE;
    }

    bool open(HWND owner, HINSTANCE instance) {
        struct Template { DLGTEMPLATE dialog; WORD menu, windowClass, caption; };
        Template layout{};
        layout.dialog.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
        layout.dialog.cx = 240;
        layout.dialog.cy = 155;
        return DialogBoxIndirectParamW(instance, &layout.dialog, owner, procedure,
                                      reinterpret_cast<LPARAM>(this)) == IDOK;
    }
};

class Dashboard {
    friend struct ShelfTest;
public:
    Dashboard() = default;
    HANDLE animationTimer() const {return animating?frameTimer:nullptr;}
    void tick(){ if(animating) animate(); }
    ~Dashboard() {
        cancelLab=true;if(task.valid())task.wait();
        if(frameTimer)CloseHandle(frameTimer);
        for (HFONT type : {regular, strong, icon, controlsFont}) {
            DeleteObject(type);
        }
        if (rowSpacing) ImageList_Destroy(rowSpacing);
        DeleteObject(inputBrush);
    }

    HWND create(HINSTANCE instance, int show) {
        appInstance = instance;
        WNDCLASSW window{};
        window.lpfnWndProc = dispatch;
        window.hInstance = instance;
        window.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        window.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        window.lpszClassName = windowClass;
        if (!RegisterClassW(&window)) return nullptr;
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &monitor);
        const RECT desktop = monitor.rcWork;
        scale.dpi = GetDpiForSystem();
        const int windowWidth = std::min(scale.pixels(1270), static_cast<int>(desktop.right - desktop.left));
        const int windowHeight = std::min(scale.pixels(850), static_cast<int>(desktop.bottom - desktop.top));
        HWND result = CreateWindowExW(0, windowClass, L"超市商品库存管理系统",
                                     WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                     (desktop.left + desktop.right - windowWidth) / 2,
                                     (desktop.top + desktop.bottom - windowHeight) / 2,
                                     windowWidth, windowHeight, nullptr, nullptr, instance, this);
        if (!result) return nullptr;
        styleTitleBar(result);
        ShowWindow(result, show);
        UpdateWindow(result);
        return result;
    }

private:
    static constexpr int rail = 248;
    static constexpr int gutter = 24;
    static constexpr int footer = 32;
    static constexpr int cardTextPadding = 12;
    HWND window = nullptr;
    HINSTANCE appInstance = nullptr;
    std::array<HWND, labHits + 1> controls{};
    HFONT regular = font(15);
    HFONT strong = font(16, FW_SEMIBOLD);
    HFONT icon = font(17, FW_NORMAL, L"Segoe MDL2 Assets");
    HFONT controlsFont = nullptr;
    HIMAGELIST rowSpacing = nullptr;
    HBRUSH inputBrush = CreateSolidBrush(tableBase);
    Scale scale;
    InventorySurface surface;
    float pointerX = 0, pointerY = 0;
    std::array<float, 5> cardHover{};
    std::array<float, 2> panelHover{};
    int hoveredCard = -1;
    int hoveredPanel = -1;
    int selectedHealth = -1;
    using FrameClock=std::chrono::steady_clock;
    FrameClock::time_point lastFrame{};
    // CREATE_WAITABLE_TIMER_HIGH_RESOLUTION is supported since Windows 10 1803.
    HANDLE frameTimer=CreateWaitableTimerExW(nullptr,nullptr,0x2,TIMER_MODIFY_STATE|SYNCHRONIZE);
    bool switching=false;
    bool trackingPointer = false;
    bool animating = false;
    float chartIntro = 1.0f;
    int width = 0;
    int height = 0;
    int page = overview;
    int sortColumn = -1;
    bool ascending = true;
    int dueSoon=0;
    bool dirty = false;
#include "actions.inc"
    ProductList list;
    std::vector<LossRequest> lossRequests;
    std::vector<StockMovement> movements;
    std::string inventoryPath;
    std::string historyPath;
    std::string inventoryPathConfig;
    std::string autoBackupDirectory;
    std::string autoBackupStatusPath;
    bool inventoryReady = false;
    bool historyReady = false;
    AutoBackupStatus autoBackupStatus;
    int lastSubmittedRequestId = 0;
    Statistics totals;
    std::vector<Product> low;
    std::vector<Product> visible;
    int outOfStockCount = 0;
    std::vector<CategoryStatistics> categories;
    std::vector<CategoryStatistics> featured;
    std::vector<std::string> filters;
    std::wstring source = L"空白商品表";
    std::wstring notice = L"就绪";

    enum CardIndex {
        amountCard = 0,
        kindsCard = 1,
        stockCard = 2,
        lowCard = 3,
        outOfStockCard = 4
    };

    struct SummaryCard {
        const wchar_t* label;
        std::wstring value;
    };

#include "shelf.inc"
#include "lab.inc"
    int left() const { return rail + gutter; }
    int bodyWidth() const { return width - left() - gutter; }
    int cardHeight() const { return height < 690 ? 106 : 126; }
    int cardTop() const { return 168; }
    bool showCards() const { return page == overview; }
    int chartTop() const { return showCards() ? cardTop() + cardHeight() + 15 : cardTop(); }
    int chartHeight() const { return height < 690 ? 176 : 204; }
    int tableTop() const { if(page==reports)return cardTop()+shelfHeight()+15; return chartTop() + (showCharts() ? chartHeight() + 15 : 0); }
    bool showCharts() const {
        return page == overview && width >= 765 &&
               height >= (splitToolbar() && page != reports ? 645 : 600);
    }
    bool isNavigationPage(int value) const {
        return value == overview || value == products || value == alerts || value == reports
            || value == writeOffPage || value == movementPage || value == backupPage || value==labPage;
    }
    bool isOperationalPage() const {
        return page == writeOffPage || page == movementPage || page == backupPage;
    }
    bool splitToolbar() const { return bodyWidth() < 705; }
    int searchWidth() const { return std::min(238, bodyWidth() - 32 - (splitToolbar() ? 140 : 510)); }
    std::array<SummaryCard, 5> summaryCards() const {
        return {{
            {L"库存金额", money(totals.totalValueFen)},
            {L"商品种类", number(totals.productKinds)},
            {L"库存总量", number(totals.totalStock)},
            {L"低库存商品", number(low.size())},
            {L"缺货", number(outOfStockCount)}
        }};
    }

    std::array<int, 5> cardWidths() {
        const std::array<SummaryCard, 5> cards = summaryCards();
        std::array<int, 5> widths{};
        const int minimumWidth = cardHeight();
        const int gapWidth = 15 * 4;
        const int amountWidth = std::max(minimumWidth,
            surface.textWidth(cards[amountCard].value, Lettering::Figure) + cardTextPadding * 2);
        widths[amountCard] = amountWidth * 6 / 5;

        int remainingWidth = bodyWidth() - gapWidth - widths[amountCard] - minimumWidth * 4;
        remainingWidth = std::max(0, remainingWidth);

        int totalWeight = 0;
        for (std::size_t index = kindsCard; index < widths.size(); ++index) {
            widths[index] = minimumWidth;
            totalWeight += std::max(1, surface.textWidth(cards[index].value, Lettering::Figure));
        }

        int allocatedWidth = 0;
        for (std::size_t index = kindsCard; index < widths.size(); ++index) {
            const int weight = std::max(1, surface.textWidth(cards[index].value, Lettering::Figure));
            const int additionalWidth = remainingWidth * weight / totalWeight;
            widths[index] += additionalWidth;
            allocatedWidth += additionalWidth;
        }

        int unallocatedWidth = remainingWidth - allocatedWidth;
        for (std::size_t index = kindsCard; index < widths.size() && unallocatedWidth > 0; ++index) {
            ++widths[index];
            --unallocatedWidth;
        }
        for (std::size_t index = kindsCard; index < widths.size(); ++index) {
            const int reducedWidth = widths[index] * 9 / 10;
            widths[amountCard] += widths[index] - reducedWidth;
            widths[index] = reducedWidth;
        }
        return widths;
    }
    int chartWidth() const { return (bodyWidth() - 15) * 58 / 100; }
    HWND table() const { return controls[inventoryTable]; }

    RECT panelBounds(int index) const {
        if (index == 0) return area(left(), chartTop(), chartWidth(), chartHeight());
        return area(left() + chartWidth() + 15, chartTop(),
                    bodyWidth() - chartWidth() - 15, chartHeight());
    }

    static LRESULT CALLBACK dispatch(HWND handle, UINT message, WPARAM wp, LPARAM lp) {
        auto* app = reinterpret_cast<Dashboard*>(GetWindowLongPtrW(handle, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            auto* details = reinterpret_cast<CREATESTRUCTW*>(lp);
            app = static_cast<Dashboard*>(details->lpCreateParams);
            app->window = handle;
            SetWindowLongPtrW(handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        }
        return app ? app->handle(message, wp, lp) : DefWindowProcW(handle, message, wp, lp);
    }

    LRESULT handle(UINT message, WPARAM wp, LPARAM lp) {
        switch (message) {
            case WM_CREATE: scale.dpi = GetDpiForWindow(window); setup(); menus(); SetWindowTextW(window,L"超市商品库存管理系统 · 只读访客"); return 0;
            case WM_SIZE:
                if (wp != SIZE_MINIMIZED) layout();
                else {
                    stopAnimation();
                    trackingPointer = false;
                }
                return 0;
            case WM_MOUSEWHEEL:
                if(page==reports){
                    POINT pt={short(LOWORD(lp)),short(HIWORD(lp))};ScreenToClient(window,&pt);
                    int y=scale.logical(pt.y);
                    if(y>=cardTop() && y<tableTop()){
                        scrollRack(GET_WHEEL_DELTA_WPARAM(wp)>0?-1:1);return 0;
                    }
                }
                return DefWindowProcW(window,message,wp,lp);
            case WM_MOUSEMOVE:
                if(page==labPage){labMouse(scale.logical(short(LOWORD(lp))),scale.logical(short(HIWORD(lp))),false);return 0;}
                moveReflection(static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)));
                return 0;
            case WM_MOUSELEAVE:
                if(page==labPage){hoverSample=-1;trackingPointer=false;InvalidateRect(window,nullptr,FALSE);return 0;}
                hotBasket=-1;
                trackingPointer = false;
                hoveredCard = -1;
                hoveredPanel = -1;
                startAnimation();
                return 0;
            case WM_LBUTTONUP:
                if(page==labPage){labMouse(scale.logical(short(LOWORD(lp))),scale.logical(short(HIWORD(lp))),true);return 0;}
                if(page==reports){
                    chooseBasket(shelfHit(scale.logical(short(LOWORD(lp))),scale.logical(short(HIWORD(lp)))));
                    return 0;
                }
                handleHealthClick(static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)));
                return 0;
            case WM_TIMER:
                if (wp == reflectionTimer) tick();
                return 0;
            case WM_DPICHANGED: {
                scale.dpi = HIWORD(wp);
                applyControlFonts();
                const auto& bounds = *reinterpret_cast<const RECT*>(lp);
                SetWindowPos(window, nullptr, bounds.left, bounds.top, bounds.right - bounds.left,
                             bounds.bottom - bounds.top, SWP_NOZORDER | SWP_NOACTIVATE);
                layout();
                return 0;
            }
            case WM_GETMINMAXINFO: {
                auto* sizes = reinterpret_cast<MINMAXINFO*>(lp);
                MONITORINFO monitor{};
                monitor.cbSize = sizeof(monitor);
                if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
                    sizes->ptMinTrackSize = {std::min<long>(scale.pixels(790), monitor.rcWork.right - monitor.rcWork.left),
                                            std::min<long>(scale.pixels(520), monitor.rcWork.bottom - monitor.rcWork.top)};
                }
                return 0;
            }
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: paint(); return 0;
            case WM_DRAWITEM: {
                const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
                if (item.CtlID == categoryField) drawCategory(item);
                else drawButton(item);
                return TRUE;
            }
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORLISTBOX: {
                HDC dc = reinterpret_cast<HDC>(wp);
                SetTextColor(dc, ink);
                SetBkColor(dc, tableBase);
                return reinterpret_cast<LRESULT>(inputBrush);
            }
            case WM_APP+52: finishLab();return 0;
            case WM_APP+38: pending=-1; notice=L"已取消选择"; InvalidateRect(window,nullptr,FALSE); return 0;
            case WM_APP+37: if(admin && isProductPage()) openForm(Form::Mode(wp)); return 0;
            case WM_COMMAND: command(LOWORD(wp), HIWORD(wp)); return 0;
            case WM_NOTIFY: return notify(*reinterpret_cast<NMHDR*>(lp));
            case WM_CLOSE:
                if (confirmDiscard(L"退出")) DestroyWindow(window);
                return 0;
            case WM_DESTROY: stopAnimation(); PostQuitMessage(0); return 0;
            default: return DefWindowProcW(window, message, wp, lp);
        }
    }

    void setup() {
        const wchar_t* labels[] = {L"库存总览", L"商品管理", L"低库存预警", L"分类统计",
            L"导入文件", L"保存到文件", L"载入示例", L"＋ 新增商品", L"编辑", L"入库", L"出库", L"随机生成"};
        for (int id = overview; id <= randomItems; ++id) {
            controls[id] = child(window, L"BUTTON", labels[id - overview], id,
                                 BS_OWNERDRAW | WS_TABSTOP);
        }
        controls[searchField] = child(window, L"EDIT", L"", searchField, WS_TABSTOP | ES_AUTOHSCROLL);
        SendMessageW(controls[searchField], EM_SETCUEBANNER, FALSE,
                     reinterpret_cast<LPARAM>(L"搜索名称或编号"));
        controls[categoryField] = child(window, L"COMBOBOX", L"", categoryField, WS_TABSTOP |
                                        CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL);
        controls[writeOffItem] = child(window, L"BUTTON", L"报损申请", writeOffItem,
                                       BS_OWNERDRAW | WS_TABSTOP);
        controls[reviewWriteOffs] = child(window, L"BUTTON", L"报损审核", reviewWriteOffs,
                                          BS_OWNERDRAW | WS_TABSTOP);
        controls[movementHistory] = child(window, L"BUTTON", L"库存流水", movementHistory,
                                          BS_OWNERDRAW | WS_TABSTOP);
        controls[backupManagement] = child(window, L"BUTTON", L"备份与恢复", backupManagement,
                                           BS_OWNERDRAW | WS_TABSTOP);
        controls[writeOffPage] = child(window, L"BUTTON", L"报损审核", writeOffPage,
                                       BS_OWNERDRAW | WS_TABSTOP);
        controls[movementPage] = child(window, L"BUTTON", L"库存流水", movementPage,
                                       BS_OWNERDRAW | WS_TABSTOP);
        controls[backupPage] = child(window, L"BUTTON", L"备份与恢复", backupPage,
                                     BS_OWNERDRAW | WS_TABSTOP);
        initLab();
        controls[inventoryTable] = child(window, WC_LISTVIEWW, L"", inventoryTable,
                                         WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL |
                                         LVS_SHOWSELALWAYS | LVS_SHAREIMAGELISTS);
        ListView_SetExtendedListViewStyle(table(), LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER |
                                          LVS_EX_INFOTIP | LVS_EX_LABELTIP);
        ListView_SetBkColor(table(), tableBase);
        ListView_SetTextColor(table(), ink);
        ListView_SetTextBkColor(table(), tableBase);
        SetWindowSubclass(ListView_GetHeader(table()), headerPaint, 1,
                          reinterpret_cast<DWORD_PTR>(this));
        applyControlFonts();
        rebuildColumns();
        initializeData();
        refreshData(false);
    }

    void initializeData() {
        std::array<wchar_t, 32768> executable{};
        const DWORD size = GetModuleFileNameW(nullptr, executable.data(),
                                             static_cast<DWORD>(executable.size()));
        if (size == 0 || size >= executable.size()) {
            notice = L"无法定位程序数据目录";
            return;
        }
        std::wstring modulePath(executable.data(), size);
        const std::size_t slash = modulePath.find_last_of(L"\\/");
        if (slash == std::wstring::npos) {
            notice = L"无法定位程序数据目录";
            return;
        }
        const std::wstring directory = modulePath.substr(0, slash);
        SetCurrentDirectoryW(directory.c_str());
        historyPath = "库存流水.txt";
        inventoryPathConfig = "库存数据路径.txt";
        autoBackupDirectory = "backups";
        autoBackupStatusPath = "自动备份状态.txt";

        Status status = loadActiveInventoryPath(inventoryPath, inventoryPathConfig);
        if (status == Status::NotFound) inventoryPath = "库存记录.txt";
        if (status == Status::Ok || status == Status::NotFound) {
            status = loadFromFile(list, inventoryPath);
            if (status == Status::Ok) {
                inventoryReady = true;
                source = wide(inventoryPath);
                dirty = false;
            } else {
                inventoryPath.clear();
                loadSample();
                notice = L"商品数据无法载入，库存变更已停用";
            }
        } else {
            inventoryPath.clear();
            loadSample();
            notice = L"商品路径配置无效，库存变更已停用";
        }

        status = loadHistory(lossRequests, movements, historyPath);
        historyReady = status == Status::Ok || status == Status::NotFound;
        if (!historyReady) {
            notice = L"库存历史无法读取，库存变更已停用";
        }

        bool created = false;
        status = runDailyAutoBackup(inventoryReady ? inventoryPath : std::string(),
            historyPath, inventoryPathConfig, autoBackupDirectory,
            autoBackupStatusPath, autoBackupStatus, created);
        if (status != Status::Ok) {
            notice = L"自动备份状态无法保存";
        } else if (created && autoBackupStatus.result == "success") {
            notice = L"今日自动备份已完成";
        } else if (autoBackupStatus.result == "failure") {
            notice = L"自动备份失败：" + wide(autoBackupStatus.message);
        } else if (autoBackupStatus.result == "success") {
            notice = L"今日自动备份已完成";
        }
    }

    Status persistStockChange(const std::string& productId, MovementKind kind, int quantity,const std::string& reason="") {
        if (!inventoryReady || !historyReady || inventoryPath.empty()) return Status::FileError;
        bool rollbackSucceeded = true;
        const Status status = persistInventoryState(
            list, lossRequests, movements, inventoryPath, historyPath, true,
            [&]() { return recordStockMovement(list, movements, productId, kind, quantity, reason); },
            &rollbackSucceeded);
        if (!rollbackSucceeded)
            notice = L"历史保存失败，且库存回滚失败，请检查数据文件";
        return status;
    }

    Status persistLossRequest(const std::string& productId, int quantity,
                              const std::string& reason, int& requestId) {
        if (!inventoryReady || !historyReady) return Status::FileError;
        const int previousRequestId = requestId;
        bool rollbackSucceeded = true;
        const Status status = persistInventoryState(
            list, lossRequests, movements, inventoryPath, historyPath, false,
            [&]() {
                return submitLossRequest(list, lossRequests, productId,
                                         quantity, reason, requestId);
            }, &rollbackSucceeded);
        if (status != Status::Ok) requestId = previousRequestId;
        if (!rollbackSucceeded)
            notice = L"历史保存失败，且库存流水回滚失败，请检查历史文件";
        return status;
    }

    void applyControlFonts() {
        HFONT previous = controlsFont;
        controlsFont = font(scale.pixels(15));
        const WPARAM handle = reinterpret_cast<WPARAM>(controlsFont);
        for (int id = overview; id <= labHits; ++id) {
            if (controls[id]) SendMessageW(controls[id], WM_SETFONT, handle, TRUE);
        }
        if (table()) {
            SendMessageW(ListView_GetHeader(table()), WM_SETFONT, handle, TRUE);
            const HIMAGELIST spacing = ImageList_Create(1, scale.pixels(31), ILC_COLOR32, 1, 1);
            if (spacing) {
                ListView_SetImageList(table(), spacing, LVSIL_SMALL);
                if (rowSpacing) ImageList_Destroy(rowSpacing);
                rowSpacing = spacing;
            }
        }
        if (controls[categoryField]) {
            SendMessageW(controls[categoryField], CB_SETITEMHEIGHT, -1, scale.pixels(25));
            SendMessageW(controls[categoryField], CB_SETITEMHEIGHT, 0, scale.pixels(29));
        }
        if (previous) DeleteObject(previous);
    }

    void layout(bool pageChanged=false) {
        if (!table()) return;
        RECT client{};
        GetClientRect(window, &client);
        width = scale.logical(client.right);
        height = scale.logical(client.bottom);
        if(page==reports)revealCategory();
        if (width < 490 || height < 340) return;
        struct Placement {HWND control;RECT bounds;UINT flags;};
        std::vector<Placement> changes;
        changes.reserve(24);
        auto place=[&](HWND control,int x,int y,int w,int h){
            int id=GetDlgCtrlID(control);
            bool show=true;
            if(id>=labFirst && id<=labHits)show=page==labPage;
            if(id==importFile||id==saveFile||id==inventoryTable)show=page!=labPage;
            if(id==sampleFile)show=height>=580;
            if((id>=addItem && id<=categoryField)||id==writeOffItem)show=isProductPage();
            if(id==reviewWriteOffs)show=page==writeOffPage;
            if(id==movementHistory)show=page==movementPage;
            if(id==backupManagement)show=page==backupPage;
            bool visible=(GetWindowLongW(control,GWL_STYLE)&WS_VISIBLE)!=0;
            // WM_SETREDRAW temporarily removes WS_VISIBLE from the list.
            UINT flags=SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOREDRAW|SWP_NOCOPYBITS;
            if((control!=table() || !show) && show!=visible)flags|=show?SWP_SHOWWINDOW:SWP_HIDEWINDOW;
            if(!show && !visible)return;
            RECT bounds=scale.rect(area(x,y,w,h));
            RECT old{};GetWindowRect(control,&old);MapWindowPoints(nullptr,window,(POINT*)&old,2);
            if(!show || EqualRect(&old,&bounds)){
                if(!(flags&(SWP_SHOWWINDOW|SWP_HIDEWINDOW)))return;
                flags|=SWP_NOSIZE|SWP_NOMOVE;
            }
            changes.push_back({control,bounds,flags});
        };
        if(!pageChanged){
        const int navigationIds[] = {overview, products, alerts, reports,
                                     writeOffPage, movementPage, backupPage, labPage};
        for (int id : navigationIds) {
            int position = id - overview;
            if (id == writeOffPage) position = 4;
            else if (id == movementPage) position = 5;
            else if (id == backupPage) position = 6;
            else if(id==labPage)position=7;
            int stride=std::min(49,(height-(height>=580?184:102))/8);
            place(controls[id],18,96+position*stride,rail-36,std::min(41,stride-3));
        }
        place(controls[sampleFile], 25, height - 66, rail - 35, 34);
        }
        for(int i=0;i<5;i++)place(controls[labFirst+i],left()+i*bodyWidth()/5,68,bodyWidth()/5,36);
        place(controls[labReset],width-gutter-220,14,85,38);
        place(controls[labRun],width-gutter-125,14,125,38);
        for(int i=0;i<4;i++)place(controls[labSource+i],left()+i*labCell()+labLabel(),116,labCell()-labLabel()-7,28);
        place(controls[importFile], width - gutter - 225, 14, 105, 38);
        place(controls[saveFile], width - gutter - 110, 14, 110, 38);

        const int top = tableTop();
        const int x = left() + 16;
        const int right = width - gutter - 16;
        const bool reportPage = page == reports;
        const bool productPage = page == products || page == alerts || page == overview;
        const bool split = splitToolbar();
        const int searchWidth = this->searchWidth();
        const int selectCategoryX = x + searchWidth + 16;
        const int actionsX = split ? std::min(right, x + 367) : right;
        const int actionsY = top + (split ? 83 : 42);
        const bool smallWindow = right - x < 400;
        place(controls[searchField], x + 9, top + 51, std::max(65, searchWidth - 12), 23);
        place(controls[categoryField], selectCategoryX, top + 43, 116, 270);
        place(controls[addItem], actionsX - 94, actionsY, 94, 34);
        place(controls[randomItems], actionsX - 177, actionsY, 75, 34);
        place(controls[issueStock], actionsX - 232, actionsY, 47, 34);
        place(controls[receiveStock], actionsX - 287, actionsY, 47, 34);
        place(controls[editItem], actionsX - 342, actionsY, 47, 34);
        place(controls[writeOffItem], actionsX - 442, actionsY, 94, 34);
        place(controls[reviewWriteOffs], right - 110, top + 8, 110, 34);
        place(controls[movementHistory], right - 110, top + 8, 110, 34);
        place(controls[backupManagement], right - 110, top + 8, 110, 34);
        if (smallWindow && productPage) {
            const int actionWidth = (right - x) / 6;
            const int ids[] = {editItem, receiveStock, issueStock, writeOffItem, randomItems, addItem};
            for (int i = 0; i < 6; ++i) place(controls[ids[i]], x + actionWidth * i, actionsY, actionWidth - 3, 34);
        }

        const int tableY = top + (reportPage ? 48 : split ? 130 : 89);
        const int tableWidth = bodyWidth() - 32;
        place(table(), x, tableY, tableWidth, std::max(30, height - footer - tableY - 39));
        HDWP batch=BeginDeferWindowPos(int(changes.size()));
        for(const auto& c:changes){
            if(!batch)break;
            const auto& b=c.bounds;
            batch=DeferWindowPos(batch,c.control,nullptr,b.left,b.top,b.right-b.left,b.bottom-b.top,c.flags);
        }
        if(!batch || !EndDeferWindowPos(batch)){
            for(const auto& c:changes){
                const auto& b=c.bounds;
                SetWindowPos(c.control,nullptr,b.left,b.top,b.right-b.left,b.bottom-b.top,c.flags);
            }
        }
        const int stockWidths[] = {14, 24, 15, 13, 11, 11, 12};
        const int reportWidths[] = {17, 26, 16, 15, 13, 13};
        const int usable = scale.pixels(tableWidth) - GetSystemMetricsForDpi(SM_CXVSCROLL, scale.dpi);
        for (int column = 0; column < Header_GetItemCount(ListView_GetHeader(table())); ++column) {
            const int fraction = reportPage ? reportWidths[column] : stockWidths[column];
            int requested=usable*fraction/100;
            if(ListView_GetColumnWidth(table(),column)!=requested)
                ListView_SetColumnWidth(table(),column,requested);
        }
        if(!pageChanged)RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_NOERASE|RDW_ALLCHILDREN);
    }

    void rebuildColumns() {
        int previous=Header_GetItemCount(ListView_GetHeader(table()));
        const wchar_t* stock[] = {L"商品编号", L"商品名称", L"类别", L"单价（元）", L"库存", L"预警值", L"库存状态"};
        const wchar_t* report[] = {L"商品编号", L"商品名称", L"单价（元）", L"库存", L"预警值", L"库存状态"};
        const wchar_t* requests[] = {L"申请编号", L"商品编号", L"报损数量", L"原因", L"申请时间", L"状态", L"流水号"};
        const wchar_t* movementColumns[] = {L"流水号", L"时间", L"商品编号", L"类型", L"变化", L"变动前后", L"报损申请"};
        const wchar_t* backupColumns[] = {L"项目", L"状态", L"位置", L"说明"};
        const int count = page == reports ? 6 : page == backupPage ? 4 : 7;
        while(previous>count){--previous;ListView_DeleteColumn(table(),previous);}
        for (int i = 0; i < count; ++i) {
            LVCOLUMNW column{};
            column.mask = LVCF_TEXT | LVCF_FMT;
            const wchar_t* label = page == reports ? report[i]
                : page == writeOffPage ? requests[i]
                : page == movementPage ? movementColumns[i]
                : page == backupPage ? backupColumns[i] : stock[i];
            column.pszText = const_cast<wchar_t*>(label);
            column.fmt = (page == reports ? i>=2 && i<=4
                : page == writeOffPage ? i == 0 || i == 2 || i == 6
                : page == movementPage ? i == 0 || i == 4
                : page == backupPage ? false : i >= 3 && i <= 5)
                ? LVCFMT_RIGHT : LVCFMT_LEFT;
            if(i<previous)ListView_SetColumn(table(),i,&column);
            else ListView_InsertColumn(table(), i, &column);
        }
    }

    const wchar_t* pageTitle() const {
        switch (page) {
            case overview: return L"库存总览";
            case products: return L"商品管理";
            case alerts: return L"低库存预警";
            case reports: return L"分类统计";
            case writeOffPage: return L"报损审核";
            case movementPage: return L"库存流水";
            case backupPage: return L"备份与恢复";
        }
        return L"超市库存";
    }

    const wchar_t* pageSubtitle() const {
        switch (page) {
            case overview: return L"库存金额、商品状态与明细";
            case products: return L"新增、搜索和更新商品";
            case alerts: return L"已达到预警值的商品";
            case reports: return L"各类别的数量和库存金额";
            case writeOffPage: return L"待审核申请通过后才会扣减库存";
            case movementPage: return L"追踪每次库存数量变化及关联申请";
            case backupPage: return L"备份、校验、恢复和自动备份状态";
        }
        return L"";
    }

    bool isProductPage() const {
        return page == overview || page == products || page == alerts;
    }

    bool loadSample() {
        std::array<wchar_t, 32768> executable{};
        const DWORD size = GetModuleFileNameW(nullptr, executable.data(),
                                             static_cast<DWORD>(executable.size()));
        if (size == 0 || size >= executable.size()) return false;
        const std::wstring path(executable.data(), size);
        const auto slash = path.find_last_of(L"\\/");
        if (loadFromFile(list, utf8(path.substr(0, slash + 1) + L"data\\sample_products.txt"))
                != Status::Ok) return false;
        lossRequests.clear();
        movements.clear();
        historyReady = false;
        source = L"示例数据";
        dirty = false;
        inventoryReady = false;
        return true;
    }

    void refreshData(bool animateCharts = false) {
        calculateStatistics(list, totals);
        calculateCategoryStatistics(list, categories);
        rebuildShelf();
        featured.resize(std::min<std::size_t>(4, categories.size()));
        std::partial_sort_copy(categories.begin(), categories.end(), featured.begin(), featured.end(),
                               [](const CategoryStatistics& a, const CategoryStatistics& b) {
            if (a.totals.totalValueFen == b.totals.totalValueFen) return a.category < b.category;
            return a.totals.totalValueFen > b.totals.totalValueFen;
        });
        findLowStock(list, low);
        outOfStockCount = 0;
        dueSoon=0;
        const auto cutoff=utf8(datePlus(7));
        for(const auto& item:list.items())
            if(item.stock>0 && !item.expiry.empty() && item.expiry<=cutoff) ++dueSoon;
        for (int i = 0; i < list.count(); ++i) {
            if (list.items()[i].stock == 0) ++outOfStockCount;
        }
        HWND combo = controls[categoryField];
        const int selection = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
        const std::string prior = selection > 0 && selection <= static_cast<int>(filters.size())
            ? filters[selection - 1] : std::string{};
        filters.clear();
        SendMessageW(combo, CB_RESETCONTENT, 0, 0);
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"全部类别"));
        int restore = 0;
        for (const auto& category : categories) {
            filters.push_back(category.category);
            const std::wstring label = wide(category.category);
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            if (prior == category.category) restore = static_cast<int>(filters.size());
        }
        SendMessageW(combo, CB_SETCURSEL, restore, 0);
        if (animateCharts && showCharts()) {
            chartIntro = 0.0f;
            startAnimation();
        }
        refreshTable();
    }

    void insertRow(int row, std::initializer_list<std::wstring> cells) {
        auto cell = cells.begin();
        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = row;
        item.pszText = const_cast<wchar_t*>(cell->c_str());
        ListView_InsertItem(table(), &item);
        int column = 1;
        for (++cell; cell != cells.end(); ++cell, ++column) {
            ListView_SetItemText(table(), row, column, const_cast<wchar_t*>(cell->c_str()));
        }
    }

    void refreshTable() {
        if(page==labPage)return;
        if(!switching)SendMessageW(table(), WM_SETREDRAW, FALSE, 0);
        ListView_DeleteAllItems(table());
        visible.clear();

        if (page == backupPage) {
            insertRow(0, {L"最近自动备份", autoBackupStatus.result == "success" ? L"成功" : L"失败",
                          wide(autoBackupStatus.backupPath), wide(autoBackupStatus.message)});
            insertRow(1, {L"每日自动备份", L"启动时检查", wide(autoBackupDirectory), L"保留最近 30 份自动备份"});
            insertRow(2, {L"手动备份", L"页面按钮", L"选择目标目录", L"创建完整备份"});
            insertRow(3, {L"备份校验", L"页面按钮", L"选择备份文件夹", L"校验商品、流水和关联记录"});
            insertRow(4, {L"恢复备份", L"页面按钮", L"恢复前自动备份", L"恢复商品、库存流水和路径配置"});
        } else if (page == writeOffPage) {
            int row = 0;
            for (const LossRequest& request : lossRequests) {
                insertRow(row++, {number(request.requestId), wide(request.productId),
                    number(request.quantity), wide(request.reason), wide(request.submittedAt),
                    request.state == LossRequestState::Pending ? L"待审核"
                        : request.state == LossRequestState::Approved ? L"已通过" : L"已驳回",
                    request.movementId ? number(request.movementId) : L"—"});
            }
        } else if (page == movementPage) {
            int row = 0;
            for (auto movement = movements.rbegin(); movement != movements.rend(); ++movement) {
                const wchar_t* kind = movement->kind == MovementKind::StockIn ? L"入库"
                    : movement->kind == MovementKind::StockOut ? L"普通出库" : L"报损出库";
                insertRow(row++, {number(movement->movementId), wide(movement->createdAt),
                    wide(movement->productId), movement->reason=="库存盘点"?L"盘点":kind, (movement->quantityAfter>movement->quantityBefore?L"+":L"")+std::to_wstring(movement->quantityAfter-movement->quantityBefore),
                    number(movement->quantityBefore) + L" → " + number(movement->quantityAfter),
                    movement->lossRequestId ? number(movement->lossRequestId) : L"—"});
            }
        } else if (page == reports) {
            int row = 0;
            visible=list.category(selectedCategory);
            for(const auto& p:visible){
                insertRow(row++,{wide(p.id),wide(p.name),money(p.priceFen,false),number(p.stock),number(p.warningStock),
                    stockRank(p)==0?L"缺货":stockRank(p)==1?L"低库存":L"正常"});
            }
        } else if (page == overview || page == products || page == alerts) {
            const std::string keyword = utf8(readText(controls[searchField]));
            const int filter = static_cast<int>(SendMessageW(controls[categoryField], CB_GETCURSEL, 0, 0));
            std::vector<Product> candidates;
            const bool limited=minPrice||minQty||maxPrice!=MAX_PRICE_FEN||maxQty!=MAX_STOCK;
            if(limited){
                candidates=list.range(minPrice,maxPrice,minQty,maxQty);
                if(sortColumn==3&&!ascending) std::reverse(candidates.begin(),candidates.end());
                if(sortColumn==4)std::stable_sort(candidates.begin(),candidates.end(),[this](const Product& a,const Product& b){return ascending?a.stock<b.stock:a.stock>b.stock;});
            }else if (sortColumn == 3 || sortColumn == 4) {
                sortProducts(list, sortColumn == 3 ? SortKey::Price : SortKey::Stock, ascending, candidates);
            } else {
                if(filter>0 && filter<=int(filters.size())) candidates=list.category(filters[filter-1]);
                else if(page==alerts)candidates=list.alerts();
                else candidates=list.items();
            }
            for (const auto& item : candidates) {
                if (page == alerts && item.stock > item.warningStock) continue;
                if (filter > 0 && (filter>int(filters.size())||item.category != filters[filter - 1])) continue;
                if (!keyword.empty() && item.id != keyword && item.name.find(keyword) == std::string::npos) continue;
                visible.push_back(item);
            }
            if (sortColumn >= 0 && sortColumn != 3 && sortColumn != 4) {
                std::stable_sort(visible.begin(), visible.end(), [this](const Product& a, const Product& b) {
                    int order = 0;
                    switch (sortColumn) {
                        case 0: order = a.id.compare(b.id); break;
                        case 1: order = a.name.compare(b.name); break;
                        case 2: order = a.category.compare(b.category); break;
                        case 5: order = a.warningStock - b.warningStock; break;
                        case 6: order = stockRank(a) - stockRank(b); break;
                    }
                    return order == 0 ? a.id < b.id : (ascending ? order < 0 : order > 0);
                });
            }
            int row = 0;
            for (const auto& item : visible) {
                insertRow(row++, {wide(item.id), wide(item.name), wide(item.category),
                                  money(item.priceFen, false), number(item.stock), number(item.warningStock),
                                  stockRank(item) == 0 ? L"缺货" : stockRank(item) == 1 ? L"低库存" : L"正常"});
            }
        }
        updateSelection();
        if(switching)return;
        SendMessageW(table(), WM_SETREDRAW, TRUE, 0);
        RedrawWindow(table(),nullptr,nullptr,RDW_INVALIDATE|RDW_NOERASE|RDW_ALLCHILDREN);
        InvalidateRect(window, nullptr, FALSE);
    }

    static int stockRank(const Product& item) {
        return item.stock == 0 ? 0 : (item.stock <= item.warningStock ? 1 : 2);
    }

    void updateSelection() {
        const bool selected = isProductPage() && !visible.empty();
        const bool canChangeStock = selected && inventoryReady && historyReady;
        EnableWindow(controls[editItem], selected);
        EnableWindow(controls[receiveStock], canChangeStock);
        EnableWindow(controls[issueStock], canChangeStock);
        EnableWindow(controls[writeOffItem], canChangeStock);
    }

    static LRESULT CALLBACK headerPaint(HWND header, UINT message, WPARAM wp, LPARAM lp,
                                        UINT_PTR id, DWORD_PTR context) {
        if (message == WM_NCDESTROY) RemoveWindowSubclass(header, headerPaint, id);
        if (message != WM_PAINT) return DefSubclassProc(header, message, wp, lp);
        auto& app = *reinterpret_cast<Dashboard*>(context);
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(header, &paint);
        RECT client{};
        GetClientRect(header, &client);
        fill(dc, client, tableHeader);
        const int pad = app.scale.pixels(8);
        for (int col = 0; col < Header_GetItemCount(header); ++col) {
            RECT rect{};
            Header_GetItemRect(header, col, &rect);
            wchar_t label[60]{};
            HDITEMW item{};
            item.mask = HDI_TEXT | HDI_FORMAT;
            item.pszText = label;
            item.cchTextMax = 60;
            Header_GetItem(header, col, &item);
            rect.left += pad;
            rect.right -= pad;
            const bool sorted = (item.fmt & (HDF_SORTUP | HDF_SORTDOWN)) != 0;
            if (sorted) rect.right -= pad * 2;
            text(dc, rect, label, app.controlsFont, sorted ? accent : muted,
                 (item.fmt & HDF_RIGHT) ? DT_RIGHT : DT_LEFT);
            if (sorted) {
                RECT arrow = rect;
                arrow.left = rect.right + 1;
                arrow.right += pad * 2;
                text(dc, arrow, (item.fmt & HDF_SORTUP) ? L"↑" : L"↓", app.controlsFont, accent, DT_CENTER);
            }
        }
        RECT rule = client;
        rule.top = std::max(rule.top, rule.bottom - app.scale.pixels(2));
        fill(dc, rule, border);
        EndPaint(header, &paint);
        return 0;
    }

    LRESULT notify(const NMHDR& header) {
        if (header.hwndFrom != table()) return 0;
        if(header.code==NM_CLICK && pending>=0 && isProductPage()){
            int row=reinterpret_cast<const NMITEMACTIVATE&>(header).iItem;
            if(row>=0 && row<int(visible.size())){
                ListView_SetItemState(table(),row,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
                int mode=pending;pending=-1;notice=L"就绪";
                PostMessageW(window,WM_APP+37,mode,0);
            }
        }
        if (!switching && header.code == LVN_ITEMCHANGED) updateSelection();
        if (header.code == LVN_COLUMNCLICK && (isProductPage() || page == writeOffPage
                                                || page == movementPage)) {
            const int column = reinterpret_cast<const NMLISTVIEW&>(header).iSubItem;
            ascending = column != sortColumn || !ascending;
            sortColumn = column;
            HWND columnHeader = ListView_GetHeader(table());
            for (int i = 0; i < Header_GetItemCount(columnHeader); ++i) {
                HDITEMW item{};
                item.mask = HDI_FORMAT;
                Header_GetItem(columnHeader, i, &item);
                item.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
                if (i == sortColumn) item.fmt |= ascending ? HDF_SORTUP : HDF_SORTDOWN;
                Header_SetItem(columnHeader, i, &item);
            }
            refreshTable();
        }
        if (header.code == NM_DBLCLK && isProductPage() && pending<0 && ListView_GetNextItem(table(),-1,LVNI_SELECTED)>=0) openForm(Form::Edit);
        if (header.code != NM_CUSTOMDRAW) return 0;
        auto& draw = const_cast<NMLVCUSTOMDRAW&>(reinterpret_cast<const NMLVCUSTOMDRAW&>(header));
        if (draw.nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
        if (draw.nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
            draw.clrText = ink;
            draw.clrTextBk = draw.nmcd.dwItemSpec % 2 == 0 ? tableBase : tableStripe;
            return CDRF_NOTIFYSUBITEMDRAW;
        }
        if (draw.nmcd.dwDrawStage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM) &&
            draw.iSubItem == (page==reports?5:6) && draw.nmcd.dwItemSpec < visible.size()) {
            const int rank = stockRank(visible[draw.nmcd.dwItemSpec]);
            draw.clrText = rank == 0 ? danger : rank == 1 ? RGB(112, 84, 0) : RGB(25, 104, 57);
        }
        return CDRF_DODEFAULT;
    }

    void setPage(int next) {
        if(pending>=0) notice=L"就绪";
        pending=-1;
        if (page == next) return;
        const bool changeColumns = page != next &&
            (page == reports || next == reports || isOperationalPage()
             || next == writeOffPage || next == movementPage || next == backupPage);
        const int previous=page;
        if(previous==reports)rememberShelf();
        hoverSample=-1;
        switching=true;
        if(next!=labPage)SendMessageW(table(),WM_SETREDRAW,FALSE,0);
        stopAnimation();
        cardHover.fill(0);panelHover.fill(0);
        page = next;
        hotBasket=-1;std::fill(lift.begin(),lift.end(),0.f);
        hoveredCard = -1;
        hoveredPanel = -1;
        selectedHealth = -1;
        chartIntro=1.f;
        if (page == overview && showCharts()) {
            chartIntro = 0.0f;
            startAnimation();
        }
        if(page==reports)startAnimation();
        if (changeColumns || previous==labPage) {
            sortColumn = -1;
            rebuildColumns();
        }
        layout(true);
        if(page!=labPage)refreshTable();
        if(page!=labPage)SendMessageW(table(),WM_SETREDRAW,TRUE,0);
        if(page==labPage)ShowWindow(table(),SW_HIDE);
        else if(previous==labPage)ShowWindow(table(),SW_SHOWNA);
        switching=false;
        // Publish the completed layout once. Keep the sidebar and title bar intact.
        int y=previous==labPage||page==labPage?0:72;
        RECT content=scale.rect(area(rail,y,width-rail,height-y));
        RedrawWindow(window,&content,nullptr,RDW_INVALIDATE|RDW_NOERASE|RDW_ALLCHILDREN);
        InvalidateRect(controls[previous],nullptr,FALSE);
        InvalidateRect(controls[next],nullptr,FALSE);
    }

    bool confirmDiscard(const wchar_t* action) {
        if (!dirty) return true;
        const std::wstring warning = L"还有未保存的修改。确定放弃修改并" + std::wstring(action) + L"吗？";
        return MessageBoxW(window, warning.c_str(), L"未保存的修改",
                           MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES;
    }

    Status replaceImportedInventory(ProductList imported, const std::string& location,
                                    bool& rollbackSucceeded) {
        rollbackSucceeded = true;
        const ProductList previousList = list;
        const std::vector<LossRequest> previousRequests = lossRequests;
        const std::vector<StockMovement> previousMovements = movements;
        const std::string previousPath = inventoryPath;

        list = std::move(imported);
        lossRequests.clear();
        movements.clear();

        Status status = saveHistory(lossRequests, movements, historyPath);
        if (status == Status::Ok)
            status = saveActiveInventoryPath(location, inventoryPathConfig);
        if (status == Status::Ok) {
            inventoryPath = location;
            inventoryReady = true;
            historyReady = true;
            dirty = false;
            return Status::Ok;
        }

        list = previousList;
        lossRequests = previousRequests;
        movements = previousMovements;
        if (saveHistory(previousRequests, previousMovements, historyPath) != Status::Ok)
            rollbackSucceeded = false;
        if (!previousPath.empty()
            && saveActiveInventoryPath(previousPath, inventoryPathConfig) != Status::Ok)
            rollbackSucceeded = false;
        return status;
    }

    void exchangeFile(bool save) {
        std::array<wchar_t, 32768> path{};
        if (save) {
            const std::wstring initial = inventoryPath.empty()
                ? L"库存记录.txt" : wide(inventoryPath);
            lstrcpynW(path.data(), initial.c_str(), static_cast<int>(path.size()));
        }
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window;
        dialog.lpstrFilter = L"库存文本 (*.txt;*.tsv)\0*.txt;*.tsv\0所有文件 (*.*)\0*.*\0";
        dialog.lpstrFile = path.data();
        dialog.nMaxFile = static_cast<DWORD>(path.size());
        dialog.lpstrDefExt = L"txt";
        dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
                       (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
        const BOOL chosen = save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog);
        if (!chosen || (!save && !confirmDiscard(L"导入新文件"))) return;
        const std::string location = utf8(path.data());
        Status status = Status::Ok;
        if (save) {
            const bool resetHistory = !historyReady;
            std::vector<LossRequest> previousRequests = lossRequests;
            std::vector<StockMovement> previousMovements = movements;
            if (resetHistory) {
                const Status historyStatus = loadHistory(previousRequests, previousMovements,
                                                         historyPath);
                if (historyStatus != Status::Ok && historyStatus != Status::NotFound) {
                    MessageBoxW(window, L"无法读取原库存流水，未保存新库存。",
                                L"保存失败", MB_ICONWARNING);
                    return;
                }
            }
            if (resetHistory) {
                lossRequests.clear();
                movements.clear();
                status = saveHistory(lossRequests, movements, historyPath);
            }
            if (status == Status::Ok)
                status = saveToFile(list, location);
            if (status == Status::Ok)
                status = saveActiveInventoryPath(location, inventoryPathConfig);
            if (status != Status::Ok && resetHistory) {
                lossRequests = previousRequests;
                movements = previousMovements;
                if (saveHistory(previousRequests, previousMovements, historyPath) != Status::Ok)
                    notice = L"保存失败，且原库存流水回滚失败，请检查历史文件";
            }
        } else {
            ProductList imported;
            status = loadFromFile(imported, location);
            if (status == Status::Ok) {
                bool rollbackSucceeded = true;
                status = replaceImportedInventory(std::move(imported), location,
                                                  rollbackSucceeded);
                if (!rollbackSucceeded)
                    notice = L"导入失败，且原库存流水回滚失败，请检查历史文件";
            }
        }
        if (status != Status::Ok) {
            MessageBoxW(window, statusText(status), save ? L"保存失败" : L"导入失败", MB_ICONWARNING);
            return;
        }
        source = path.data() + dialog.nFileOffset;
        inventoryPath = location;
        inventoryReady = true;
        historyReady = true;
        dirty = false;
        resetSteps();
        notice = save ? L"数据已保存" : L"已导入库存数据，旧库存流水已清空";
        refreshData(!save);
    }

    void openForm(Form::Mode mode) {
        if(!authorized())return;
        pending=-1;
        Product selected;
        if (mode != Form::Add && mode != Form::Random) {
            const int row = ListView_GetNextItem(table(), -1, LVNI_SELECTED);
            if (row < 0 || row >= static_cast<int>(visible.size())){
                pending=mode;
                notice=std::wstring(L"请点击商品行（Esc 取消） · ")+(mode==Form::WriteOff?L"申请报损":mode==Form::Receive?L"入库":mode==Form::Issue?L"出库":L"编辑");
                SetFocus(table());InvalidateRect(window,nullptr,FALSE);return;
            }
            selected = visible[row];
        }
        const auto movementRecorder = [this, selected](MovementKind kind, int quantity) {
            return persistStockChange(selected.id, kind, quantity);
        };
        const auto lossSubmitter = [this, selected](int quantity, const std::string& reason) {
            return persistLossRequest(selected.id, quantity, reason, lastSubmittedRequestId);
        };
        Form form(mode, list, selected, scale.dpi, movementRecorder, lossSubmitter);
        ProductList previous;
        bool metadata=mode==Form::Add||mode==Form::Edit||mode==Form::Random;
        if(metadata)previous=list;
        if (!form.open(window, appInstance)) return;
        if(metadata)remember(std::move(previous));else resetSteps();
        const bool stockChange = mode == Form::Receive || mode == Form::Issue;
        const bool lossRequest = mode == Form::WriteOff;
        dirty = lossRequest ? dirty : !stockChange;
        if (mode == Form::Add || mode == Form::Random) {
            minPrice=minQty=0;maxPrice=MAX_PRICE_FEN;maxQty=MAX_STOCK;
            SetWindowTextW(controls[searchField], L"");
            SendMessageW(controls[categoryField], CB_SETCURSEL, 0, 0);
            if (page == alerts) setPage(products);
        }
        if (lossRequest) {
            notice = L"报损申请 " + number(lastSubmittedRequestId) + L" 已保存，待审核";
        } else {
            notice = std::wstring(form.title()) + L"成功";
        }
        refreshData();
    }

    void command(int id, int code) {
        if(id>=labFirst && id<=labHits){labCommand(id,code);return;}
        if(id==516)return info(L"商品图标由 OpenMoji 社区设计，未修改原图。\nhttps://openmoji.org/\n图标及组合购物篮采用 CC BY-SA 4.0 授权。\nhttps://creativecommons.org/licenses/by-sa/4.0/");
        if(id>=501 && id<=515){action(id);return;}
        if(id==reviewWriteOffs||id==backupManagement||id==importFile||id==saveFile||id==sampleFile){
            if(!authorized())return;
            pending=-1;
        }
        if ((id == searchField && code == EN_CHANGE) ||
            (id == categoryField && code == CBN_SELCHANGE)) {
            refreshTable();
            return;
        }
        if (code != BN_CLICKED) return;
        switch (id) {
            case overview: case products: case alerts: case reports:
            case writeOffPage: case movementPage: case backupPage: case labPage:
                setPage(id);
                break;
            case addItem: openForm(Form::Add); break;
            case editItem: openForm(Form::Edit); break;
            case receiveStock: openForm(Form::Receive); break;
            case issueStock: openForm(Form::Issue); break;
            case randomItems: openForm(Form::Random); break;
            case writeOffItem: openForm(Form::WriteOff); break;
            case reviewWriteOffs:
                if (!inventoryReady || !historyReady) {
                    MessageBoxW(window, L"商品数据或库存历史不可用，暂不能审核报损。",
                                L"报损审核不可用", MB_ICONWARNING);
                    break;
                }
                if (showWriteOffReviewDialog(window, appInstance, list, lossRequests,
                                             movements, inventoryPath, historyPath)) {
                    dirty = false;
                    resetSteps();notice = L"报损审核已保存";
                }
                refreshData();
                break;
            case movementHistory:
                showMovementHistoryDialog(window, appInstance, list, lossRequests, movements);
                refreshTable();
                break;
            case backupManagement:
                if (showBackupManagementDialog(window, appInstance, inventoryPath,
                    historyPath, inventoryPathConfig, autoBackupDirectory,
                    autoBackupStatus, list, lossRequests, movements)) {
                    inventoryReady = true;
                    historyReady = true;
                    source = wide(inventoryPath);
                    dirty = false;
                    resetSteps();notice = L"备份已恢复";
                    refreshData(true);
                }
                break;
            case importFile: exchangeFile(false); break;
            case saveFile: exchangeFile(true); break;
            case sampleFile:
                if (!confirmDiscard(L"载入示例")) break;
                if (loadSample()) {
                    resetSteps();notice = L"已载入示例数据";
                    refreshData(true);
                } else {
                    MessageBoxW(window, L"请确认程序同目录下有 data\\sample_products.txt。",
                                L"未找到示例文件", MB_ICONWARNING);
                }
                break;
        }
    }

    void drawCategory(const DRAWITEMSTRUCT& draw) {
        const bool selected = (draw.itemState & ODS_SELECTED) != 0;
        const bool closed = (draw.itemState & ODS_COMBOBOXEDIT) != 0;
        fill(draw.hDC, draw.rcItem, selected && !closed ? tableHeader : tableBase);
        const unsigned index = draw.itemID;
        std::wstring label = L"全部类别";
        if (index > 0 && index <= filters.size()) label = wide(filters[index - 1]);
        RECT bounds = draw.rcItem;
        bounds.left += scale.pixels(7);
        bounds.right -= scale.pixels(4);
        text(draw.hDC, bounds, label, controlsFont, ink);
        if ((draw.itemState & ODS_FOCUS) && !closed) {
            RECT focus = draw.rcItem;
            InflateRect(&focus, -1, -1);
            DrawFocusRect(draw.hDC, &focus);
        }
    }

    void moveReflection(int x, int y) {
        if(page!=overview && page!=reports)return;
        int previousBasket=hotBasket;
        bool wasHovering=hoveredCard>=0 || hoveredPanel>=0;
        pointerX = scale.logical(x);
        pointerY = scale.logical(y);
        if(page==reports){
            hotBasket=shelfHit(pointerX,pointerY);
            if(hotBasket!=-1)SetCursor(LoadCursorW(nullptr,IDC_HAND));
            if(hotBasket==previousBasket && trackingPointer)return;
        }
        hoveredCard = -1;
        hoveredPanel = -1;
        if (showCards() && width >= 490 && height >= 340) {
            const auto widths = cardWidths();
            int cardX = left();
            for (int index = 0; index < static_cast<int>(widths.size()); ++index) {
                if (pointerX >= cardX && pointerX < cardX + widths[index] &&
                    pointerY >= cardTop() && pointerY < cardTop() + cardHeight()) {
                    hoveredCard = index;
                    break;
                }
                cardX += widths[index] + 15;
            }
        }
        if (showCharts()) {
            const RECT charts = area(left(), chartTop(), bodyWidth(), chartHeight());
            if (pointerX >= charts.left && pointerX < charts.right &&
                pointerY >= charts.top && pointerY < charts.bottom) {
                if (pointerX < left() + chartWidth()) hoveredPanel = 0;
                else if (pointerX >= left() + chartWidth() + 15) hoveredPanel = 1;
            }
        }
        if(page==overview && !wasHovering && hoveredCard<0 && hoveredPanel<0)return;
        if (!trackingPointer) {
            TRACKMOUSEEVENT tracking = {sizeof(tracking), TME_LEAVE, window, 0};
            trackingPointer = TrackMouseEvent(&tracking) != FALSE;
        }
        startAnimation();
    }

    void startAnimation() {
        if (animating) return;
        if(page!=overview && page!=reports)return;
        lastFrame=FrameClock::now();
        if(frameTimer){
            LARGE_INTEGER delay{};delay.QuadPart=-80000;
            animating=SetWaitableTimer(frameTimer,&delay,16,nullptr,nullptr,FALSE)!=FALSE;
            if(animating)return;
            CloseHandle(frameTimer);frameTimer=nullptr;
        }
        animating=SetTimer(window,reflectionTimer,15,nullptr)!=0;
    }

    void stopAnimation() {
        if (!animating) return;
        if(frameTimer)CancelWaitableTimer(frameTimer);
        else KillTimer(window,reflectionTimer);
        animating = false;
    }

    void animate() {
        if (hoveredPanel >= 0) {
            POINT cursor{};
            GetCursorPos(&cursor);
            ScreenToClient(window,&cursor);
            int cursorX=scale.logical(cursor.x),cursorY=scale.logical(cursor.y);
            const RECT bounds = panelBounds(hoveredPanel);
            if (cursorX < bounds.left || cursorX >= bounds.right ||
                cursorY < bounds.top || cursorY >= bounds.bottom) hoveredPanel = -1;
        }
        const auto now=FrameClock::now();
        const float elapsed=std::chrono::duration<float,std::milli>(now-lastFrame).count();
        lastFrame = now;
        const float step = 1 - std::exp(-elapsed / 53.f);
        chartIntro = std::min(1.0f, chartIntro + elapsed / 340.0f);
        bool cardsSettled = page!=reports || advanceGoods(elapsed);
        if(page==reports){
            const auto r=rack();
            for(int j=r.first;j<r.first+r.slots && j<int(lift.size());++j){
                float goalLift=hotBasket==j?1.f:0.f;
                lift[j]+=(goalLift-lift[j])*step;
                if(std::abs(lift[j]-goalLift)<.01f)lift[j]=goalLift;
                else cardsSettled=false;
            }
        }
        for (int index = 0; index < static_cast<int>(cardHover.size()); ++index) {
            const float target = index == hoveredCard ? 1.0f : 0.0f;
            cardHover[index] += (target - cardHover[index]) * step;
            if (std::abs(target - cardHover[index]) < .012f) cardHover[index] = target;
            else cardsSettled = false;
        }
        for (int index = 0; index < static_cast<int>(panelHover.size()); ++index) {
            const float target = index == hoveredPanel ? 1.0f : 0.0f;
            panelHover[index] += (target - panelHover[index]) * step;
            if (std::abs(target - panelHover[index]) < .012f) panelHover[index] = target;
            else cardsSettled = false;
        }
        if (cardsSettled && chartIntro >= 1.0f) {
            stopAnimation();
        }
        RECT band=animationBand();
        InvalidateRect(window,&band,FALSE);
    }

    RECT animationBand() const {
        return scale.rect(page==reports?area(left()-1,cardTop()-1,bodyWidth()+2,shelfHeight()+2)
            :area(left()-14,cardTop()-9,bodyWidth()+28,tableTop()-cardTop()+8));
    }

    void drawButton(const DRAWITEMSTRUCT& draw) {
        const int id = static_cast<int>(draw.CtlID);
        const bool navigation = isNavigationPage(id);
        const bool onSidebar = navigation || id == sampleFile;
        const bool primary = id==labRun || id == addItem || id == saveFile || id == writeOffItem;
        const bool disabled = (draw.itemState & ODS_DISABLED) != 0;
        const bool pressed = (draw.itemState & ODS_SELECTED) != 0;
        const bool hovered = (draw.itemState & ODS_HOTLIGHT) != 0;
        const bool active = navigation && id == page;
        const COLORREF base = onSidebar ? sidebarBase : panelBase;
        fill(draw.hDC, draw.rcItem, base);

        const int saved = SaveDC(draw.hDC);
        scale.map(draw.hDC);
        const RECT bounds = area(0, 0, scale.logical(draw.rcItem.right),
                                 scale.logical(draw.rcItem.bottom));
        const bool keyboardFocus = (draw.itemState & ODS_FOCUS) && !(draw.itemState & ODS_NOFOCUSRECT);
        COLORREF foreground = disabled ? RGB(145, 151, 154) : ink;
        COLORREF background = onSidebar ? sidebarBase : panelBase;
        if (primary) background = pressed ? RGB(225, 177, 0) : hovered ? RGB(255, 213, 51) : accent;
        else if (active) background = accent;
        else if (onSidebar && !navigation && (hovered || pressed)) background = RGB(44, 48, 51);
        HBRUSH buttonBrush = CreateSolidBrush(background);
        if (active) {
            POINT pointer[] = {{bounds.left, bounds.top}, {bounds.right - 14, bounds.top},
                               {bounds.right, bounds.bottom / 2},
                               {bounds.right - 14, bounds.bottom}, {bounds.left, bounds.bottom}};
            HGDIOBJ oldBrush = SelectObject(draw.hDC, buttonBrush);
            HGDIOBJ oldPen = SelectObject(draw.hDC, GetStockObject(NULL_PEN));
            Polygon(draw.hDC, pointer, 5);
            SelectObject(draw.hDC, oldPen);
            SelectObject(draw.hDC, oldBrush);
        } else {
            FillRect(draw.hDC, &bounds, buttonBrush);
        }
        DeleteObject(buttonBrush);
        if (!onSidebar) {
            HBRUSH outlineBrush = CreateSolidBrush(border);
            FrameRect(draw.hDC, &bounds, outlineBrush);
            DeleteObject(outlineBrush);
        }
        if(id>=labFirst && id<=labMemory && id==labFirst+experimentTab){
            fill(draw.hDC,area(1,bounds.bottom-5,bounds.right-2,4),accent);
        }
        if (navigation) {
            const wchar_t* symbol = id == overview ? L"\uE80F"
                : id == products ? L"\uE7B8"
                : id == alerts ? L"\uE7BA"
                : id == labPage ? L"\uE9D2"
                : id == reports ? L"\uE9D9"
                : id == writeOffPage ? L"\uE8A7"
                : id == movementPage ? L"\uE9D9" : L"\uE713";
            text(draw.hDC, area(11, 0, 22, bounds.bottom), symbol, icon,
                 active ? ink : sideMuted);
            text(draw.hDC, area(38, 0, 108, bounds.bottom), readText(draw.hwndItem),
                 active ? strong : regular, active ? ink : sideInk);
        } else {
            text(draw.hDC, bounds, readText(draw.hwndItem), regular, foreground, DT_CENTER);
        }
        if (keyboardFocus && !navigation) {
            RECT focus = bounds;
            InflateRect(&focus, -3, -3);
            HBRUSH focusBrush = CreateSolidBrush(onSidebar ? accent : ink);
            FrameRect(draw.hDC, &focus, focusBrush);
            DeleteObject(focusBrush);
        }
        RestoreDC(draw.hDC, saved);
    }

    void handleHealthClick(int x, int y) {
        if (!showCharts()) return;
        const RECT bounds = panelBounds(1);
        const float factor = 1.0f + .025f * panelHover[1];
        const float centerX = (bounds.left + bounds.right) / 2.0f;
        const float centerY = (bounds.top + bounds.bottom) / 2.0f;
        x = static_cast<int>(std::lround(centerX + (scale.logical(x) - centerX) / factor));
        y = static_cast<int>(std::lround(centerY + (scale.logical(y) - centerY) / factor));
        const int healthX = left() + chartWidth() + 15;
        const int healthWidth = bodyWidth() - chartWidth() - 15;
        const int legendX = healthX + 20 + (healthWidth < 285 ? 77 : 86) + 17;
        for (int index = 0; index < 3; ++index) {
            const int row = chartTop() + 73 + index * 26;
            if (x >= legendX && x < width - gutter - 15 && y >= row && y < row + 24) {
                selectedHealth = index;
                InvalidateRect(window, nullptr, FALSE);
                return;
            }
        }
    }

    void panel(const RECT& bounds, bool reactive, int index = -1) {
        const float hover = reactive && index >= 0 ? panelHover[index] : 0.0f;
        if (hover > .001f) surface.shadow(bounds, hover);
        surface.box(bounds, panelBase);
        surface.outline(bounds, border, 0);
        if (hover > .001f) surface.softWhiteSpotlight(bounds, 0, pointerX, pointerY, .28f * hover);
    }

    void drawCards() {
        const int gap = 15;
        const std::array<int, 5> widths = cardWidths();
        const std::array<SummaryCard, 5> cards = summaryCards();
        int x = left();
        for (int i = 0; i < static_cast<int>(widths.size()); ++i) {
            const int blockWidth = widths[i];
            const int top = cardTop();
            const RECT cardBounds = area(x, top, blockWidth, cardHeight());
            const float hover = cardHover[i];
            if (hover > .001f) surface.shadow(cardBounds, hover);
            D2D1_MATRIX_3X2_F previous{};
            surface.scaleAround(cardBounds, 1.0f + .05f * hover, previous);
            surface.box(cardBounds, border);
            surface.box(area(x + 2, top + 2, blockWidth - 4, cardHeight() - 4), panelBase);
            const int bandHeight = 38;
            surface.box(area(x + 2, top + 2, blockWidth - 4, bandHeight), sidebarBase);
            if (hover > .001f) {
                surface.softWhiteSpotlight(cardBounds, 0, pointerX, pointerY, .28f * hover);
            }
            if (i == lowCard && !low.empty()) {
                surface.hazard(area(x + 2, top + 2, blockWidth - 4, 8), accent, sidebarBase);
            }
            if (i == outOfStockCard) {
                surface.hazard(area(x + 2, top + 2, blockWidth - 4, 8), danger, RGB(255, 255, 255));
            }
            surface.text(area(x + cardTextPadding, top + 16,
                              blockWidth - cardTextPadding * 2, 19),
                         cards[i].label, Lettering::Small,
                         sideInk);
            const Lettering size = blockWidth - cardTextPadding * 2 <
                surface.textWidth(cards[i].value, Lettering::Figure)
                ? Lettering::CompactFigure : Lettering::Figure;
            surface.text(area(x + cardTextPadding, top + bandHeight + 7,
                              blockWidth - cardTextPadding * 2,
                              cardHeight() - bandHeight - 17), cards[i].value, size, ink);
            const int barcodeY = top + cardHeight() - 10;
            int barcodeX = x + 12;
            while (barcodeX < x + blockWidth - 18) {
                const int lineWidth = ((barcodeX - x) % 7 == 0) ? 2 : 1;
                const COLORREF codeColor = i == lowCard && !low.empty() ? accent :
                    i == outOfStockCard ? danger : RGB(80, 88, 92);
                surface.box(area(barcodeX, barcodeY, lineWidth, 5), codeColor);
                barcodeX += lineWidth + ((barcodeX - x) % 3 == 0 ? 2 : 1);
            }
            surface.restoreTransform(previous);
            x += blockWidth + gap;
        }
    }

    void drawCharts() {
        const float intro = easeOutCubic(chartIntro);
        const int y = chartTop();
        const int plotWidth = chartWidth();
        const int plotX = left();
        const int healthX = plotX + plotWidth + 15;
        const int healthWidth = bodyWidth() - plotWidth - 15;
        D2D1_MATRIX_3X2_F previous{};
        surface.scaleAround(panelBounds(0), 1.0f + .025f * panelHover[0], previous);
        panel(area(plotX, y, plotWidth, chartHeight()), true, 0);

        surface.text(area(plotX + 16, y + 12, plotWidth - 32, 26), L"分类库存金额", Lettering::Heading, ink);
        surface.text(area(plotX + 16, y + 39, plotWidth - 32, 20), L"金额最高的四个类别", Lettering::Small, muted);
        if (featured.empty()) {
            surface.text(area(plotX + 16, y + 76, plotWidth - 32, 48), L"暂无分类数据", Lettering::Small,
                         muted, DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        for (unsigned i = 0; i < featured.size(); ++i) {
            const int row = y + 65 + static_cast<int>(i) * 25;
            const int barX = plotX + 106;
            const int track = plotWidth - 218;
            const long long amount = featured[i].totals.totalValueFen;
            const long long maximum = featured[0].totals.totalValueFen;
            const int fullBar = maximum == 0 ? 0 : static_cast<int>(static_cast<double>(amount) / maximum * track);
            const int bar = static_cast<int>(std::lround(fullBar * intro));
            surface.text(area(plotX + 16, row, 82, 22), wide(featured[i].category), Lettering::Small, ink);
            surface.box(area(barX, row + 8, track, 5), chartTrack);
            if (bar > 1) surface.box(area(barX, row + 8, bar, 5), RGB(0, 0, 0));
            surface.text(area(barX + track + 9, row, 89, 22), money(amount), Lettering::Small, ink,
                         DWRITE_TEXT_ALIGNMENT_TRAILING);
        }

        surface.restoreTransform(previous);
        surface.scaleAround(panelBounds(1), 1.0f + .025f * panelHover[1], previous);
        panel(area(healthX, y, healthWidth, chartHeight()), true, 1);
        surface.text(area(healthX + 16, y + 12, healthWidth - 32, 26), L"库存状态", Lettering::Heading, ink);
        surface.text(area(healthX + 16, y + 39, healthWidth - 32, 20), L"按商品种类统计", Lettering::Small, muted);
        const int count = totals.productKinds;
        const int warningCount = static_cast<int>(low.size());
        const int outCount = outOfStockCount;
        const int lowCount = warningCount - outCount;
        const int normal = count - warningCount;
        const bool narrow = healthWidth < 285;
        const int size = narrow ? 77 : 86;
        const int ringX = healthX + 20;
        const int ringY = y + 70;
        if (count == 0) {
            surface.ring(area(ringX, ringY, size, size), 0, chartTrack, sidebarBase);
        } else {
            const float normalFraction = static_cast<float>(normal) / count;
            const float lowFraction = static_cast<float>(lowCount) / count;
            const float outFraction = static_cast<float>(outCount) / count;
            surface.ringSegment(area(ringX, ringY, size, size), 0,
                                normalFraction * intro, sidebarBase);
            surface.ringSegment(area(ringX, ringY, size, size), normalFraction * intro,
                                lowFraction * intro, accent);
            surface.ringSegment(area(ringX, ringY, size, size),
                                (normalFraction + lowFraction) * intro,
                                outFraction * intro, danger);
        }
        const int healthValues[] = {normal, lowCount, outCount};
        const COLORREF healthColors[] = {sidebarBase, accent, danger};
        const int selected = selectedHealth >= 0 ? selectedHealth : 0;
        const int percent = count == 0 ? 0 : (healthValues[selected] * 100 + count / 2) / count;
        surface.text(area(ringX, ringY, size, size), count == 0 ? L"—" : number(percent) + L"%",
                     Lettering::CompactFigure, healthColors[selected], DWRITE_TEXT_ALIGNMENT_CENTER);
        const int legendX = ringX + size + 17;
        const int legendWidth = healthX + healthWidth - legendX - 15;
        const wchar_t* labels[] = {L"库存正常", L"低库存", L"缺货"};
        const COLORREF colors[] = {sidebarBase, accent, danger};
        const int values[] = {normal, lowCount, outCount};
        for (int i = 0; i < 3; ++i) {
            const int row = y + 73 + i * 26;
            surface.box(area(legendX, row + 9, 7, 7), colors[i]);
            surface.text(area(legendX + 13, row, legendWidth - 39, 24),
                         labels[i], Lettering::Small, muted);
            surface.text(area(legendX + legendWidth - 26, row, 26, 24),
                         number(values[i]), Lettering::Body, ink,
                         DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
        surface.restoreTransform(previous);
    }

    void drawContent() {
        surface.clear(canvas);
        if (width < 490 || height < 340) return;
        surface.box(area(0, 0, rail, height), sidebarBase);
        surface.box(area(0, 0, rail, 84), accent);
        surface.text(area(19, 12, rail - 34, 35), L"超市库存", Lettering::Heading, ink);
        surface.text(area(20, 47, rail - 36, 22), L"商品库存管理", Lettering::Small, ink);
        surface.box(area(rail - 1, 0, 1, height), border);
        if(page==labPage){drawLab();return;}
        surface.box(area(rail, 71, width - rail, 1), RGB(192, 197, 200));
        surface.text(area(left(), 82, 430, 43), pageTitle(), Lettering::PageTitle, ink);
        surface.text(area(left(), 125, 540, 22), page==reports?number(shelf.size())+L" 个类别   ·   "+number(list.count())+L" 种商品":pageSubtitle(), Lettering::Small, muted);
        if(page==reports)drawShelf();
        if (showCards()) drawCards();
        if (showCharts()) drawCharts();

        const int top = tableTop();
        const bool reportPage = page == reports;
        const bool empty = reportPage ? categories.empty()
            : page == writeOffPage ? lossRequests.empty()
            : page == movementPage ? movements.empty()
            : page == backupPage ? false : visible.empty();
        panel(area(left(), top, bodyWidth(), height - footer - top - 9), false);
        surface.text(area(left() + 16, top + 10, 230, 28),
                     reportPage ? (selectedCategory.empty()?L"分类明细":wide(selectedCategory)+L" · 商品明细") : page == alerts ? L"待补货商品"
                     : page == writeOffPage ? L"报损申请"
                     : page == movementPage ? L"库存流水"
                     : page == backupPage ? L"数据保护状态" : L"商品明细", Lettering::Heading, ink);
        const std::wstring count = reportPage ? shelfTotals()
            : page == writeOffPage ? number(lossRequests.size()) + L" 条申请"
            : page == movementPage ? number(movements.size()) + L" 条流水"
            : page == backupPage ? L"自动备份"
            : number(visible.size()) + L" 种商品";
        surface.text(reportPage?area(left()+195,top+12,bodyWidth()-210,24):area(width - gutter - 155, top + 12, 140, 24), count, Lettering::Small, reportPage?ink:muted,
                     DWRITE_TEXT_ALIGNMENT_TRAILING);
        if (isProductPage()) {
            const RECT search = area(left() + 16, top + 42, searchWidth(), 34);
            surface.outline(search, border, 0);
        }
        if (empty) {
            surface.text(area(left() + 17, height - footer - 28, bodyWidth() - 34, 17),
                         reportPage ? L"暂无分类记录"
                         : page == alerts ? L"没有低库存商品"
                         : page == writeOffPage ? L"当前没有报损申请"
                         : page == movementPage ? L"当前没有库存流水"
                         : L"没有匹配的商品",
                         Lettering::Small, muted, DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        surface.text(area(left(), height - footer, bodyWidth() / 2, footer),
                     source + (dirty ? L"  ·  有未保存的修改" : L"") + (dueSoon?L"  ·  临期或过期 "+number(dueSoon)+L" 种":L""), Lettering::Small, dirty ? RGB(112, 84, 0) : muted);
        surface.text(area(left() + bodyWidth() / 2, height - footer, bodyWidth() / 2, footer), notice,
                     Lettering::Small, accent, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }

    void paint() {
        PAINTSTRUCT info{};
        HDC dc = BeginPaint(window, &info);
        RECT client{};
        GetClientRect(window, &client);
        // Direct2D DC targets buffer the frame and honor the WS_CLIPCHILDREN
        // clipping region. A whole-HWND swap would paint over native lists.
        RECT band=animationBand();
        bool partial=(page==overview || page==reports) && EqualRect(&band,&info.rcPaint);
        if(!IsRectEmpty(&info.rcPaint) && surface.begin(dc,partial?band:client,scale.dpi)){
            if(partial){
                surface.clear(canvas);
                if(page==reports) drawShelf();
                else {drawCards();if(showCharts())drawCharts();}
            }else drawContent();
            if(!surface.end())InvalidateRect(window,nullptr,FALSE);
        }else if(!IsRectEmpty(&info.rcPaint) && surface.begin(window,client,scale.dpi)){
            drawContent();
            surface.end();
        }
        EndPaint(window, &info);
    }
};

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    const INITCOMMONCONTROLSEX controls = {sizeof(INITCOMMONCONTROLSEX), ICC_LISTVIEW_CLASSES |
                                            ICC_STANDARD_CLASSES};
    if (!InitCommonControlsEx(&controls)) return 1;
    struct ComScope { HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED); ~ComScope(){if(SUCCEEDED(hr))CoUninitialize();} } com;
    Dashboard app;
    HWND window = app.create(instance, show);
    if (!window) return 1;
    MSG message{};
    for(;;){
        HANDLE frame=app.animationTimer();
        DWORD ready=MsgWaitForMultipleObjectsEx(frame?1:0,frame?&frame:nullptr,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        if(ready==WAIT_FAILED)return 1;
        if(frame && ready==WAIT_OBJECT_0)app.tick();
        if(!PeekMessageW(&message,nullptr,0,0,PM_REMOVE))continue;
        if(message.message==WM_QUIT)break;
        if(message.message==WM_KEYDOWN && message.wParam==VK_ESCAPE){SendMessageW(window,WM_APP+38,0,0);continue;}
        if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    return static_cast<int>(message.wParam);
}
