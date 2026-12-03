#ifndef SUPERMARKET_SURFACE_H
#define SUPERMARKET_SURFACE_H

#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <array>
#include <string>

enum class Lettering {
    Micro,
    Small,
    Body,
    SubHeading,
    Heading,
    PageTitle,
    Figure,
    CompactFigure,
    Badge,
    Icon,
    Count
};

class InventorySurface {
public:
    bool begin(HWND window, const RECT& pixels, UINT dpi);
    bool begin(HDC dc, const RECT& pixels, UINT dpi);
    bool end();

    void clear(COLORREF background);
    void box(const RECT& bounds, COLORREF fill, float radius = 0, float opacity = 1);
    void outline(const RECT& bounds, COLORREF stroke, float radius, float width = 1, float opacity = 1);
    void card(const RECT& bounds, COLORREF fill, COLORREF stroke, float radius = 10, float lift = 0);
    void spotlight(const RECT& bounds, float radius, float x, float y, COLORREF color, float opacity);
    void glowOutline(const RECT& bounds, COLORREF stroke, COLORREF glowColor, float radius, float strength);
    void topStripe(const RECT& bounds, float radius, float thickness, COLORREF color);
    void hazardStripe(const RECT& bounds, float radius, float thickness, COLORREF stripe, COLORREF gap);
    void ring(float cx, float cy, float radius, float strokeWidth, COLORREF color,
              float startDeg = 0, float sweepDeg = 360);
    void circle(float cx, float cy, float radius, COLORREF fill, float opacity = 1);
    void beacon(float cx, float cy, COLORREF color, float pulse = 0);
    void line(float x1, float y1, float x2, float y2, COLORREF stroke, float width = 1, float opacity = 1);
    void text(const RECT& bounds, const std::wstring& value, Lettering type,
              COLORREF color, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);

private:
    using Factory = Microsoft::WRL::ComPtr<ID2D1Factory>;
    using Format = Microsoft::WRL::ComPtr<IDWriteTextFormat>;
    Factory drawing;
    Microsoft::WRL::ComPtr<IDWriteFactory> writing;
    std::array<Format, static_cast<unsigned>(Lettering::Count)> formats;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> windowTarget;
    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> memoryTarget;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
    Microsoft::WRL::ComPtr<ID2D1RadialGradientBrush> warmGlow;
    Microsoft::WRL::ComPtr<ID2D1Layer> layer;
    ID2D1RenderTarget* target = nullptr;

    bool initialize();
    bool prepare(ID2D1RenderTarget* next, UINT dpi);
    void resetTarget();
};
#endif
