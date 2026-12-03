#ifndef UNICODE
#define UNICODE
#endif
#include "surface.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265358979323846f;

D2D1_COLOR_F shade(COLORREF color, float opacity = 1) {
    return D2D1::ColorF(GetRValue(color) / 255.0f, GetGValue(color) / 255.0f,
                        GetBValue(color) / 255.0f, opacity);
}

D2D1_RECT_F rectangle(const RECT& bounds, float inset = 0) {
    return D2D1::RectF(static_cast<float>(bounds.left) + inset,
                       static_cast<float>(bounds.top) + inset,
                       static_cast<float>(bounds.right) - inset,
                       static_cast<float>(bounds.bottom) - inset);
}

}  // namespace

bool InventorySurface::initialize() {
    if (drawing && writing && formats.back()) return true;

    if (!drawing && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, drawing.GetAddressOf()))) {
        return false;
    }
    if (!writing && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                               reinterpret_cast<IUnknown**>(writing.GetAddressOf())))) {
        return false;
    }

    const wchar_t* const ui = L"Microsoft YaHei UI";
    const wchar_t* const numbers = L"Segoe UI";
    const wchar_t* const faces[] = {
        ui, ui, ui, ui, ui, ui, numbers, numbers, ui, L"Segoe MDL2 Assets"
    };
    const float points[] = {
        11.0f, 12.5f, 14.0f, 14.0f, 15.5f, 25.0f, 25.0f, 19.0f, 11.0f, 15.5f
    };
    const DWRITE_FONT_WEIGHT weights[] = {
        DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_WEIGHT_SEMI_BOLD,
        DWRITE_FONT_WEIGHT_BOLD,
        DWRITE_FONT_WEIGHT_BOLD,
        DWRITE_FONT_WEIGHT_BOLD,
        DWRITE_FONT_WEIGHT_BOLD,
        DWRITE_FONT_WEIGHT_SEMI_BOLD,
        DWRITE_FONT_WEIGHT_NORMAL
    };

    for (unsigned i = 0; i < formats.size(); ++i) {
        auto& format = formats[i];
        if (format) continue;
        if (FAILED(writing->CreateTextFormat(faces[i], nullptr, weights[i], DWRITE_FONT_STYLE_NORMAL,
                                             DWRITE_FONT_STRETCH_NORMAL, points[i], L"zh-CN",
                                             format.GetAddressOf()))) return false;
        format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        const DWRITE_TRIMMING rule = {DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        Microsoft::WRL::ComPtr<IDWriteInlineObject> ellipsis;
        if (SUCCEEDED(writing->CreateEllipsisTrimmingSign(format.Get(), ellipsis.GetAddressOf()))) {
            format->SetTrimming(&rule, ellipsis.Get());
        }
    }
    return true;
}

bool InventorySurface::begin(HWND window, const RECT& pixels, UINT dpi) {
    if (!initialize() || pixels.right <= 0 || pixels.bottom <= 0) return false;
    const auto size = D2D1::SizeU(pixels.right, pixels.bottom);
    if (!windowTarget) {
        const auto windowProperties = D2D1::HwndRenderTargetProperties(window, size);
        const auto pixelFormat = D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_IGNORE);
        const HRESULT accelerated = drawing->CreateHwndRenderTarget(
            D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_HARDWARE, pixelFormat),
            windowProperties, windowTarget.GetAddressOf());
        if (FAILED(accelerated) && FAILED(drawing->CreateHwndRenderTarget(
                D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, pixelFormat),
                windowProperties, windowTarget.ReleaseAndGetAddressOf()))) return false;
    }
    const auto current = windowTarget->GetPixelSize();
    if ((current.width != size.width || current.height != size.height) &&
        FAILED(windowTarget->Resize(size))) {
        resetTarget();
        windowTarget.Reset();
        return false;
    }
    return prepare(windowTarget.Get(), dpi);
}

bool InventorySurface::begin(HDC dc, const RECT& pixels, UINT dpi) {
    if (!initialize() || pixels.right <= pixels.left || pixels.bottom <= pixels.top) return false;
    const auto properties = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
    if (!memoryTarget && FAILED(drawing->CreateDCRenderTarget(&properties, memoryTarget.GetAddressOf()))) {
        return false;
    }
    if (FAILED(memoryTarget->BindDC(dc, &pixels))) return false;
    return prepare(memoryTarget.Get(), dpi);
}

