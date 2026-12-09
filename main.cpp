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
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>

#include "surface.h"
#include "inventory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <sstream>
#include <string>
#include <vector>

namespace {

// All-White Minimalist + Warm Industrial Amber-Yellow (#E6A832) Palette
const COLORREF canvas        = RGB(246, 247, 249); // #F6F7F9 mist-white workspace
const COLORREF surfaceWhite  = RGB(255, 255, 255); // #FFFFFF pure white cards & sidebar
const COLORREF surfaceSoft   = RGB(250, 250, 251); // #FAFAFB header / legend / capacity tint
const COLORREF surfaceHover  = RGB(242, 244, 248); // #F2F4F8 subtle hover state
const COLORREF chipBg        = RGB(244, 245, 247); // #F4F5F7 category tag fill
const COLORREF borderHair    = RGB(232, 234, 238); // #E8EAEE 1px architectural hairline
const COLORREF borderCtrl    = RGB(217, 221, 228); // #D9DDE4 button & input border
const COLORREF borderHover   = RGB(188, 194, 206); // #BCC2CE hovered control border
const COLORREF rowDivider    = RGB(240, 241, 244); // #F0F1F4 delicate table divider

const COLORREF inkPrimary    = RGB(20, 22, 26);    // #14161A high-contrast carbon black
const COLORREF inkSecondary  = RGB(89, 96, 108);   // #59606C cool slate gray
const COLORREF inkTertiary   = RGB(143, 150, 163); // #8F96A3 light caption gray

const COLORREF brandYellow   = RGB(230, 168, 50);  // #E6A832 signature amber-yellow
const COLORREF yellowSheen   = RGB(247, 209, 122); // #F7D17A silk diagonal sheen highlight
const COLORREF yellowHover   = RGB(218, 156, 36);  // #DA9C24 hover yellow
const COLORREF yellowPress   = RGB(194, 133, 22);  // #C28516 pressed / 3D tactile lip
const COLORREF yellowLip     = RGB(186, 126, 18);  // #BA7E12 tactile push button bottom edge
const COLORREF yellowDeep    = RGB(150, 100, 6);   // #966406 high-contrast deep ochre text
const COLORREF yellowSoft    = RGB(252, 246, 232); // #FCF6E8 warm soft yellow tint
const COLORREF yellowBorder  = RGB(241, 221, 173); // #F1DDAD soft yellow hairline
const COLORREF onYellow      = RGB(26, 21, 11);    // #1A150B crisp dark ink on yellow

const COLORREF ringNormal    = RGB(43, 47, 54);    // #2B2F36 donut normal segment
const COLORREF chartTrack    = RGB(238, 240, 243); // #EEF0F3 progress & ring track
const COLORREF barColors[]   = {
    RGB(230, 168, 50),  // #1 signature yellow
    RGB(74, 79, 89),    // #2 deep slate
    RGB(139, 146, 158), // #3 mid slate
    RGB(196, 201, 210)  // #4 light slate
};

const COLORREF okText        = RGB(38, 115, 77);   // #26734D healthy green
const COLORREF okBg          = RGB(238, 247, 242); // #EEF7F2
const COLORREF okBorder      = RGB(176, 220, 196); // #B0DCC4
const COLORREF dangerText    = RGB(197, 61, 50);   // #C53D32 muted crimson
const COLORREF dangerBg      = RGB(253, 240, 239); // #FDF0EF
const COLORREF dangerBorder  = RGB(245, 200, 196); // #F5C8C4

constexpr UINT_PTR kAnimTimer = 1;
constexpr UINT kMsgButtonHover = WM_APP + 1;

enum ControlId {
    overview = 101, products, alerts, reports,
    importFile, saveFile, sampleFile, addItem, editItem, receiveStock, issueStock,
    randomItems, searchField, categoryField, inventoryTable
};

const wchar_t* const windowClass = L"SupermarketInventoryDashboard";

COLORREF mixColor(COLORREF a, COLORREF b, float t) {
    const float k = std::max(0.0f, std::min(1.0f, t));
    const int r = static_cast<int>(std::lround(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * k));
    const int g = static_cast<int>(std::lround(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * k));
    const int bl = static_cast<int>(std::lround(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * k));
    return RGB(r, g, bl);
}

float easeOutCubic(float t) {
    const float inv = 1.0f - std::max(0.0f, std::min(1.0f, t));
    return 1.0f - inv * inv * inv;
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

std::wstring percentText(double ratio) {
    const long long tenths = static_cast<long long>(std::llround(ratio * 1000.0));
    return std::to_wstring(tenths / 10) + L"." + std::to_wstring(tenths % 10) + L"%";
}

RECT area(int x, int y, int width, int height) {
    return {x, y, x + width, y + height};
}

bool containsPoint(const RECT& r, float x, float y) {
    return x >= static_cast<float>(r.left) && x < static_cast<float>(r.right) &&
           y >= static_cast<float>(r.top) && y < static_cast<float>(r.bottom);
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

void roundControl(HDC dc, const RECT& bounds, int radius, COLORREF fillColor,
                  COLORREF edgeColor, bool outlineOnly = false) {
    HBRUSH brush = outlineOnly ? nullptr : CreateSolidBrush(fillColor);
    HPEN edge = CreatePen(PS_SOLID, 1, edgeColor);
    HGDIOBJ oldBrush = SelectObject(dc, outlineOnly ? GetStockObject(NULL_BRUSH) : brush);
    HGDIOBJ oldPen = SelectObject(dc, edge);
    RoundRect(dc, bounds.left, bounds.top, bounds.right, bounds.bottom, radius * 2, radius * 2);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(edge);
    if (brush) DeleteObject(brush);
}

void drawDot(HDC dc, int cx, int cy, int radius, COLORREF color) {
    const int d = std::max(4, radius * 2);
    const int left = cx - d / 2;
    const int top = cy - d / 2;
    HBRUSH brush = CreateSolidBrush(color);
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, left, top, left + d + 1, top + d + 1, d, d);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void styleTitleBar(HWND window) {
    constexpr DWORD immersiveDarkMode = 20;
    constexpr DWORD captionColor = 35;
    constexpr DWORD textColor = 36;
    const BOOL light = FALSE;
    DwmSetWindowAttribute(window, immersiveDarkMode, &light, sizeof(light));
    DwmSetWindowAttribute(window, captionColor, &surfaceWhite, sizeof(surfaceWhite));
    DwmSetWindowAttribute(window, textColor, &inkPrimary, sizeof(inkPrimary));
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

// Reliable hover state tracking + parent animation notification for Uiverse buttons
LRESULT CALLBACK hoverButtonProc(HWND control, UINT message, WPARAM wp, LPARAM lp,
                                 UINT_PTR subclass, DWORD_PTR) {
    const wchar_t* const hoverProp = L"InvBtnHover";
    if (message == WM_MOUSEMOVE) {
        if (!GetPropW(control, hoverProp)) {
            SetPropW(control, hoverProp, reinterpret_cast<HANDLE>(1));
            TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, control, 0};
            TrackMouseEvent(&track);
            SendMessageW(GetParent(control), kMsgButtonHover, GetDlgCtrlID(control), 1);
            InvalidateRect(control, nullptr, FALSE);
        }
    } else if (message == WM_MOUSELEAVE) {
        if (GetPropW(control, hoverProp)) {
            RemovePropW(control, hoverProp);
            SendMessageW(GetParent(control), kMsgButtonHover, GetDlgCtrlID(control), 0);
            InvalidateRect(control, nullptr, FALSE);
        }
    } else if (message == WM_SETCURSOR && IsWindowEnabled(control)) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
    } else if (message == WM_NCDESTROY) {
        RemovePropW(control, hoverProp);
        RemoveWindowSubclass(control, hoverButtonProc, subclass);
    }
    return DefSubclassProc(control, message, wp, lp);
}

bool isButtonHovered(HWND control) {
    return GetPropW(control, L"InvBtnHover") != nullptr;
}

// Mask native Win32 dark square ComboBox border so Direct2D rounded outline frames it cleanly
LRESULT CALLBACK cleanComboProc(HWND control, UINT message, WPARAM wp, LPARAM lp,
                                UINT_PTR subclass, DWORD_PTR) {
    if (message == WM_PAINT) {
        const LRESULT res = DefSubclassProc(control, message, wp, lp);
        HDC dc = GetDC(control);
        if (dc) {
            RECT rc{};
            GetClientRect(control, &rc);
            HBRUSH white = CreateSolidBrush(surfaceWhite);
            FrameRect(dc, &rc, white);
            InflateRect(&rc, -1, -1);
            FrameRect(dc, &rc, white);
            DeleteObject(white);
            ReleaseDC(control, dc);
        }
        return res;
    }
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(control, cleanComboProc, subclass);
    }
    return DefSubclassProc(control, message, wp, lp);
}

struct Form {
    enum Mode { Add, Edit, Receive, Issue, Random };
    Mode mode;
    ProductList& list;
    Product product;
    HFONT type;
    HFONT boldType;
    Scale scale;
    std::array<HWND, 6> fields{};
    HWND error = nullptr;
    HBRUSH background = CreateSolidBrush(surfaceWhite);
    HBRUSH fieldBackground = CreateSolidBrush(surfaceSoft);

    Form(Mode operation, ProductList& inventory, const Product& selected, UINT dpi)
        : mode(operation), list(inventory), product(selected),
          type(font(MulDiv(14, dpi, 96))),
          boldType(font(MulDiv(14, dpi, 96), FW_SEMIBOLD)) {
        scale.dpi = dpi;
    }

    ~Form() {
        DeleteObject(type);
        DeleteObject(boldType);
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
        }
        return L"";
    }

