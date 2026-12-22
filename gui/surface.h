#ifndef SUPERMARKET_SURFACE_H
#define SUPERMARKET_SURFACE_H

#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <array>
#include <vector>
#include <string>

enum class Lettering { Small, Body, Heading, PageTitle, Figure, CompactFigure, Icon, Count };

class InventorySurface {
public:
    bool begin(HWND window, const RECT& pixels, UINT dpi);
    bool begin(HDC dc, const RECT& pixels, UINT dpi);
    bool end();
    int textWidth(const std::wstring& value, Lettering type);

    void basket(const RECT& rect,const std::vector<int>& items,float highlight,float rise,float amount);
    void line(float x,float y,float u,float v,COLORREF color,float weight);
    void clear(COLORREF background);
    void box(const RECT& bounds, COLORREF fill, float radius = 0, float opacity = 1);
    void outline(const RECT& bounds, COLORREF stroke, float radius, float opacity = 1);
    void shadow(const RECT& bounds, float opacity);
    void scaleAround(const RECT& bounds, float factor, D2D1_MATRIX_3X2_F& previous);
    void restoreTransform(const D2D1_MATRIX_3X2_F& previous);
    void hazard(const RECT& bounds, COLORREF stripe, COLORREF background);
    void reflection(const RECT& bounds, float radius, float x, float y, float strength);
    void softWhiteSpotlight(const RECT& bounds, float radius, float x, float y, float strength);
    void text(const RECT& bounds, const std::wstring& value, Lettering type,
              COLORREF color, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);
    void ring(const RECT& bounds, float fraction, COLORREF track, COLORREF progress);
    void ringSegment(const RECT& bounds, float startFraction, float fraction, COLORREF color);

private:
    using Factory = Microsoft::WRL::ComPtr<ID2D1Factory>;
    using Format = Microsoft::WRL::ComPtr<IDWriteTextFormat>;
    Factory drawing;
    Microsoft::WRL::ComPtr<IDWriteFactory> writing;
    std::array<Format, static_cast<unsigned>(Lettering::Count)> formats;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> windowTarget;
    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> memoryTarget;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
    Microsoft::WRL::ComPtr<ID2D1RadialGradientBrush> light;
    Microsoft::WRL::ComPtr<ID2D1RadialGradientBrush> whiteLight;
    ID2D1RenderTarget* target = nullptr;

    std::array<Microsoft::WRL::ComPtr<ID2D1Bitmap>,39> icons;
    ID2D1Bitmap* emoji(int icon);
    bool initialize();
    bool prepare(ID2D1RenderTarget* next, UINT dpi);
    void resetTarget();
};
#endif