bool InventorySurface::prepare(ID2D1RenderTarget* next, UINT dpi) {
    if (next != target) {
        resetTarget();
        target = next;
    }
    if (!brush && FAILED(target->CreateSolidColorBrush(shade(RGB(0, 0, 0)), brush.GetAddressOf()))) {
        return false;
    }
    if (!layer && FAILED(target->CreateLayer(nullptr, layer.GetAddressOf()))) {
        return false;
    }
    if (!warmGlow) {
        const D2D1_GRADIENT_STOP stops[] = {
            {0.0f, shade(RGB(230, 168, 50), 1.0f)},
            {0.55f, shade(RGB(242, 198, 102), 0.32f)},
            {1.0f, shade(RGB(230, 168, 50), 0.0f)}
        };
        Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> ramp;
        if (SUCCEEDED(target->CreateGradientStopCollection(stops, 3, ramp.GetAddressOf()))) {
            target->CreateRadialGradientBrush(
                D2D1::RadialGradientBrushProperties(D2D1::Point2F(), D2D1::Point2F(), 120.0f, 120.0f),
                ramp.Get(), warmGlow.GetAddressOf());
        }
    }
    target->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
    target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    target->BeginDraw();
    return true;
}

bool InventorySurface::end() {
    const HRESULT result = target->EndDraw();
    if (result == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) {
        resetTarget();
        windowTarget.Reset();
        memoryTarget.Reset();
    }
    return SUCCEEDED(result);
}

void InventorySurface::resetTarget() {
    brush.Reset();
    warmGlow.Reset();
    layer.Reset();
    target = nullptr;
}

void InventorySurface::clear(COLORREF background) {
    target->Clear(shade(background));
}

void InventorySurface::box(const RECT& bounds, COLORREF fill, float radius, float opacity) {
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) return;
    brush->SetColor(shade(fill, opacity));
    if (radius > 0) {
        target->FillRoundedRectangle(D2D1::RoundedRect(rectangle(bounds), radius, radius), brush.Get());
    } else {
        target->FillRectangle(rectangle(bounds), brush.Get());
    }
}

void InventorySurface::outline(const RECT& bounds, COLORREF stroke, float radius, float width, float opacity) {
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) return;
    brush->SetColor(shade(stroke, opacity));
    const D2D1_RECT_F rect = rectangle(bounds, 0.5f);
    if (radius > 0) {
        target->DrawRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush.Get(), width);
    } else {
        target->DrawRectangle(rect, brush.Get(), width);
    }
}

void InventorySurface::card(const RECT& bounds, COLORREF fill, COLORREF stroke, float radius, float lift) {
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) return;
    const float clamped = std::max(0.0f, std::min(1.0f, lift));
    // Soft ambient shadow deepens smoothly as the card lifts on hover (Uiverse elevation physics)
    RECT shadowFar = bounds;
    OffsetRect(&shadowFar, 0, static_cast<int>(std::lround(2.0f + clamped * 4.0f)));
    InflateRect(&shadowFar, static_cast<int>(std::lround(1.0f + clamped * 2.0f)),
                static_cast<int>(std::lround(1.0f + clamped * 2.0f)));
    box(shadowFar, RGB(20, 22, 28), radius + 2.0f, 0.026f + clamped * 0.030f);

    RECT shadowNear = bounds;
    OffsetRect(&shadowNear, 0, static_cast<int>(std::lround(1.0f + clamped * 2.0f)));
    box(shadowNear, RGB(20, 22, 28), radius, 0.036f + clamped * 0.032f);

    box(bounds, fill, radius, 1.0f);
    outline(bounds, stroke, radius, 1.0f, 1.0f);
}

void InventorySurface::spotlight(const RECT& bounds, float radius, float x, float y,
                                 COLORREF, float opacity) {
    if (!warmGlow || opacity <= 0.004f || bounds.right <= bounds.left || bounds.bottom <= bounds.top) return;
    warmGlow->SetOpacity(opacity);
    warmGlow->SetCenter(D2D1::Point2F(x, y));
    target->FillRoundedRectangle(D2D1::RoundedRect(rectangle(bounds, 0.5f), radius, radius), warmGlow.Get());
}

void InventorySurface::glowOutline(const RECT& bounds, COLORREF stroke, COLORREF glowColor,
                                   float radius, float strength) {
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) return;
    const float s = std::max(0.0f, std::min(1.0f, strength));
    if (s > 0.01f) {
        // Soft Uiverse outer focus ring
        RECT halo = bounds;
        InflateRect(&halo, 2, 2);
        outline(halo, glowColor, radius + 2.0f, 2.5f, 0.22f * s);
    }
    outline(bounds, stroke, radius, 1.0f + 0.5f * s, 1.0f);
    if (s > 0.02f) {
        // Center-expanding golden focus underline along bottom edge
        const float cx = (bounds.left + bounds.right) * 0.5f;
        const float half = ((bounds.right - bounds.left) * 0.5f - radius) * s;
        if (half > 1.0f) {
            line(cx - half, static_cast<float>(bounds.bottom) - 1.0f,
                 cx + half, static_cast<float>(bounds.bottom) - 1.0f,
                 glowColor, 2.0f, 0.9f * s);
        }
    }
}