    HWND control(HWND dialog, const wchar_t* typeName, const wchar_t* label, int id, DWORD style,
                 int x, int y, int width, int height, DWORD extended = 0) {
        HWND result = child(dialog, typeName, label, id, style, extended);
        SendMessageW(result, WM_SETFONT, reinterpret_cast<WPARAM>(type), FALSE);
        scale.place(result, x, y, width, height);
        if (id >= 300 && id < 306) {
            SetWindowSubclass(result, inputProcedure, 1,
                              reinterpret_cast<DWORD_PTR>(this));
        }
        if (id == IDOK || id == IDCANCEL) {
            SetWindowSubclass(result, hoverButtonProc, 2, 0);
        }
        return result;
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
                control(dialog, L"STATIC", labels[index], 0, SS_CENTERIMAGE, 24, y, 108, 34);
                const DWORD editStyle = WS_TABSTOP | ES_AUTOHSCROLL | WS_BORDER |
                    (mode == Edit && index == 0 ? ES_READONLY : 0);
                fields[index] = control(dialog, L"EDIT", values[index].c_str(), 300 + index,
                                        editStyle, 140, y, 254, 34);
                SendMessageW(fields[index], EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                             MAKELPARAM(scale.pixels(8), scale.pixels(8)));
                y += 46;
            }
        } else {
            const std::wstring subject = mode == Random
                ? L"剩余容量 " + number(MAX_PRODUCTS - list.size) + L" 种"
                : wide(product.id) + L"  ·  " + wide(product.name) + L"  ·  当前库存 " + number(product.stock);
            control(dialog, L"STATIC", subject.c_str(), 0, SS_CENTERIMAGE | SS_ENDELLIPSIS,
                    24, y, 370, 30);
            y += 44;
            control(dialog, L"STATIC", L"操作数量", 0, SS_CENTERIMAGE, 24, y, 108, 34);
            fields[0] = control(dialog, L"EDIT", L"1", 300, WS_TABSTOP | ES_AUTOHSCROLL | WS_BORDER,
                                140, y, 254, 34);
            SendMessageW(fields[0], EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                         MAKELPARAM(scale.pixels(8), scale.pixels(8)));
            y += 46;
        }
        error = control(dialog, L"STATIC", L"", 0, 0, 24, y, 370, 38);
        control(dialog, L"BUTTON", L"取消", IDCANCEL, BS_OWNERDRAW | WS_TABSTOP, 206, y + 46, 86, 36);
        control(dialog, L"BUTTON", title(), IDOK, BS_OWNERDRAW | WS_TABSTOP, 302, y + 46, 92, 36);
        RECT bounds = scale.rect(area(0, 0, 418, y + 104));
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

    void drawDialogButton(const DRAWITEMSTRUCT& draw) const {
        const bool primary = draw.CtlID == IDOK;
        const bool pressed = (draw.itemState & ODS_SELECTED) != 0;
        const bool hovered = isButtonHovered(draw.hwndItem);
        fill(draw.hDC, draw.rcItem, surfaceWhite);
        const int saved = SaveDC(draw.hDC);
        scale.map(draw.hDC);
        const RECT bounds = area(0, 0, scale.logical(draw.rcItem.right), scale.logical(draw.rcItem.bottom));
        if (primary) {
            if (!pressed) {
                roundControl(draw.hDC, bounds, 7, yellowLip, yellowLip);
                RECT face = bounds;
                face.bottom -= 2;
                roundControl(draw.hDC, face, 7, hovered ? yellowHover : brandYellow,
                             hovered ? yellowHover : brandYellow);
                text(draw.hDC, face, readText(draw.hwndItem), boldType, onYellow, DT_CENTER);
            } else {
                RECT face = bounds;
                face.top += 2;
                roundControl(draw.hDC, face, 7, yellowPress, yellowPress);
                text(draw.hDC, face, readText(draw.hwndItem), boldType, onYellow, DT_CENTER);
            }
        } else {
            COLORREF bg = pressed || hovered ? surfaceHover : surfaceWhite;
            COLORREF edge = hovered ? borderHover : borderCtrl;
            roundControl(draw.hDC, bounds, 7, bg, edge);
            const RECT label = area(0, pressed ? 1 : 0, bounds.right, bounds.bottom);
            text(draw.hDC, label, readText(draw.hwndItem), type, inkPrimary, DT_CENTER);
        }
        RestoreDC(draw.hDC, saved);
    }

    bool validateField(int index) {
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
        } else {
            long long maximum = MAX_STOCK;
            if (mode == Receive) maximum = MAX_STOCK - product.stock;
            if (mode == Issue) maximum = product.stock;
            if (mode == Random) maximum = std::min(MAX_PRODUCTS, MAX_PRODUCTS - list.size);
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
                    mode == Issue ? L"出库数量" : L"入库数量";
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
            product.name = utf8(readText(fields[1]));
            product.category = utf8(readText(fields[2]));
            product.stock = static_cast<int>(stock);
            product.warningStock = static_cast<int>(warning);
            status = mode == Add ? addProduct(list, product)
                : updateProductInfo(list, product.id, product.name, product.category,
                                    product.priceFen, product.warningStock);
        } else {
            long long parsed = 0;
            readInteger(fields[0], MAX_STOCK, parsed);
            const int amount = static_cast<int>(parsed);
            if (mode == Receive) status = stockIn(list, product.id, amount);
            if (mode == Issue) status = stockOut(list, product.id, amount);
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
        if (form && message == WM_DRAWITEM) {
            form->drawDialogButton(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));
            return TRUE;
        }
        if (form && (message == WM_CTLCOLORDLG || message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT)) {
            HDC dc = reinterpret_cast<HDC>(wp);
            const HWND child = reinterpret_cast<HWND>(lp);
            const bool input = message == WM_CTLCOLOREDIT ||
                               (form->mode == Edit && child == form->fields[0]);
            SetTextColor(dc, child == form->error ? dangerText :
                             input ? inkPrimary : inkSecondary);
            SetBkColor(dc, input ? surfaceSoft : surfaceWhite);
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
public:
    Dashboard() = default;
    ~Dashboard() {
        for (HFONT type : {regular, strong, badgeFont, icon, controlsFont, controlsBold,
                           controlsSmall, controlsMono}) {
            if (type) DeleteObject(type);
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
        const int windowWidth = std::min(scale.pixels(1280), static_cast<int>(desktop.right - desktop.left));
        const int windowHeight = std::min(scale.pixels(860), static_cast<int>(desktop.bottom - desktop.top));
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

    void focusSearch() {
        if (page == reports) setPage(products);
        SetFocus(controls[searchField]);
        SendMessageW(controls[searchField], EM_SETSEL, 0, -1);
    }

private:
    static constexpr int rail = 216;
    static constexpr int gutter = 24;
    static constexpr int footer = 32;
    static constexpr int kButtonCount = randomItems - overview + 1;

    HWND window = nullptr;
    HINSTANCE appInstance = nullptr;
    std::array<HWND, inventoryTable + 1> controls{};
    HFONT regular = font(14);
    HFONT strong = font(14, FW_BOLD);
    HFONT badgeFont = font(11, FW_BOLD);
    HFONT icon = font(15, FW_NORMAL, L"Segoe MDL2 Assets");
    HFONT controlsFont = nullptr;
    HFONT controlsBold = nullptr;
    HFONT controlsSmall = nullptr;
    HFONT controlsMono = nullptr;
    HIMAGELIST rowSpacing = nullptr;
    HBRUSH inputBrush = CreateSolidBrush(surfaceWhite);
    Scale scale;
    InventorySurface surface;

    // Uiverse 60 FPS Micro-Interaction State (0% CPU when settled)
    bool animating = false;
    bool trackingMouse = false;
    ULONGLONG lastTick = 0;
    float pointerX = 0, pointerY = 0;
    int hoveredCard = -1;       // 0..4 KPI cards
    int hoveredChart = -1;      // 0 = category bars, 1 = health donut
    int hoveredBar = -1;        // 0..3 category bar rows
    std::array<float, 5> cardHover{};
    std::array<float, 2> chartHover{};
    std::array<float, 4> barHover{};
    std::array<float, kButtonCount> btnHover{};
    std::array<bool, kButtonCount> btnGoal{};
    float navIndicatorY = 99.0f;
    float searchFocusAnim = 0.0f;
    float chartIntro = 1.0f;    // sweeps 0 -> 1 on page switch / data load

    int width = 0;
    int height = 0;
    int page = overview;
    int sortColumn = -1;
    bool ascending = true;
    bool dirty = false;
    ProductList list;
    Statistics totals;
    std::vector<Product> low;
    std::vector<Product> visible;
    int outOfStockCount = 0;
    std::vector<CategoryStatistics> categories;
    std::vector<CategoryStatistics> featured;
    std::vector<std::string> filters;
    std::wstring source = L"空白商品表";
    std::wstring notice = L"就绪";

    int left() const { return rail + gutter; }
    int bodyWidth() const { return width - left() - gutter; }
    int cardHeight() const { return height < 690 ? 82 : 96; }
    int cardTop() const { return 96; }
    bool showCards() const { return page == overview || page == reports; }
    int chartTop() const { return showCards() ? cardTop() + cardHeight() + 14 : cardTop(); }
    int chartHeight() const { return height < 690 ? 164 : 182; }
    int tableTop() const { return chartTop() + (showCharts() ? chartHeight() + 14 : 0); }
    bool showCharts() const {
        return showCards() && bodyWidth() >= 500 &&
               height >= (splitToolbar() && page != reports ? 630 : 570);
    }
    bool splitToolbar() const { return bodyWidth() < 760; }
    int searchWidth() const { return std::min(256, bodyWidth() - 32 - (splitToolbar() ? 132 : 520)); }
    int chartWidth() const { return (bodyWidth() - 14) * 60 / 100; }
    HWND table() const { return controls[inventoryTable]; }
    float navTargetY() const { return static_cast<float>(92 + (page - overview) * 42 + 7); }

    std::array<RECT, 5> kpiRects() const {
        std::array<RECT, 5> out{};
        const int w = bodyWidth();
        constexpr int gap = 10;
        const int usable = w - gap * 4;
        const int widths[] = {
            usable * 30 / 100,
            usable * 17 / 100,
            usable * 18 / 100,
            usable * 18 / 100,
            usable - (usable * 30 / 100 + usable * 17 / 100 + usable * 18 / 100 * 2)
        };
        int x = left();
        for (int i = 0; i < 5; ++i) {
            out[i] = area(x, cardTop(), widths[i], cardHeight());
            x += widths[i] + gap;
        }
        return out;
    }

    RECT barChartRect() const { return area(left(), chartTop(), chartWidth(), chartHeight()); }
    RECT healthChartRect() const {
        return area(left() + chartWidth() + 14, chartTop(), bodyWidth() - chartWidth() - 14, chartHeight());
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

    void startAnim() {
        if (animating) return;
        lastTick = GetTickCount64();
        animating = SetTimer(window, kAnimTimer, 16, nullptr) != 0;
    }

    void stopAnim() {
        if (!animating) return;
        KillTimer(window, kAnimTimer);
        animating = false;
    }

    void updateHover(int px, int py) {
        pointerX = static_cast<float>(scale.logical(px));
        pointerY = static_cast<float>(scale.logical(py));
        if (!trackingMouse) {
            TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, window, 0};
            trackingMouse = TrackMouseEvent(&track) != FALSE;
        }

        int nextCard = -1;
        if (showCards()) {
            const auto rects = kpiRects();
            for (int i = 0; i < 5; ++i) {
                if (containsPoint(rects[i], pointerX, pointerY)) {
                    nextCard = i;
                    break;
                }
            }
        }

        int nextChart = -1;
        int nextBar = -1;
        if (showCharts()) {
            const RECT barR = barChartRect();
            const RECT healthR = healthChartRect();
            if (containsPoint(barR, pointerX, pointerY)) {
                nextChart = 0;
                const int rowStep = chartHeight() < 170 ? 26 : 30;
                const int startY = chartTop() + (chartHeight() < 170 ? 48 : 52);
                for (unsigned i = 0; i < featured.size(); ++i) {
                    const int ry = startY + static_cast<int>(i) * rowStep;
                    if (pointerY >= ry - 2 && pointerY < ry + rowStep - 2) {
                        nextBar = static_cast<int>(i);
                        break;
                    }
                }
            } else if (containsPoint(healthR, pointerX, pointerY)) {
                nextChart = 1;
            }
        }

        const bool changed = (nextCard != hoveredCard) || (nextChart != hoveredChart) ||
                             (nextBar != hoveredBar);
        hoveredCard = nextCard;
        hoveredChart = nextChart;
        hoveredBar = nextBar;
        if (changed || hoveredCard >= 0 || hoveredChart >= 0) {
            startAnim();
            if (hoveredCard >= 0 || hoveredChart >= 0) {
                InvalidateRect(window, nullptr, FALSE);
            }
        }
    }

    void handleCardClick(int px, int py) {
        if (!showCards()) return;
        const float x = static_cast<float>(scale.logical(px));
        const float y = static_cast<float>(scale.logical(py));
        const auto rects = kpiRects();
        if (containsPoint(rects[1], x, y) || containsPoint(rects[2], x, y)) {
            setPage(products);
        } else if (containsPoint(rects[3], x, y) || containsPoint(rects[4], x, y)) {
            setPage(alerts);
        }
    }

    void animate() {
        const ULONGLONG now = GetTickCount64();
        const float dt = std::min(50.0f, static_cast<float>(now - lastTick));
        lastTick = now;
        const float fast = 1.0f - std::exp(-dt / 52.0f);
        const float medium = 1.0f - std::exp(-dt / 70.0f);
        const float introStep = dt / 340.0f;

        bool active = false;
        bool redrawMain = false;

        auto approach = [&](float& val, float goal, float rate) {
            if (std::abs(goal - val) < 0.006f) {
                if (val != goal) { val = goal; return true; }
                return false;
            }
            val += (goal - val) * rate;
            active = true;
            return true;
        };

        for (int i = 0; i < 5; ++i) {
            if (approach(cardHover[i], hoveredCard == i ? 1.0f : 0.0f, fast)) redrawMain = true;
        }
        for (int i = 0; i < 2; ++i) {
            if (approach(chartHover[i], hoveredChart == i ? 1.0f : 0.0f, fast)) redrawMain = true;
        }
        for (int i = 0; i < 4; ++i) {
            if (approach(barHover[i], hoveredBar == i ? 1.0f : 0.0f, fast)) redrawMain = true;
        }

        const float navGoal = navTargetY();
        if (std::abs(navGoal - navIndicatorY) < 0.25f) {
            if (navIndicatorY != navGoal) { navIndicatorY = navGoal; redrawMain = true; }
        } else {
            navIndicatorY += (navGoal - navIndicatorY) * medium;
            active = true;
            redrawMain = true;
        }

        const float focusGoal = (GetFocus() == controls[searchField]) ? 1.0f : 0.0f;
        if (approach(searchFocusAnim, focusGoal, fast)) redrawMain = true;

        if (chartIntro < 1.0f) {
            chartIntro = std::min(1.0f, chartIntro + introStep);
            if (chartIntro < 1.0f) active = true;
            redrawMain = true;
        }

        for (int i = 0; i < kButtonCount; ++i) {
            const float goal = btnGoal[i] ? 1.0f : 0.0f;
            if (approach(btnHover[i], goal, fast)) {
                if (controls[overview + i]) InvalidateRect(controls[overview + i], nullptr, FALSE);
            }
        }

        if (redrawMain) InvalidateRect(window, nullptr, FALSE);
        if (!active) stopAnim();
    }

    LRESULT handle(UINT message, WPARAM wp, LPARAM lp) {
        switch (message) {
            case WM_CREATE: scale.dpi = GetDpiForWindow(window); setup(); return 0;
            case WM_SIZE:
                if (wp != SIZE_MINIMIZED) layout();
                else {
                    stopAnim();
                    trackingMouse = false;
                    hoveredCard = -1;
                    hoveredChart = -1;
                    hoveredBar = -1;
                }
                return 0;
            case WM_MOUSEMOVE:
                updateHover(static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)));
                return 0;
            case WM_MOUSELEAVE:
                trackingMouse = false;
                if (hoveredCard != -1 || hoveredChart != -1 || hoveredBar != -1) {
                    hoveredCard = -1;
                    hoveredChart = -1;
                    hoveredBar = -1;
                    startAnim();
                }
                return 0;
            case WM_LBUTTONUP:
                handleCardClick(static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)));
                return 0;
            case WM_SETCURSOR:
                if (LOWORD(lp) == HTCLIENT && (hoveredCard >= 1 && hoveredCard <= 4)) {
                    SetCursor(LoadCursorW(nullptr, IDC_HAND));
                    return TRUE;
                }
                return DefWindowProcW(window, message, wp, lp);
            case WM_TIMER:
                if (wp == kAnimTimer) animate();
                return 0;
            case kMsgButtonHover: {
                const int idx = static_cast<int>(wp) - overview;
                if (idx >= 0 && idx < kButtonCount) {
                    btnGoal[idx] = (lp != 0);
                    startAnim();
                }
                return 0;
            }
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
                    sizes->ptMinTrackSize = {
                        std::min<long>(scale.pixels(820), monitor.rcWork.right - monitor.rcWork.left),
                        std::min<long>(scale.pixels(540), monitor.rcWork.bottom - monitor.rcWork.top)};
                }
                return 0;
            }
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: paint(); return 0;
            case WM_PRINTCLIENT: paintTo(reinterpret_cast<HDC>(wp)); return 0;
            case WM_DRAWITEM: {
                const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
                if (item.CtlID == categoryField) drawCategory(item);
                else drawButton(item);
                return TRUE;
            }
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORLISTBOX: {
                HDC dc = reinterpret_cast<HDC>(wp);
                SetTextColor(dc, inkPrimary);
                SetBkColor(dc, surfaceWhite);
                return reinterpret_cast<LRESULT>(inputBrush);
            }
            case WM_COMMAND: command(LOWORD(wp), HIWORD(wp)); return 0;
            case WM_NOTIFY: return notify(*reinterpret_cast<NMHDR*>(lp));
            case WM_CLOSE:
                if (confirmDiscard(L"退出")) DestroyWindow(window);
                return 0;
            case WM_DESTROY: stopAnim(); PostQuitMessage(0); return 0;
            default: return DefWindowProcW(window, message, wp, lp);
        }
    }

    void setup() {
        const wchar_t* labels[] = {
            L"库存总览", L"商品管理", L"低库存预警", L"分类统计",
            L"导入文件", L"保存到文件", L"载入示例", L"＋ 新增商品",
            L"编辑", L"入库", L"出库", L"随机生成"
        };
        for (int id = overview; id <= randomItems; ++id) {
            controls[id] = child(window, L"BUTTON", labels[id - overview], id,
                                 BS_OWNERDRAW | WS_TABSTOP);
            SetWindowSubclass(controls[id], hoverButtonProc, 2, 0);
        }
        controls[searchField] = child(window, L"EDIT", L"", searchField, WS_TABSTOP | ES_AUTOHSCROLL);
        SendMessageW(controls[searchField], EM_SETCUEBANNER, FALSE,
                     reinterpret_cast<LPARAM>(L"搜索名称或编号"));
        controls[categoryField] = child(window, L"COMBOBOX", L"", categoryField, WS_TABSTOP |
                                        CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL);
        SetWindowSubclass(controls[categoryField], cleanComboProc, 3, 0);
        controls[inventoryTable] = child(window, WC_LISTVIEWW, L"", inventoryTable,
                                         WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL |
                                         LVS_SHOWSELALWAYS | LVS_SHAREIMAGELISTS);
        ListView_SetExtendedListViewStyle(table(), LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER |
                                          LVS_EX_INFOTIP | LVS_EX_LABELTIP);
        ListView_SetBkColor(table(), surfaceWhite);
        ListView_SetTextColor(table(), inkPrimary);
        ListView_SetTextBkColor(table(), surfaceWhite);
        SetWindowSubclass(ListView_GetHeader(table()), headerPaint, 1,
                          reinterpret_cast<DWORD_PTR>(this));
        applyControlFonts();
        rebuildColumns();
        if (loadSample()) notice = L"已载入示例数据";
        navIndicatorY = navTargetY();
        refreshData();
    }

    void applyControlFonts() {
        for (HFONT* f : {&controlsFont, &controlsBold, &controlsSmall, &controlsMono}) {
            if (*f) { DeleteObject(*f); *f = nullptr; }
        }
        controlsFont = font(scale.pixels(13));
        controlsBold = font(scale.pixels(13), FW_SEMIBOLD);
        controlsSmall = font(scale.pixels(12), FW_SEMIBOLD);
        controlsMono = font(scale.pixels(12), FW_NORMAL, L"Consolas");
        const WPARAM handle = reinterpret_cast<WPARAM>(controlsFont);
        for (int id = overview; id <= inventoryTable; ++id) {
            if (controls[id]) SendMessageW(controls[id], WM_SETFONT, handle, TRUE);
        }
        if (table()) {
            SendMessageW(ListView_GetHeader(table()), WM_SETFONT,
                         reinterpret_cast<WPARAM>(controlsSmall), TRUE);
            const HIMAGELIST spacing = ImageList_Create(1, scale.pixels(38), ILC_COLOR32, 1, 1);
            if (spacing) {
                ListView_SetImageList(table(), spacing, LVSIL_SMALL);
                if (rowSpacing) ImageList_Destroy(rowSpacing);
                rowSpacing = spacing;
            }
        }
        if (controls[categoryField]) {
            SendMessageW(controls[categoryField], CB_SETITEMHEIGHT, -1, scale.pixels(26));
            SendMessageW(controls[categoryField], CB_SETITEMHEIGHT, 0, scale.pixels(34));
        }
    }

    void layout() {
        if (!table()) return;
        RECT client{};
        GetClientRect(window, &client);
        width = scale.logical(client.right);
        height = scale.logical(client.bottom);
        if (width < 490 || height < 340) return;
        const auto place = [this](HWND control, int x, int y, int w, int h) {
            scale.place(control, x, y, w, h);
        };

        // Leave 4px on left of nav buttons for the spring-sliding golden indicator pill!
        for (int id = overview; id <= reports; ++id) {
            place(controls[id], 18, 92 + (id - overview) * 42, rail - 32, 36);
        }
        place(controls[importFile], width - gutter - 196, 26, 84, 35);
        place(controls[saveFile], width - gutter - 104, 26, 104, 35);
        place(controls[sampleFile], 14, height - 50, rail - 28, 34);

        const int top = tableTop();
        const int x = left() + 16;
        const int right = width - gutter - 16;
        const bool reportPage = page == reports;
        for (int id = addItem; id <= categoryField; ++id) {
            ShowWindow(controls[id], reportPage ? SW_HIDE : SW_SHOWNA);
        }
        const bool split = splitToolbar();
        const int searchW = this->searchWidth();
        const int selectCategoryX = x + searchW + 8;
        const int actionsX = split ? std::min(right, x + 372) : right;
        const int actionsY = top + (split ? 88 : 44);
        const bool smallWindow = right - x < 400;
        const int hintSpace = searchW >= 200 ? 60 : 8;
        place(controls[searchField], x + 32, top + 51, std::max(30, searchW - 32 - hintSpace), 22);
        place(controls[categoryField], selectCategoryX + 1, top + 45, 112, 272);
        place(controls[addItem], actionsX - 98, actionsY, 98, 35);
        place(controls[randomItems], actionsX - 182, actionsY, 76, 34);
        place(controls[issueStock], actionsX - 246, actionsY, 50, 34);
        place(controls[receiveStock], actionsX - 302, actionsY, 50, 34);
        place(controls[editItem], actionsX - 358, actionsY, 50, 34);
        if (smallWindow && !reportPage) {
            const int actionWidth = (right - x) / 5;
            const int ids[] = {editItem, receiveStock, issueStock, randomItems, addItem};
            for (int i = 0; i < 5; ++i)
                place(controls[ids[i]], x + actionWidth * i, actionsY, actionWidth - 4, 34);
        }

        const int tableY = top + (reportPage ? 48 : split ? 132 : 90);
        const int tableWidth = bodyWidth() - 32;
        const int tableHeight = std::max(40, height - footer - tableY - 18);
        place(table(), x + 1, tableY + 1, tableWidth - 2, tableHeight - 2);
        const int stockWidths[] = {13, 24, 14, 13, 11, 11, 14};
        const int narrowStockWidths[] = {14, 21, 13, 13, 11, 12, 16};
        const int reportWidths[] = {34, 18, 20, 28};
        const int usable = scale.pixels(tableWidth - 2) - GetSystemMetricsForDpi(SM_CXVSCROLL, scale.dpi) - 2;
        for (int column = 0; column < (reportPage ? 4 : 7); ++column) {
            const int fraction = reportPage ? reportWidths[column] :
                                 split ? narrowStockWidths[column] : stockWidths[column];
            ListView_SetColumnWidth(table(), column, std::max(40, usable * fraction / 100));
        }
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }

    void rebuildColumns() {
        while (ListView_DeleteColumn(table(), 0)) {}
        const wchar_t* stock[] = {L"商品编号", L"商品名称", L"类别", L"单价", L"库存", L"预警值", L"库存状态"};
        const wchar_t* report[] = {L"商品类别", L"商品种类", L"库存数量", L"库存金额（元）"};
        for (int i = 0; i < (page == reports ? 4 : 7); ++i) {
            LVCOLUMNW column{};
            column.mask = LVCF_TEXT | LVCF_FMT;
            column.pszText = const_cast<wchar_t*>(page == reports ? report[i] : stock[i]);
            column.fmt = (page == reports ? i > 0 : i >= 3 && i <= 5) ? LVCFMT_RIGHT : LVCFMT_LEFT;
            ListView_InsertColumn(table(), i, &column);
        }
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
        source = L"示例数据";
        dirty = false;
        return true;
    }

    void triggerChartIntro() {
        chartIntro = 0.0f;
        startAnim();
    }

    void refreshData(bool animateCharts = false) {
        calculateStatistics(list, totals);
        calculateCategoryStatistics(list, categories);
        featured.resize(std::min<std::size_t>(4, categories.size()));
        std::partial_sort_copy(categories.begin(), categories.end(), featured.begin(), featured.end(),
                               [](const CategoryStatistics& a, const CategoryStatistics& b) {
            if (a.totals.totalValueFen == b.totals.totalValueFen) return a.category < b.category;
            return a.totals.totalValueFen > b.totals.totalValueFen;
        });
        findLowStock(list, low);
        outOfStockCount = 0;
        for (int i = 0; i < list.size; ++i) {
            if (list.data[i].stock == 0) ++outOfStockCount;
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
        if (controls[alerts]) InvalidateRect(controls[alerts], nullptr, FALSE);
        if (animateCharts) triggerChartIntro();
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
        const int selectedRow = ListView_GetNextItem(table(), -1, LVNI_SELECTED);
        const std::string selectedId = selectedRow >= 0 && selectedRow < static_cast<int>(visible.size())
            ? visible[selectedRow].id : std::string{};
        SendMessageW(table(), WM_SETREDRAW, FALSE, 0);
        ListView_DeleteAllItems(table());
        visible.clear();
        if (page == reports) {
            int row = 0;
            for (const auto& category : categories) {
                insertRow(row++, {wide(category.category), number(category.totals.productKinds),
                                  number(category.totals.totalStock), money(category.totals.totalValueFen)});
            }
        } else {
            const std::string keyword = utf8(readText(controls[searchField]));
            const int filter = static_cast<int>(SendMessageW(controls[categoryField], CB_GETCURSEL, 0, 0));
            std::vector<Product> candidates;
            if (sortColumn == 3 || sortColumn == 4) {
                sortProducts(list, sortColumn == 3 ? SortKey::Price : SortKey::Stock, ascending, candidates);
            } else {
                candidates.assign(list.data, list.data + list.size);
            }
            for (const auto& item : candidates) {
                if (page == alerts && item.stock > item.warningStock) continue;
                if (filter > 0 && item.category != filters[filter - 1]) continue;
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
                                  money(item.priceFen), number(item.stock), number(item.warningStock),
                                  stockRank(item) == 0 ? L"缺货" : stockRank(item) == 1 ? L"低库存" : L"正常"});
                if (item.id == selectedId) {
                    ListView_SetItemState(table(), row - 1, LVIS_SELECTED | LVIS_FOCUSED,
                                          LVIS_SELECTED | LVIS_FOCUSED);
                }
            }
        }
        updateSelection();
        SendMessageW(table(), WM_SETREDRAW, TRUE, 0);
        InvalidateRect(table(), nullptr, TRUE);
        InvalidateRect(window, nullptr, FALSE);
    }

    static int stockRank(const Product& item) {
        return item.stock == 0 ? 0 : (item.stock <= item.warningStock ? 1 : 2);
    }

    void updateSelection() {
        const bool selected = page != reports && ListView_GetNextItem(table(), -1, LVNI_SELECTED) >= 0;
        for (int id : {editItem, receiveStock, issueStock}) EnableWindow(controls[id], selected);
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
        fill(dc, client, surfaceSoft);
        const int pad = app.scale.pixels(12);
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
            if (sorted) rect.right -= app.scale.pixels(16);
            text(dc, rect, label, app.controlsSmall, sorted ? yellowDeep : inkSecondary,
                 (item.fmt & HDF_RIGHT) ? DT_RIGHT : DT_LEFT);
            if (sorted) {
                RECT arrow = rect;
                arrow.left = rect.right + 1;
                arrow.right += app.scale.pixels(16);
                text(dc, arrow, (item.fmt & HDF_SORTUP) ? L"↑" : L"↓", app.controlsSmall,
                     brandYellow, DT_CENTER);
            }
        }
        RECT rule = client;
        rule.top = std::max(rule.top, rule.bottom - app.scale.pixels(1));
        fill(dc, rule, borderHair);
        EndPaint(header, &paint);
        return 0;
    }

    LRESULT notify(const NMHDR& header) {
        if (header.hwndFrom != table()) return 0;
        if (header.code == LVN_GETEMPTYMARKUP) {
            auto& markup = const_cast<NMLVEMPTYMARKUP&>(reinterpret_cast<const NMLVEMPTYMARKUP&>(header));
            markup.dwFlags = EMF_CENTERED;
            const wchar_t* message = page == reports ? L"暂无分类记录" :
                page == alerts ? L"暂无待补货商品" : L"没有匹配的商品";
            lstrcpynW(markup.szMarkup, message, ARRAYSIZE(markup.szMarkup));
            return TRUE;
        }
        if (header.code == LVN_ITEMCHANGED) updateSelection();
        if (header.code == LVN_COLUMNCLICK && page != reports) {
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
        if (header.code == NM_DBLCLK && page != reports) openForm(Form::Edit);
        if (header.code != NM_CUSTOMDRAW) return 0;

        auto& draw = const_cast<NMLVCUSTOMDRAW&>(reinterpret_cast<const NMLVCUSTOMDRAW&>(header));
        if (draw.nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
        if (draw.nmcd.dwDrawStage == CDDS_ITEMPREPAINT) return CDRF_NOTIFYSUBITEMDRAW;
        if (draw.nmcd.dwDrawStage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM)) {
            const int row = static_cast<int>(draw.nmcd.dwItemSpec);
            const int col = draw.iSubItem;
            RECT cell{};
            ListView_GetSubItemRect(table(), row, col, LVIR_BOUNDS, &cell);
            if (col == 0) {
                cell.right = cell.left + ListView_GetColumnWidth(table(), 0);
            }
            if (cell.right <= cell.left) return CDRF_SKIPDEFAULT;

            const bool selected = (ListView_GetItemState(table(), row, LVIS_SELECTED) & LVIS_SELECTED) != 0;
            const COLORREF bg = selected ? yellowSoft : surfaceWhite;
            HDC dc = draw.nmcd.hdc;
            fill(dc, cell, bg);

            RECT rule = cell;
            rule.top = std::max(cell.top, cell.bottom - 1);
            fill(dc, rule, rowDivider);

            if (selected && col == 0) {
                RECT bar = cell;
                bar.right = std::min(cell.right, cell.left + scale.pixels(3));
                fill(dc, bar, brandYellow);
            }

            wchar_t buffer[256]{};
            ListView_GetItemText(table(), row, col, buffer, 256);
            const std::wstring value(buffer);
            const int pad = scale.pixels(12);
            RECT inner = cell;
            inner.left += pad;
            inner.right -= pad;

            if ((page == reports && col == 0) || (page != reports && col == 2)) {
                SIZE sz{};
                HGDIOBJ old = SelectObject(dc, controlsSmall);
                GetTextExtentPoint32W(dc, value.c_str(), static_cast<int>(value.size()), &sz);
                SelectObject(dc, old);
                const int chipPadX = scale.pixels(8);
                const int chipH = scale.pixels(22);
                const int chipW = std::min(inner.right - inner.left, sz.cx + chipPadX * 2);
                const int chipTop = (cell.top + cell.bottom - chipH) / 2;
                RECT chip = {inner.left, chipTop, inner.left + chipW, chipTop + chipH};
                roundControl(dc, chip, scale.pixels(5), selected ? surfaceWhite : chipBg,
                             selected ? yellowBorder : chipBg);
                text(dc, chip, value, controlsSmall, inkSecondary, DT_CENTER);
                return CDRF_SKIPDEFAULT;
            }

            if (page != reports && col == 6 && row >= 0 && row < static_cast<int>(visible.size())) {
                const int rank = stockRank(visible[row]);
                const COLORREF pBg = rank == 0 ? dangerBg : rank == 1 ? yellowSoft : okBg;
                const COLORREF pEdge = rank == 0 ? dangerBorder : rank == 1 ? yellowBorder : okBorder;
                const COLORREF pFg = rank == 0 ? dangerText : rank == 1 ? yellowDeep : okText;
                const COLORREF pDot = rank == 0 ? dangerText : rank == 1 ? brandYellow : okText;

                SIZE sz{};
                HGDIOBJ old = SelectObject(dc, controlsSmall);
                GetTextExtentPoint32W(dc, value.c_str(), static_cast<int>(value.size()), &sz);
                SelectObject(dc, old);
                const int pillH = scale.pixels(22);
                const int dotR = scale.pixels(3);
                const int pillW = std::min(inner.right - inner.left, sz.cx + scale.pixels(26));
                const int pillTop = (cell.top + cell.bottom - pillH) / 2;
                RECT pill = {inner.left, pillTop, inner.left + pillW, pillTop + pillH};
                roundControl(dc, pill, pillH / 2, pBg, pEdge);
                drawDot(dc, pill.left + scale.pixels(10), (pill.top + pill.bottom) / 2, dotR, pDot);
                RECT txt = pill;
                txt.left += scale.pixels(17);
                txt.right -= scale.pixels(6);
                text(dc, txt, value, controlsSmall, pFg, DT_LEFT);
                return CDRF_SKIPDEFAULT;
            }

            const bool rightAlign = (page == reports ? col > 0 : (col >= 3 && col <= 5));
            HFONT cellFont = controlsFont;
            COLORREF fg = inkPrimary;
            if (page == reports) {
                if (col == 3) cellFont = controlsBold;
            } else {
                if (col == 0) { cellFont = controlsMono; fg = inkSecondary; }
                else if (col == 1 || col == 4) { cellFont = controlsBold; }
                else if (col == 5) { fg = inkTertiary; }
            }
            text(dc, inner, value, cellFont, fg, rightAlign ? DT_RIGHT : DT_LEFT);
            return CDRF_SKIPDEFAULT;
        }
        return CDRF_DODEFAULT;
    }

    void setPage(int next) {
        if (page == next) return;
        const bool changeColumns = page == reports || next == reports;
        const bool enteringDashboard = (next == overview || next == reports);
        page = next;
        hoveredCard = -1;
        hoveredChart = -1;
        hoveredBar = -1;
        if (changeColumns) {
            sortColumn = -1;
            rebuildColumns();
        }
        layout();
        refreshTable();
        if (enteringDashboard) triggerChartIntro();
        startAnim();
        for (int id = overview; id <= reports; ++id) InvalidateRect(controls[id], nullptr, TRUE);
    }

    bool confirmDiscard(const wchar_t* action) {
        if (!dirty) return true;
        const std::wstring warning = L"还有未保存的修改。确定放弃修改并" + std::wstring(action) + L"吗？";
        return MessageBoxW(window, warning.c_str(), L"未保存的修改",
                           MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES;
    }

    void exchangeFile(bool save) {
        std::array<wchar_t, 32768> path{};
        if (save) lstrcpyW(path.data(), L"库存记录.txt");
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
        const Status status = save ? saveToFile(list, location) : loadFromFile(list, location);
        if (status != Status::Ok) {
            MessageBoxW(window, statusText(status), save ? L"保存失败" : L"导入失败", MB_ICONWARNING);
            return;
        }
        source = path.data() + dialog.nFileOffset;
        dirty = false;
        notice = save ? L"数据已保存" : L"已导入库存数据";
        refreshData(!save);
    }

    void openForm(Form::Mode mode) {
        Product selected;
        if (mode != Form::Add && mode != Form::Random) {
            const int row = ListView_GetNextItem(table(), -1, LVNI_SELECTED);
            if (row < 0 || row >= static_cast<int>(visible.size())) return;
            selected = visible[row];
        }
        Form form(mode, list, selected, scale.dpi);
        if (!form.open(window, appInstance)) return;
        dirty = true;
        if (mode == Form::Add || mode == Form::Random) {
            SetWindowTextW(controls[searchField], L"");
            SendMessageW(controls[categoryField], CB_SETCURSEL, 0, 0);
            if (page == alerts) setPage(products);
        }
        notice = std::wstring(form.title()) + L"成功";
        refreshData(true);
    }

    void command(int id, int code) {
        if (id == searchField && (code == EN_SETFOCUS || code == EN_KILLFOCUS)) {
            startAnim();
            InvalidateRect(window, nullptr, FALSE);
            return;
        }
        if ((id == searchField && code == EN_CHANGE) ||
            (id == categoryField && code == CBN_SELCHANGE)) {
            refreshTable();
            return;
        }
        if (code != BN_CLICKED) return;
        switch (id) {
            case overview: case products: case alerts: case reports: setPage(id); break;
            case addItem: openForm(Form::Add); break;
            case editItem: openForm(Form::Edit); break;
            case receiveStock: openForm(Form::Receive); break;
            case issueStock: openForm(Form::Issue); break;
            case randomItems: openForm(Form::Random); break;
            case importFile: exchangeFile(false); break;
            case saveFile: exchangeFile(true); break;
            case sampleFile:
                if (!confirmDiscard(L"载入示例")) break;
                if (loadSample()) {
                    notice = L"已载入示例数据";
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
        fill(draw.hDC, draw.rcItem, selected && !closed ? yellowSoft : surfaceWhite);
        const unsigned index = draw.itemID;
        std::wstring label = L"全部类别";
        if (index > 0 && index <= filters.size()) label = wide(filters[index - 1]);
        RECT bounds = draw.rcItem;
        bounds.left += scale.pixels(9);
        bounds.right -= scale.pixels(6);
        text(draw.hDC, bounds, label, controlsFont, selected && !closed ? yellowDeep : inkPrimary);
        if ((draw.itemState & ODS_FOCUS) && !closed) {
            RECT focus = draw.rcItem;
            InflateRect(&focus, -1, -1);
            DrawFocusRect(draw.hDC, &focus);
        }
    }

    // Uiverse-inspired Tactile 3D Sheen CTA + Sliding Curtain Secondary Buttons
    void drawButton(const DRAWITEMSTRUCT& draw) {
        const int id = static_cast<int>(draw.CtlID);
        const int idx = id - overview;
        const float hoverT = (idx >= 0 && idx < kButtonCount) ? btnHover[idx] : 0.0f;
        const bool navigation = id >= overview && id <= reports;
        const bool onSidebar = navigation || id == sampleFile;
        const bool primary = id == addItem || id == saveFile;
        const bool disabled = (draw.itemState & ODS_DISABLED) != 0;
        const bool pressed = (draw.itemState & ODS_SELECTED) != 0;
        const bool active = navigation && id == page;
        const COLORREF parentBg = onSidebar ? surfaceWhite : (id >= addItem ? surfaceWhite : canvas);
        fill(draw.hDC, draw.rcItem, parentBg);

        const int saved = SaveDC(draw.hDC);
        scale.map(draw.hDC);
        const RECT bounds = area(0, 0, scale.logical(draw.rcItem.right), scale.logical(draw.rcItem.bottom));
        const bool keyboardFocus = (draw.itemState & ODS_FOCUS) && !(draw.itemState & ODS_NOFOCUSRECT);

        if (primary) {
            // Uiverse Tactile 3D Push Button + Diagonal Silk Sheen Sweep on Hover
            if (!pressed) {
                roundControl(draw.hDC, bounds, 7, yellowLip, yellowLip);
                RECT face = bounds;
                face.bottom -= 2;
                const COLORREF faceColor = mixColor(brandYellow, yellowHover, hoverT * 0.45f);
                roundControl(draw.hDC, face, 7, faceColor, faceColor);

                // Diagonal silk sheen gliding across button when hovering
                if (hoverT > 0.03f && hoverT < 0.98f) {
                    const int w = face.right - face.left;
                    const int h = face.bottom - face.top;
                    const int sweepX = static_cast<int>(-28.0f + (w + 56.0f) * hoverT);
                    const int rPx = scale.pixels(7);
                    HRGN clip = CreateRoundRectRgn(scale.pixels(face.left), scale.pixels(face.top),
                                                   scale.pixels(face.right) + 1, scale.pixels(face.bottom) + 1,
                                                   rPx * 2, rPx * 2);
                    if (clip) {
                        SelectClipRgn(draw.hDC, clip);
                        POINT pts[4] = {
                            {sweepX, face.top},
                            {sweepX + 18, face.top},
                            {sweepX + 4, face.bottom},
                            {sweepX - 14, face.bottom}
                        };
                        HBRUSH sheenBrush = CreateSolidBrush(yellowSheen);
                        HPEN sheenPen = CreatePen(PS_SOLID, 1, yellowSheen);
                        HGDIOBJ ob = SelectObject(draw.hDC, sheenBrush);
                        HGDIOBJ op = SelectObject(draw.hDC, sheenPen);
                        Polygon(draw.hDC, pts, 4);
                        SelectObject(draw.hDC, op);
                        SelectObject(draw.hDC, ob);
                        DeleteObject(sheenPen);
                        DeleteObject(sheenBrush);
                        SelectClipRgn(draw.hDC, nullptr);
                        DeleteObject(clip);
                    }
                    (void)h;
                }
                text(draw.hDC, face, readText(draw.hwndItem), strong, onYellow, DT_CENTER);
            } else {
                RECT face = bounds;
                face.top += 2;
                roundControl(draw.hDC, face, 7, yellowPress, yellowPress);
                text(draw.hDC, face, readText(draw.hwndItem), strong, onYellow, DT_CENTER);
            }
        } else if (navigation) {
            const COLORREF bg = active ? yellowSoft : mixColor(surfaceWhite, surfaceHover, hoverT);
            const COLORREF edge = active ? yellowBorder : bg;
            const COLORREF fg = active ? inkPrimary : mixColor(inkSecondary, inkPrimary, hoverT);
            roundControl(draw.hDC, bounds, 7, bg, edge);

            const wchar_t* symbols[] = {L"\uE80F", L"\uE7B8", L"\uE7BA", L"\uE9D9"};
            const COLORREF icoCol = active ? yellowDeep : mixColor(inkTertiary, inkSecondary, hoverT);
            text(draw.hDC, area(11, 0, 18, bounds.bottom), symbols[id - overview], icon, icoCol, DT_CENTER);
            const bool showAlertBadge = (id == alerts && !low.empty());
            const int labelRight = showAlertBadge ? bounds.right - 40 : bounds.right - 8;
            text(draw.hDC, area(36, 0, labelRight - 36, bounds.bottom), readText(draw.hwndItem),
                 active ? strong : regular, fg);
            if (showAlertBadge) {
                const std::wstring countStr = low.size() > 99 ? L"99+" : std::to_wstring(low.size());
                const int bw = countStr.size() > 2 ? 32 : countStr.size() > 1 ? 26 : 22;
                const RECT badge = area(bounds.right - bw - 8, (bounds.bottom - 19) / 2, bw, 19);
                roundControl(draw.hDC, badge, 9, active ? surfaceWhite : yellowSoft, yellowBorder);
                text(draw.hDC, badge, countStr, badgeFont, yellowDeep, DT_CENTER);
            }
        } else {
            // Uiverse Left-to-Right Sliding Curtain Fill Secondary Buttons
            COLORREF baseBg = disabled ? surfaceSoft : surfaceWhite;
            COLORREF curtainBg = surfaceHover;
            COLORREF targetEdge = borderHover;
            COLORREF targetFg = inkPrimary;
            COLORREF restFg = disabled ? inkTertiary : (id == sampleFile ? inkSecondary : inkPrimary);
            if (id == receiveStock) {
                curtainBg = okBg;
                targetEdge = okBorder;
                targetFg = okText;
            } else if (id == issueStock || id == sampleFile) {
                curtainBg = yellowSoft;
                targetEdge = brandYellow;
                targetFg = yellowDeep;
            }
            const float fillAmt = disabled ? 0.0f : (pressed ? 1.0f : easeOutCubic(hoverT));
            const COLORREF edge = disabled ? borderHair : mixColor(borderCtrl, targetEdge, fillAmt);
            const COLORREF fg = disabled ? inkTertiary : mixColor(restFg, targetFg, fillAmt);

            roundControl(draw.hDC, bounds, 7, baseBg, edge);
            if (fillAmt > 0.02f) {
                const int rPx = scale.pixels(7);
                HRGN clip = CreateRoundRectRgn(scale.pixels(bounds.left + 1), scale.pixels(bounds.top + 1),
                                               scale.pixels(bounds.right - 1), scale.pixels(bounds.bottom - 1),
                                               rPx * 2, rPx * 2);
                if (clip) {
                    SelectClipRgn(draw.hDC, clip);
                    const int curtainW = static_cast<int>(std::lround((bounds.right - bounds.left) * fillAmt));
                    fill(draw.hDC, area(bounds.left, bounds.top, curtainW, bounds.bottom - bounds.top), curtainBg);
                    SelectClipRgn(draw.hDC, nullptr);
                    DeleteObject(clip);
                }
                roundControl(draw.hDC, bounds, 7, baseBg, edge, true);
            }
            const RECT label = area(0, pressed ? 1 : 0, bounds.right, bounds.bottom);
            text(draw.hDC, label, readText(draw.hwndItem), regular, fg, DT_CENTER);
        }

        if (keyboardFocus) {
            RECT focus = bounds;
            InflateRect(&focus, -3, -3);
            roundControl(draw.hDC, focus, 5, parentBg, primary ? onYellow : brandYellow, true);
        }
        RestoreDC(draw.hDC, saved);
    }

    void drawCards() {
        const std::wstring values[] = {
            money(totals.totalValueFen),
            number(totals.productKinds),
            number(totals.totalStock),
            number(low.size()),
            number(outOfStockCount)
        };
        const wchar_t* labels[] = {L"库存金额", L"商品种类", L"库存总量", L"低库存商品", L"缺货"};
        const std::wstring captions[] = {
            L"实时库存总货值",
            L"已用容量 " + percentText(static_cast<double>(totals.productKinds) / MAX_PRODUCTS),
            L"在库总件数",
            low.empty() ? L"库存水平健康" : L"点击查看待补货",
            outOfStockCount > 0 ? L"点击优先补货" : L"当前无缺货"
        };

        const auto rects = kpiRects();
        const int h = cardHeight();
        const bool compact = h < 88;

        for (int i = 0; i < 5; ++i) {
            const float lift = easeOutCubic(cardHover[i]);
            RECT cardRect = rects[i];
            const int liftPx = static_cast<int>(std::lround(-2.5f * lift));
            OffsetRect(&cardRect, 0, liftPx);

            const COLORREF hoverEdge = (i == 4 && outOfStockCount > 0) ? dangerBorder : yellowBorder;
            const COLORREF stroke = mixColor(borderHair, hoverEdge, lift);
            surface.card(cardRect, surfaceWhite, stroke, 10, lift);

            // Uiverse Cursor-Following Radial Warm-Gold Spotlight Glow inside hovered card
            if (lift > 0.01f) {
                surface.spotlight(cardRect, 10, pointerX, pointerY + liftPx, brandYellow, 0.11f * lift);
            }

            if (i == 0) {
                surface.topStripe(cardRect, 10, 3.0f, brandYellow);
                surface.beacon(static_cast<float>(cardRect.right - 16),
                               static_cast<float>(cardRect.top + 19), brandYellow, lift);
            } else if (i == 3) {
                surface.hazardStripe(cardRect, 10, 4.0f, brandYellow, surfaceWhite);
                if (!low.empty()) {
                    surface.beacon(static_cast<float>(cardRect.right - 16),
                                   static_cast<float>(cardRect.top + 20), brandYellow, lift);
                }
            } else if (i == 4 && outOfStockCount > 0) {
                surface.topStripe(cardRect, 10, 3.0f, dangerText);
                surface.beacon(static_cast<float>(cardRect.right - 16),
                               static_cast<float>(cardRect.top + 19), dangerText, lift);
            }

            const int w = cardRect.right - cardRect.left;
            const int x = cardRect.left;
            const int top = cardRect.top;
            const int pad = w < 118 ? 10 : 15;
            surface.text(area(x + pad, top + 10, w - pad * 2 - 14, 20),
                         labels[i], Lettering::Small, inkSecondary);

            Lettering fontSize = (w < 138 || values[i].size() > 11)
                ? Lettering::CompactFigure : Lettering::Figure;
            if (values[i].size() > 14 && w < 190) fontSize = Lettering::SubHeading;

            const COLORREF valueColor =
                (i == 3 && !low.empty()) ? yellowDeep :
                (i == 4 && outOfStockCount > 0) ? dangerText : inkPrimary;

            surface.text(area(x + pad, top + (compact ? 32 : 34), w - pad * 2, compact ? 30 : 34),
                         values[i], fontSize, valueColor);

            if (!compact) {
                surface.text(area(x + pad, top + h - 24, w - pad * 2, 16),
                             captions[i], Lettering::Micro,
                             lift > 0.3f && i >= 1 ? yellowDeep : inkTertiary);
            }
        }
    }

    void drawCharts() {
        const float intro = easeOutCubic(chartIntro);
        const int h = chartHeight();

        // Left Card: Top 4 Category Value Bars
        const float barLift = easeOutCubic(chartHover[0]);
        RECT plotRect = barChartRect();
        OffsetRect(&plotRect, 0, static_cast<int>(std::lround(-2.0f * barLift)));
        const int plotX = plotRect.left;
        const int y = plotRect.top;
        const int plotWidth = plotRect.right - plotRect.left;

        surface.card(plotRect, surfaceWhite, mixColor(borderHair, yellowBorder, barLift * 0.85f), 10, barLift);
        if (barLift > 0.01f) {
            surface.spotlight(plotRect, 10, pointerX, pointerY - 2.0f * barLift, brandYellow, 0.08f * barLift);
        }

        surface.text(area(plotX + 18, y + 14, 180, 22), L"分类库存金额", Lettering::Heading, inkPrimary);
        surface.text(area(plotX + plotWidth - 190, y + 15, 172, 20), L"金额最高的四个类别",
                     Lettering::Micro, inkTertiary, DWRITE_TEXT_ALIGNMENT_TRAILING);

        if (featured.empty()) {
            surface.text(area(plotX + 18, y + 72, plotWidth - 36, 48), L"暂无分类数据",
                         Lettering::Small, inkTertiary, DWRITE_TEXT_ALIGNMENT_CENTER);
        } else {
            const int rowStep = h < 170 ? 26 : 30;
            const int startY = y + (h < 170 ? 48 : 52);
            const long long maximum = featured[0].totals.totalValueFen;
            for (unsigned i = 0; i < featured.size(); ++i) {
                const float bh = easeOutCubic(barHover[i]);
                const int rowY = startY + static_cast<int>(i) * rowStep;
                if (bh > 0.02f) {
                    surface.box(area(plotX + 10, rowY - 2, plotWidth - 20, rowStep - 4),
                                yellowSoft, 6, 0.85f * bh);
                }
                const int labelW = 68;
                const int valW = 128;
                const int barX = plotX + 18 + labelW + 8;
                const int trackW = std::max(40, plotWidth - 36 - labelW - valW - 18);
                const long long amount = featured[i].totals.totalValueFen;
                const int fullBarW = maximum > 0
                    ? std::max(amount > 0 ? 4 : 0, static_cast<int>(static_cast<double>(amount) / maximum * trackW))
                    : 0;
                const int barW = static_cast<int>(std::lround(fullBarW * intro));
                const int share = totals.totalValueFen > 0
                    ? static_cast<int>((amount * 100 + totals.totalValueFen / 2) / totals.totalValueFen)
                    : 0;
                const int barThick = bh > 0.4f ? 8 : 7;

                surface.text(area(plotX + 18, rowY, labelW, 22), wide(featured[i].category),
                             Lettering::Small, bh > 0.3f ? yellowDeep : inkPrimary);
                surface.box(area(barX, rowY + 8, trackW, barThick), chartTrack, barThick * 0.5f);
                if (barW > 0) {
                    const COLORREF fillBar = mixColor(barColors[i % 4], brandYellow, bh * (i == 0 ? 0.0f : 0.65f));
                    surface.box(area(barX, rowY + 8, barW, barThick), fillBar, barThick * 0.5f);
                }
                surface.text(area(barX + trackW + 8, rowY, valW - 36, 22), money(amount),
                             Lettering::Small, inkPrimary, DWRITE_TEXT_ALIGNMENT_TRAILING);
                surface.text(area(plotX + plotWidth - 48, rowY, 30, 22),
                             std::to_wstring(share) + L"%",
                             Lettering::Micro, bh > 0.3f ? yellowDeep : inkTertiary,
                             DWRITE_TEXT_ALIGNMENT_TRAILING);
            }
        }

        // Right Card: Inventory Health Donut Ring + 3-Item Legend
        const float healthLift = easeOutCubic(chartHover[1]);
        RECT health = healthChartRect();
        OffsetRect(&health, 0, static_cast<int>(std::lround(-2.0f * healthLift)));
        const int healthW = health.right - health.left;
        const int hy = health.top;

        surface.card(health, surfaceWhite, mixColor(borderHair, yellowBorder, healthLift * 0.85f), 10, healthLift);
        if (healthLift > 0.01f) {
            surface.spotlight(health, 10, pointerX, pointerY - 2.0f * healthLift, brandYellow, 0.08f * healthLift);
        }

        surface.text(area(health.left + 18, hy + 14, 140, 22), L"库存状态", Lettering::Heading, inkPrimary);
        surface.text(area(health.right - 148, hy + 15, 130, 20), L"按商品种类统计",
                     Lettering::Micro, inkTertiary, DWRITE_TEXT_ALIGNMENT_TRAILING);

        const int count = totals.productKinds;
        const int warningTotal = static_cast<int>(low.size());
        const int lowOnly = std::max(0, warningTotal - outOfStockCount);
        const int normal = std::max(0, count - warningTotal);
        const int percent = count > 0 ? (normal * 100 + count / 2) / count : 0;

        const bool narrowHealth = healthW < 290;
        const float radius = (narrowHealth ? 34.0f : 41.0f) + healthLift * 1.2f;
        const float strokeW = (narrowHealth ? 8.0f : 9.5f) + healthLift * 0.6f;
        const float cx = static_cast<float>(health.left) + (narrowHealth ? 56.0f : 72.0f);
        const float cy = static_cast<float>(hy) + (h < 170 ? 104.0f : 110.0f);

        surface.ring(cx, cy, radius, strokeW, chartTrack, 0, 360);
        if (count > 0 && intro > 0.01f) {
            const float normDeg = 360.0f * static_cast<float>(normal) / static_cast<float>(count) * intro;
            const float lowDeg = 360.0f * static_cast<float>(lowOnly) / static_cast<float>(count) * intro;
            const float zeroDeg = 360.0f * static_cast<float>(outOfStockCount) / static_cast<float>(count) * intro;
            if (normDeg > 0.2f) surface.ring(cx, cy, radius, strokeW, ringNormal, 0.0f, normDeg);
            if (lowDeg > 0.2f) surface.ring(cx, cy, radius, strokeW, brandYellow, normDeg, lowDeg);
            if (zeroDeg > 0.2f) surface.ring(cx, cy, radius, strokeW, dangerText, normDeg + lowDeg, zeroDeg);
        }

        const int centerW = static_cast<int>(radius * 2.0f);
        surface.text(area(static_cast<int>(cx) - centerW / 2, static_cast<int>(cy) - 20, centerW, 26),
                     count > 0 ? (number(percent) + L"%") : L"—",
                     Lettering::CompactFigure, inkPrimary, DWRITE_TEXT_ALIGNMENT_CENTER);
        surface.text(area(static_cast<int>(cx) - centerW / 2, static_cast<int>(cy) + 6, centerW, 16),
                     L"健康率", Lettering::Micro, inkTertiary, DWRITE_TEXT_ALIGNMENT_CENTER);

        const int legX = static_cast<int>(cx + radius) + (narrowHealth ? 14 : 22);
        const int legW = std::max(80, static_cast<int>(health.right) - legX - 16);
        const wchar_t* legNames[] = {L"库存正常", L"低库存预警", L"已缺货"};
        const COLORREF legColors[] = {ringNormal, brandYellow, dangerText};
        const int legCounts[] = {normal, lowOnly, outOfStockCount};
        const int legRowH = h < 170 ? 28 : 31;
        const int legGap = 6;
        const int legStartY = hy + (h < 170 ? 52 : 56);

        for (int i = 0; i < 3; ++i) {
            const int ry = legStartY + i * (legRowH + legGap);
            const RECT pill = area(legX, ry, legW, legRowH);
            surface.box(pill, surfaceSoft, 7);
            surface.outline(pill, rowDivider, 7);
            surface.box(area(legX + 10, ry + (legRowH - 7) / 2, 7, 7), legColors[i], 2);
            surface.text(area(legX + 24, ry, legW - 60, legRowH), legNames[i],
                         Lettering::Small, inkSecondary);
            surface.text(area(legX + legW - 42, ry, 32, legRowH), number(legCounts[i]),
                         Lettering::SubHeading, inkPrimary, DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
    }

    void drawContent() {
        surface.clear(canvas);
        if (width < 490 || height < 340) return;

        // Pure White Left Sidebar + 1px hairline border
        surface.box(area(0, 0, rail, height), surfaceWhite);
        surface.line(static_cast<float>(rail) - 0.5f, 0.0f,
                     static_cast<float>(rail) - 0.5f, static_cast<float>(height), borderHair);

        // Brand emblem (#E6A832 signature yellow rounded square with soft warm shadow)
        surface.box(area(18, 22, 36, 36), brandYellow, 8, 0.22f);
        surface.box(area(18, 20, 36, 36), brandYellow, 8);
        surface.text(area(18, 20, 36, 36), L"\uE7BF", Lettering::Icon, onYellow, DWRITE_TEXT_ALIGNMENT_CENTER);
        surface.text(area(64, 18, rail - 76, 22), L"超市库存", Lettering::Heading, inkPrimary);
        surface.text(area(64, 41, rail - 76, 18), L"商品库存管理", Lettering::Micro, inkTertiary);
        surface.line(18.0f, 74.0f, static_cast<float>(rail - 18), 74.0f, borderHair);

        // Uiverse Spring-Sliding Golden Rail Indicator Pill
        surface.box(area(11, static_cast<int>(std::lround(navIndicatorY)), 4, 22), brandYellow, 2.0f);

        // Sidebar Capacity Card above "载入示例"
        if (height > 360) {
            const RECT cap = area(14, height - 110, rail - 28, 50);
            surface.box(cap, surfaceSoft, 7);
            surface.outline(cap, borderHair, 7);
            surface.text(area(cap.left + 10, cap.top + 8, 70, 16), L"库存容量",
                         Lettering::Micro, inkTertiary);
            surface.text(area(cap.left + 72, cap.top + 8, cap.right - cap.left - 82, 16),
                         number(totals.productKinds) + L" / 1,000",
                         Lettering::Badge, inkPrimary, DWRITE_TEXT_ALIGNMENT_TRAILING);
            const int trackW = cap.right - cap.left - 20;
            const RECT track = area(cap.left + 10, cap.top + 33, trackW, 5);
            surface.box(track, chartTrack, 2.5f);
            const int fillW = totals.productKinds > 0
                ? std::max(6, trackW * totals.productKinds / MAX_PRODUCTS) : 0;
            if (fillW > 0) surface.box(area(track.left, track.top, fillW, 5), brandYellow, 2.5f);
        }

        // Page Header
        const wchar_t* titles[] = {L"库存总览", L"商品管理", L"低库存预警", L"分类统计"};
        const wchar_t* subtitles[] = {
            L"库存金额、商品状态与明细",
            L"查找商品并处理编辑、入库与出库",
            L"查看已达到或低于预警值的待补货商品",
            L"按类别汇总商品种类、库存数量与库存金额"
        };
        surface.text(area(left(), 18, bodyWidth() - 210, 36), titles[page - overview],
                     Lettering::PageTitle, inkPrimary);
        surface.text(area(left(), 56, bodyWidth() - 210, 20), subtitles[page - overview],
                     Lettering::Small, inkTertiary);

        if (showCards()) drawCards();
        if (showCharts()) drawCharts();

        // Main Table Card
        const int top = tableTop();
        const bool reportPage = page == reports;
        const RECT tableCard = area(left(), top, bodyWidth(), height - footer - top - 8);
        surface.card(tableCard, surfaceWhite, borderHair, 10);
        surface.text(area(left() + 16, top + 12, 200, 24),
                     reportPage ? L"分类明细" : page == alerts ? L"待补货商品" : L"商品明细",
                     Lettering::Heading, inkPrimary);
        const std::wstring count = number(reportPage ? categories.size() : visible.size()) +
                                   (reportPage ? L" 个类别" : L" 种商品");
        surface.text(area(width - gutter - 130, top + 13, 114, 22), count, Lettering::Small,
                     inkTertiary, DWRITE_TEXT_ALIGNMENT_TRAILING);

        const int x = left() + 16;
        const bool split = splitToolbar();
        if (!reportPage) {
            const int w = searchWidth();
            const float fGlow = easeOutCubic(searchFocusAnim);
            const RECT search = area(x, top + 44, w, 34);
            surface.box(search, surfaceWhite, 7);
            // Uiverse Glow-Ring + Center-Expanding Golden Focus Underline
            surface.glowOutline(search, mixColor(borderCtrl, brandYellow, fGlow), brandYellow, 7, fGlow);
            surface.text(area(x + 8, top + 44, 18, 34), L"\uE721", Lettering::Icon,
                         mixColor(inkTertiary, yellowDeep, fGlow), DWRITE_TEXT_ALIGNMENT_CENTER);
            if (w >= 200) {
                const RECT key = area(x + w - 54, top + 51, 46, 20);
                surface.box(key, mixColor(chipBg, yellowSoft, fGlow), 4);
                surface.outline(key, mixColor(borderHair, yellowBorder, fGlow), 4);
                surface.text(key, L"Ctrl+F", Lettering::Micro,
                             mixColor(inkTertiary, yellowDeep, fGlow), DWRITE_TEXT_ALIGNMENT_CENTER);
            }
            const RECT catRect = area(x + w + 8, top + 44, 114, 34);
            surface.box(catRect, surfaceWhite, 7);
            surface.outline(catRect, borderCtrl, 7);

            const int right = width - gutter - 16;
            if (!split && right - x >= 400) {
                const float sepX = static_cast<float>(right - 189) + 0.5f;
                surface.line(sepX, static_cast<float>(top + 52),
                             sepX, static_cast<float>(top + 70), borderHair);
            }
        }

        const int tableY = top + (reportPage ? 48 : split ? 132 : 90);
        const int tableWidth = bodyWidth() - 32;
        const int tableHeight = std::max(40, height - footer - tableY - 18);
        surface.outline(area(x, tableY, tableWidth, tableHeight), borderHair, 7);

        // Footer Status Bar with subtle Uiverse status beacon
        const int footY = height - footer;
        surface.beacon(static_cast<float>(left() + 6), static_cast<float>(footY + footer / 2),
                       dirty ? brandYellow : okText, dirty ? 0.5f : 0.0f);
        surface.text(area(left() + 18, footY, bodyWidth() / 2 - 18, footer),
                     source + (dirty ? L"  ·  有未保存的修改" : L"  ·  已同步"),
                     Lettering::Micro, dirty ? yellowDeep : inkTertiary);
        surface.text(area(left() + bodyWidth() / 2, footY, bodyWidth() / 2, footer), notice,
                     Lettering::Micro, inkSecondary, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }

    void paintTo(HDC dc) {
        RECT client{};
        GetClientRect(window, &client);
        const int w = client.right - client.left;
        const int h = client.bottom - client.top;
        if (w <= 0 || h <= 0) return;

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HDC memDc = CreateCompatibleDC(dc);
        HBITMAP dib = memDc ? CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
        if (memDc && dib) {
            HGDIOBJ old = SelectObject(memDc, dib);
            if (surface.begin(memDc, client, scale.dpi)) {
                drawContent();
                surface.end();
            } else {
                fill(memDc, client, canvas);
            }
            BitBlt(dc, 0, 0, w, h, memDc, 0, 0, SRCCOPY);
            SelectObject(memDc, old);
        } else if (surface.begin(dc, client, scale.dpi)) {
            drawContent();
            surface.end();
        } else {
            fill(dc, client, canvas);
        }
        if (dib) DeleteObject(dib);
        if (memDc) DeleteDC(memDc);
    }

    void paint() {
        PAINTSTRUCT info{};
        HDC dc = BeginPaint(window, &info);
        paintTo(dc);
        EndPaint(window, &info);
    }
};

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    const INITCOMMONCONTROLSEX controls = {sizeof(INITCOMMONCONTROLSEX), ICC_LISTVIEW_CLASSES |
                                           ICC_STANDARD_CLASSES};
    if (!InitCommonControlsEx(&controls)) return 1;
    Dashboard app;
    HWND window = app.create(instance, show);
    if (!window) return 1;
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (message.message == WM_KEYDOWN && message.wParam == 'F' &&
            GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0) {
            app.focusSearch();
            continue;
        }
        if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    return static_cast<int>(message.wParam);
}
