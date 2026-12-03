#ifndef UNICODE
#define UNICODE
#endif
#include "surface.h"

#include <cmath>

namespace {

D2D1_COLOR_F shade(COLORREF color, float opacity = 1) {
    return D2D1::ColorF(GetRValue(color) / 255.0f, GetGValue(color) / 255.0f,
                       GetBValue(color) / 255.0f, opacity);
}

D2D1_RECT_F rectangle(const RECT& bounds) {
    return D2D1::RectF(static_cast<float>(bounds.left), static_cast<float>(bounds.top),
                      static_cast<float>(bounds.right), static_cast<float>(bounds.bottom));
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
    const wchar_t* const numbers = L"Arial Narrow";
    const wchar_t* const faces[] = {ui, ui, ui, ui, numbers, numbers, L"Segoe MDL2 Assets"};
    const float points[] = {13, 15, 16, 29, 33, 22, 16};
    const DWRITE_FONT_WEIGHT weights[] = {DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_WEIGHT_BOLD,
        DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_WEIGHT_NORMAL};

    for (unsigned i = 0; i < formats.size(); ++i) {
        auto& format = formats[i];
        if (format) continue;
        const DWRITE_FONT_STRETCH stretch = i == static_cast<unsigned>(Lettering::PageTitle) ||
            i == static_cast<unsigned>(Lettering::Figure) ||
            i == static_cast<unsigned>(Lettering::CompactFigure)
                ? DWRITE_FONT_STRETCH_CONDENSED : DWRITE_FONT_STRETCH_NORMAL;
        if (FAILED(writing->CreateTextFormat(faces[i], nullptr, weights[i], DWRITE_FONT_STYLE_NORMAL,
                                           stretch, points[i], L"zh-CN",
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
    const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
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
    if (!light) {
        const D2D1_GRADIENT_STOP stops[] = {{0.0f, shade(RGB(174, 201, 222), .30f)},
                                          {.52f, shade(RGB(153, 178, 201), .10f)},
                                          {1.0f, shade(RGB(153, 178, 201), 0.0f)}};
        Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> ramp;
        if (SUCCEEDED(target->CreateGradientStopCollection(stops, 3, ramp.GetAddressOf()))) {
            target->CreateRadialGradientBrush(
                D2D1::RadialGradientBrushProperties(D2D1::Point2F(), D2D1::Point2F(), 174, 94),
                ramp.Get(), light.GetAddressOf());
        }
    }
    target->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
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
    light.Reset();
    target = nullptr;
}

void InventorySurface::clear(COLORREF background) {
    target->Clear(shade(background));
}

void InventorySurface::box(const RECT& bounds, COLORREF fill, float radius, float opacity) {
    brush->SetColor(shade(fill, opacity));
    if (radius > 0) target->FillRoundedRectangle(D2D1::RoundedRect(rectangle(bounds), radius, radius), brush.Get());
    else target->FillRectangle(rectangle(bounds), brush.Get());
}

void InventorySurface::outline(const RECT& bounds, COLORREF stroke, float radius, float opacity) {
    brush->SetColor(shade(stroke, opacity));
    target->DrawRoundedRectangle(D2D1::RoundedRect(rectangle(bounds), radius, radius), brush.Get(), 1);
}

void InventorySurface::hazard(const RECT& bounds, COLORREF stripe, COLORREF background) {
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) return;
    brush->SetColor(shade(background));
    target->FillRectangle(rectangle(bounds), brush.Get());
    target->PushAxisAlignedClip(rectangle(bounds), D2D1_ANTIALIAS_MODE_ALIASED);
    brush->SetColor(shade(stripe));
    const float height = static_cast<float>(bounds.bottom - bounds.top);
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> geometry;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (SUCCEEDED(drawing->CreatePathGeometry(geometry.GetAddressOf())) &&
        SUCCEEDED(geometry->Open(sink.GetAddressOf()))) {
        for (float x = static_cast<float>(bounds.left) - height; x < bounds.right; x += 13) {
            sink->BeginFigure(D2D1::Point2F(x, static_cast<float>(bounds.bottom)),
                              D2D1_FIGURE_BEGIN_FILLED);
            const D2D1_POINT_2F points[] = {
                D2D1::Point2F(x + 5, static_cast<float>(bounds.bottom)),
                D2D1::Point2F(x + 5 + height, static_cast<float>(bounds.top)),
                D2D1::Point2F(x + height, static_cast<float>(bounds.top))
            };
            sink->AddLines(points, 3);
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        }
        if (SUCCEEDED(sink->Close())) target->FillGeometry(geometry.Get(), brush.Get());
    }
    target->PopAxisAlignedClip();
}


void InventorySurface::reflection(const RECT& bounds, float radius, float x, float y, float strength) {
    if (!light || strength < .003f) return;
    light->SetOpacity(strength);
    light->SetCenter(D2D1::Point2F(x, y));
    target->FillRoundedRectangle(D2D1::RoundedRect(rectangle(bounds), radius, radius), light.Get());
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

void InventorySurface::ring(const RECT& bounds, float fraction, COLORREF track, COLORREF progress) {
    const auto rect = rectangle(bounds);
    const float x = (rect.left + rect.right) / 2;
    const float y = (rect.top + rect.bottom) / 2;
    const float radius = (rect.right - rect.left) / 2;
    const auto ellipse = D2D1::Ellipse(D2D1::Point2F(x, y), radius, radius);
    brush->SetColor(shade(track));
    target->DrawEllipse(ellipse, brush.Get(), 5);
    if (fraction <= 0) return;
    brush->SetColor(shade(progress));
    if (fraction >= 1) {
        target->DrawEllipse(ellipse, brush.Get(), 5);
        return;
    }
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> path;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(drawing->CreatePathGeometry(path.GetAddressOf())) || FAILED(path->Open(sink.GetAddressOf()))) {
        return;
    }
    const auto start = D2D1::Point2F(x, y - radius);
    const float angle = fraction * 6.2831853f;
    const auto finish = D2D1::Point2F(x + radius * std::sin(angle), y - radius * std::cos(angle));
    sink->BeginFigure(start, D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc(D2D1::ArcSegment(finish, D2D1::SizeF(radius, radius), 0, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                fraction > .5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close())) return;
    target->DrawGeometry(path.Get(), brush.Get(), 5);
    target->FillEllipse(D2D1::Ellipse(start, 2.5f, 2.5f), brush.Get());
    target->FillEllipse(D2D1::Ellipse(finish, 2.5f, 2.5f), brush.Get());
}