void InventorySurface::topStripe(const RECT& bounds, float radius, float thickness, COLORREF color) {
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top || thickness <= 0) return;
    Microsoft::WRL::ComPtr<ID2D1RoundedRectangleGeometry> clip;
    const auto rounded = D2D1::RoundedRect(rectangle(bounds, 0.5f), radius, radius);
    if (FAILED(drawing->CreateRoundedRectangleGeometry(rounded, clip.GetAddressOf()))) return;

    target->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), clip.Get()), layer.Get());
    brush->SetColor(shade(color, 1.0f));
    const D2D1_RECT_F band = D2D1::RectF(
        static_cast<float>(bounds.left),
        static_cast<float>(bounds.top),
        static_cast<float>(bounds.right),
        static_cast<float>(bounds.top) + thickness);
    target->FillRectangle(band, brush.Get());
    target->PopLayer();
}

void InventorySurface::hazardStripe(const RECT& bounds, float radius, float thickness,
                                    COLORREF stripe, COLORREF gap) {
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top || thickness <= 0) return;
    Microsoft::WRL::ComPtr<ID2D1RoundedRectangleGeometry> clip;
    const auto rounded = D2D1::RoundedRect(rectangle(bounds, 0.5f), radius, radius);
    if (FAILED(drawing->CreateRoundedRectangleGeometry(rounded, clip.GetAddressOf()))) return;

    const D2D1_RECT_F band = D2D1::RectF(
        static_cast<float>(bounds.left),
        static_cast<float>(bounds.top),
        static_cast<float>(bounds.right),
        static_cast<float>(bounds.top) + thickness);
    target->PushLayer(D2D1::LayerParameters(band, clip.Get()), layer.Get());
    brush->SetColor(shade(gap, 1.0f));
    target->FillRectangle(band, brush.Get());

    brush->SetColor(shade(stripe, 1.0f));
    const float top = static_cast<float>(bounds.top) - 2.0f;
    const float bottom = static_cast<float>(bounds.top) + thickness + 2.0f;
    const float slant = (bottom - top) * 0.72f;
    for (float x = static_cast<float>(bounds.left) - slant - 12.0f;
         x < static_cast<float>(bounds.right) + 12.0f; x += 12.0f) {
        target->DrawLine(D2D1::Point2F(x, bottom), D2D1::Point2F(x + slant, top), brush.Get(), 5.5f);
    }
    target->PopLayer();
}

void InventorySurface::ring(float cx, float cy, float radius, float strokeWidth, COLORREF color,
                            float startDeg, float sweepDeg) {
    if (radius <= 0 || strokeWidth <= 0 || sweepDeg <= 0.1f) return;
    brush->SetColor(shade(color, 1.0f));
    if (sweepDeg >= 359.8f) {
        target->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), brush.Get(), strokeWidth);
        return;
    }
    const float startRad = (startDeg - 90.0f) * kPi / 180.0f;
    const float endRad = (startDeg + sweepDeg - 90.0f) * kPi / 180.0f;
    const D2D1_POINT_2F startPt = D2D1::Point2F(cx + radius * std::cos(startRad),
                                                cy + radius * std::sin(startRad));
    const D2D1_POINT_2F endPt = D2D1::Point2F(cx + radius * std::cos(endRad),
                                              cy + radius * std::sin(endRad));

    Microsoft::WRL::ComPtr<ID2D1PathGeometry> path;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(drawing->CreatePathGeometry(path.GetAddressOf())) ||
        FAILED(path->Open(sink.GetAddressOf()))) return;

    sink->BeginFigure(startPt, D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc(D2D1::ArcSegment(
        endPt,
        D2D1::SizeF(radius, radius),
        0.0f,
        D2D1_SWEEP_DIRECTION_CLOCKWISE,
        sweepDeg > 180.0f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (SUCCEEDED(sink->Close())) {
        target->DrawGeometry(path.Get(), brush.Get(), strokeWidth);
    }
}

void InventorySurface::circle(float cx, float cy, float radius, COLORREF fill, float opacity) {
    if (radius <= 0) return;
    brush->SetColor(shade(fill, opacity));
    target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), brush.Get());
}

void InventorySurface::beacon(float cx, float cy, COLORREF color, float pulse) {
    // Uiverse live radar beacon: crisp core dot + translucent outer halo ring
    const float p = std::max(0.0f, std::min(1.0f, pulse));
    circle(cx, cy, 6.2f + p * 2.4f, color, 0.16f * (1.0f - p * 0.45f));
    circle(cx, cy, 3.2f, color, 1.0f);
}

void InventorySurface::line(float x1, float y1, float x2, float y2, COLORREF stroke,
                            float width, float opacity) {
    brush->SetColor(shade(stroke, opacity));
    target->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), brush.Get(), width);
}

void InventorySurface::text(const RECT& bounds, const std::wstring& value, Lettering type,
                            COLORREF color, DWRITE_TEXT_ALIGNMENT align) {
    if (value.empty() || bounds.right <= bounds.left || bounds.bottom <= bounds.top) return;
    auto& format = formats[static_cast<unsigned>(type)];
    format->SetTextAlignment(align);
    brush->SetColor(shade(color));
    target->DrawTextW(value.c_str(), static_cast<UINT32>(value.size()), format.Get(),
                      rectangle(bounds), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
