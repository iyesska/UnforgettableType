#include "ui/rendering/renderer.h"

#include "app/app_resources.h"
#include "core/fonts/font_collection.h"
#include "core/text/localization.h"

#include <algorithm>
#include <array>
#include <cmath>

using Microsoft::WRL::ComPtr;

namespace ut::ui {
namespace {

std::uint32_t color_key(D2D1_COLOR_F color) {
    const auto to_byte = [](float value) -> std::uint32_t {
        return static_cast<std::uint32_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return to_byte(color.r) | (to_byte(color.g) << 8U) | (to_byte(color.b) << 16U) |
           (to_byte(color.a) << 24U);
}

struct FontResourceDescriptor {
    WORD id;
};

constexpr std::array<FontResourceDescriptor, 5> kFontResources{ {
    { IDR_FONT_REGULAR },
    { IDR_FONT_MEDIUM },
    { IDR_FONT_SEMIBOLD },
    { IDR_FONT_BOLD },
    { IDR_FONT_EXTRABOLD },
} };

bool find_resource(HMODULE module, WORD id, const void*& data, DWORD& size) {
    HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (resource == nullptr) {
        return false;
    }
    HGLOBAL loaded = LoadResource(module, resource);
    if (loaded == nullptr) {
        return false;
    }
    data = LockResource(loaded);
    size = SizeofResource(module, resource);
    return data != nullptr && size != 0;
}

void apply_trimming(IDWriteTextFormat* format, IDWriteFactory* factory, bool wrap) {
    if (format == nullptr) {
        return;
    }
    if (!wrap) {
        DWRITE_TRIMMING trimming{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        ComPtr<IDWriteInlineObject> ellipsis;
        if (SUCCEEDED(factory->CreateEllipsisTrimmingSign(format, ellipsis.GetAddressOf())) &&
            ellipsis) {
            format->SetTrimming(&trimming, ellipsis.Get());
        }
    } else {
        DWRITE_TRIMMING trimming{ DWRITE_TRIMMING_GRANULARITY_NONE, 0, 0 };
        format->SetTrimming(&trimming, nullptr);
    }
}

} // namespace

std::size_t TextKeyHash::operator()(const TextKey& key) const noexcept {
    std::size_t hash = static_cast<std::size_t>(key.size_tenths);
    hash = hash * 131U + static_cast<std::size_t>(key.weight);
    hash = hash * 131U + static_cast<std::size_t>(key.text_align);
    hash = hash * 131U + static_cast<std::size_t>(key.paragraph_align);
    hash = hash * 131U + (key.wrap ? 1U : 0U);
    return hash;
}

Renderer::Renderer() = default;

Renderer::~Renderer() {
    Shutdown();
}

bool Renderer::Initialize(HWND window, std::wstring& error) {
    window_ = window;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_factory_.GetAddressOf()))) {
        error = core::tr(L"Direct2D could not be initialized.");
        return false;
    }
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(dwrite_factory_.GetAddressOf())))) {
        error = core::tr(L"DirectWrite could not be initialized.");
        return false;
    }
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(wic_factory_.ReleaseAndGetAddressOf())))) {
        error = core::tr(L"Windows Imaging Component could not be initialized.");
        return false;
    }
    if (FAILED(dwrite_factory_.As(&dwrite_factory5_))) {
        dwrite_factory5_.Reset();
    }

    std::wstring font_warning;
    if (!load_fonts(font_warning)) {
        error = font_warning.empty() ? core::tr(L"The typography system could not be initialized.")
                                     : font_warning;
        return false;
    }

    RECT client{};
    GetClientRect(window_, &client);
    pixel_width_ = std::max<UINT>(1, static_cast<UINT>(client.right - client.left));
    pixel_height_ = std::max<UINT>(1, static_cast<UINT>(client.bottom - client.top));
    dpi_ = static_cast<float>(GetDpiForWindow(window_));
    if (dpi_ <= 0.0f) {
        dpi_ = 96.0f;
    }
    if (!create_target()) {
        error = core::tr(L"The Direct2D render target could not be created.");
        return false;
    }
    RefreshSystemCollection();
    load_marks();
    error.clear();
    return true;
}

void Renderer::Shutdown() {
    text_formats_.clear();
    brushes_.clear();
    mark_light_.Reset();
    mark_dark_.Reset();
    target_.Reset();
    font_collection_.Reset();
    system_collection_.Reset();
    font_files_.clear();
    if (dwrite_factory5_ && memory_font_loader_) {
        dwrite_factory5_->UnregisterFontFileLoader(memory_font_loader_.Get());
    }
    memory_font_loader_.Reset();
    dwrite_factory5_.Reset();
    dwrite_factory_.Reset();
    wic_factory_.Reset();
    d2d_factory_.Reset();
    window_ = nullptr;
}

void Renderer::RefreshSystemCollection() {
    ComPtr<IDWriteFactory> factory;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(factory.GetAddressOf()))) ||
        !factory) {
        return;
    }
    ComPtr<IDWriteFontCollection> collection;
    if (SUCCEEDED(factory->GetSystemFontCollection(&collection, FALSE)) && collection) {
        system_collection_ = std::move(collection);
    }
}

bool Renderer::load_fonts(std::wstring& error) {
    HMODULE module = GetModuleHandleW(nullptr);
    bool embedded_fonts_loaded = false;

    if (dwrite_factory5_) {
        ComPtr<IDWriteInMemoryFontFileLoader> loader;
        ComPtr<IDWriteFontSetBuilder1> builder;
        if (SUCCEEDED(dwrite_factory5_->CreateInMemoryFontFileLoader(&loader)) &&
            SUCCEEDED(dwrite_factory5_->RegisterFontFileLoader(loader.Get())) &&
            SUCCEEDED(dwrite_factory5_->CreateFontSetBuilder(&builder))) {
            bool all_fonts_added = true;
            for (const auto& descriptor : kFontResources) {
                const void* data = nullptr;
                DWORD size = 0;
                if (!find_resource(module, descriptor.id, data, size)) {
                    all_fonts_added = false;
                    break;
                }
                ComPtr<IDWriteFontFile> file;
                if (FAILED(loader->CreateInMemoryFontFileReference(
                        dwrite_factory5_.Get(), data, size, nullptr, file.GetAddressOf())) ||
                    FAILED(builder->AddFontFile(file.Get()))) {
                    all_fonts_added = false;
                    break;
                }
                font_files_.push_back(std::move(file));
            }

            ComPtr<IDWriteFontSet> font_set;
            ComPtr<IDWriteFontCollection1> collection1;
            if (all_fonts_added && SUCCEEDED(builder->CreateFontSet(font_set.GetAddressOf())) &&
                SUCCEEDED(dwrite_factory5_->CreateFontCollectionFromFontSet(
                    font_set.Get(), collection1.GetAddressOf()))) {
                ComPtr<IDWriteFontCollection> base_collection;
                base_collection.Attach(collection1.Detach());
                BOOL exists = FALSE;
                UINT32 family_index = 0;
                if (SUCCEEDED(base_collection->FindFamilyName(L"Manrope", &family_index, &exists)) &&
                    exists != FALSE) {
                    font_collection_ = std::move(base_collection);
                    font_family_ = L"Manrope";
                    memory_font_loader_ = std::move(loader);
                    embedded_fonts_loaded = true;
                    custom_font_loaded_ = true;
                }
            }
        }
        if (!embedded_fonts_loaded && memory_font_loader_) {
            dwrite_factory5_->UnregisterFontFileLoader(memory_font_loader_.Get());
            memory_font_loader_.Reset();
        }
    }

    if (!embedded_fonts_loaded) {
        ComPtr<IDWriteFontCollection> system;
        if (FAILED(dwrite_factory_->GetSystemFontCollection(system.GetAddressOf(), FALSE))) {
            error = core::tr(L"The Windows font collection is unavailable.");
            return false;
        }
        BOOL exists = FALSE;
        UINT32 index = 0;
        if (SUCCEEDED(system->FindFamilyName(L"Manrope", &index, &exists)) && exists != FALSE) {
            font_family_ = L"Manrope";
            custom_font_loaded_ = true;
        } else {
            font_family_ = L"Segoe UI";
            custom_font_loaded_ = false;
            OutputDebugStringW(
                L"UnforgettableType: embedded Manrope was unavailable; using Segoe UI.\n");
        }
        font_collection_ = std::move(system);
    }

    if (!font_collection_) {
        error = core::tr(L"No font collection could be loaded.");
        return false;
    }
    return true;
}

bool Renderer::create_target() {
    ++target_generation_;
    brushes_.clear();
    mark_light_.Reset();
    mark_dark_.Reset();
    target_.Reset();

    RECT client{};
    GetClientRect(window_, &client);
    pixel_width_ = std::max<UINT>(1, static_cast<UINT>(client.right - client.left));
    pixel_height_ = std::max<UINT>(1, static_cast<UINT>(client.bottom - client.top));

    const D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties();
    const D2D1_HWND_RENDER_TARGET_PROPERTIES hwnd_properties = D2D1::HwndRenderTargetProperties(
        window_, D2D1::SizeU(pixel_width_, pixel_height_), D2D1_PRESENT_OPTIONS_NONE);
    if (FAILED(d2d_factory_->CreateHwndRenderTarget(properties, hwnd_properties,
                                                    target_.GetAddressOf()))) {
        return false;
    }
    target_->SetDpi(dpi_, dpi_);
    target_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    width_dip_ = static_cast<float>(pixel_width_) * 96.0f / dpi_;
    height_dip_ = static_cast<float>(pixel_height_) * 96.0f / dpi_;
    return true;
}

void Renderer::Resize(UINT width_px, UINT height_px, float dpi) {
    pixel_width_ = std::max<UINT>(1, width_px);
    pixel_height_ = std::max<UINT>(1, height_px);
    if (dpi > 0.0f) {
        dpi_ = dpi;
    }
    width_dip_ = static_cast<float>(pixel_width_) * 96.0f / dpi_;
    height_dip_ = static_cast<float>(pixel_height_) * 96.0f / dpi_;
    if (target_) {
        target_->SetDpi(dpi_, dpi_);
        target_->Resize(D2D1::SizeU(pixel_width_, pixel_height_));
    }
}

void Renderer::RecreateTarget() {
    create_target();
}

bool Renderer::Begin(D2D1_COLOR_F clear_color) {
    if (!target_) {
        if (!create_target()) {
            return false;
        }
        load_marks();
    }
    target_->SetDpi(dpi_, dpi_);
    target_->SetTransform(D2D1::Matrix3x2F::Identity());
    target_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    clip_depth_ = 0;
    target_->BeginDraw();
    target_->Clear(clear_color);
    return true;
}

bool Renderer::End() {
    if (!target_) {
        return false;
    }
    while (clip_depth_ > 0) {
        target_->PopAxisAlignedClip();
        --clip_depth_;
    }
    const HRESULT result = target_->EndDraw();
    if (result == D2DERR_RECREATE_TARGET) {
        RecreateTarget();
        return false;
    }
    return SUCCEEDED(result);
}

ID2D1HwndRenderTarget* Renderer::target() const noexcept {
    return target_.Get();
}

ID2D1Factory* Renderer::d2d_factory() const noexcept {
    return d2d_factory_.Get();
}

IDWriteFactory* Renderer::dwrite_factory() const noexcept {
    return dwrite_factory_.Get();
}

IDWriteFontCollection* Renderer::font_collection() const noexcept {
    return font_collection_.Get();
}

IDWriteFontCollection* Renderer::system_collection() const noexcept {
    return system_collection_.Get();
}

ID2D1SolidColorBrush* Renderer::brush(D2D1_COLOR_F color) {
    if (!target_) {
        return nullptr;
    }
    const std::uint32_t key = color_key(color);
    const auto existing = brushes_.find(key);
    if (existing != brushes_.end()) {
        return existing->second.Get();
    }

    ComPtr<ID2D1SolidColorBrush> created;
    if (FAILED(target_->CreateSolidColorBrush(color, created.GetAddressOf()))) {
        return nullptr;
    }
    ID2D1SolidColorBrush* raw = created.Get();
    brushes_.emplace(key, std::move(created));
    return raw;
}

IDWriteTextFormat* Renderer::text_format(float size, DWRITE_FONT_WEIGHT weight,
                                         DWRITE_TEXT_ALIGNMENT text_align,
                                         DWRITE_PARAGRAPH_ALIGNMENT paragraph_align, bool wrap) {
    TextKey key;
    key.size_tenths = static_cast<int>(std::lround(size * 10.0f));
    key.weight = static_cast<int>(weight);
    key.text_align = static_cast<int>(text_align);
    key.paragraph_align = static_cast<int>(paragraph_align);
    key.wrap = wrap;

    const auto existing = text_formats_.find(key);
    if (existing != text_formats_.end()) {
        return existing->second.Get();
    }

    ComPtr<IDWriteTextFormat> format;
    if (FAILED(dwrite_factory_->CreateTextFormat(
            font_family_.c_str(), font_collection_.Get(), weight, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", format.GetAddressOf()))) {
        return nullptr;
    }
    format->SetTextAlignment(text_align);
    format->SetParagraphAlignment(paragraph_align);
    format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    apply_trimming(format.Get(), dwrite_factory_.Get(), wrap);

    IDWriteTextFormat* raw = format.Get();
    text_formats_.emplace(key, std::move(format));
    return raw;
}

void Renderer::draw_text(std::wstring_view text, D2D1_RECT_F rect, float size,
                         DWRITE_FONT_WEIGHT weight, D2D1_COLOR_F color,
                         DWRITE_TEXT_ALIGNMENT text_align,
                         DWRITE_PARAGRAPH_ALIGNMENT paragraph_align, bool wrap) {
    if (!target_ || text.empty()) {
        return;
    }
    IDWriteTextFormat* format = text_format(size, weight, text_align, paragraph_align, wrap);
    ID2D1SolidColorBrush* text_brush = brush(color);
    if (format == nullptr || text_brush == nullptr) {
        return;
    }
    target_->DrawTextW(text.data(), static_cast<UINT32>(text.size()), format, rect, text_brush,
                       D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void Renderer::draw_tracked_text(std::wstring_view text, D2D1_RECT_F rect, float size,
                                 DWRITE_FONT_WEIGHT weight, D2D1_COLOR_F color, float tracking,
                                 DWRITE_TEXT_ALIGNMENT align) {
    if (!target_ || text.empty()) {
        return;
    }
    ComPtr<IDWriteTextLayout> layout = create_layout(text, size, weight);
    ID2D1SolidColorBrush* text_brush = brush(color);
    if (!layout || text_brush == nullptr) {
        return;
    }
    layout->SetMaxWidth(std::max(1.0f, rect.right - rect.left));
    layout->SetMaxHeight(std::max(1.0f, rect.bottom - rect.top));
    layout->SetTextAlignment(align);
    layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    ComPtr<IDWriteTextLayout1> layout1;
    if (SUCCEEDED(layout.As(&layout1))) {
        const DWRITE_TEXT_RANGE range{ 0, static_cast<UINT32>(text.size()) };
        layout1->SetCharacterSpacing(0.0f, tracking, 0.0f, range);
    }
    target_->DrawTextLayout(D2D1::Point2F(rect.left, rect.top), layout.Get(), text_brush,
                            D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

float Renderer::measure_text(std::wstring_view text, float size, DWRITE_FONT_WEIGHT weight) const {
    if (text.empty()) {
        return 0.0f;
    }
    ComPtr<IDWriteTextLayout> layout = create_layout(text, size, weight);
    if (!layout) {
        return 0.0f;
    }
    layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(layout->GetMetrics(&metrics))) {
        return 0.0f;
    }
    return metrics.widthIncludingTrailingWhitespace;
}

float Renderer::measure_wrapped_text_height(std::wstring_view text, float max_width, float size,
                                            DWRITE_FONT_WEIGHT weight) const {
    if (text.empty() || max_width <= 0.0f) {
        return 0.0f;
    }
    ComPtr<IDWriteTextLayout> layout = create_layout(text, size, weight);
    if (!layout) {
        return 0.0f;
    }
    layout->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    layout->SetMaxWidth(std::max(1.0f, max_width));
    layout->SetMaxHeight(1.0e7f);
    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(layout->GetMetrics(&metrics))) {
        return 0.0f;
    }
    return metrics.height;
}

ComPtr<IDWriteTextLayout> Renderer::create_layout(std::wstring_view text, float size,
                                                  DWRITE_FONT_WEIGHT weight) const {
    ComPtr<IDWriteTextLayout> layout;
    IDWriteTextFormat* format = const_cast<Renderer*>(this)->text_format(
        size, weight, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, false);
    if (format == nullptr) {
        return layout;
    }
    const HRESULT result = dwrite_factory_->CreateTextLayout(
        text.data(), static_cast<UINT32>(text.size()), format, 8192.0f, 512.0f, &layout);
    if (FAILED(result)) {
        layout.Reset();
    }
    return layout;
}

namespace {

ComPtr<IDWriteFontFace> specimen_face(const SpecimenStyle& style) {
    ComPtr<IDWriteFontFace> face;
    if (style.collection == nullptr || style.family.empty()) {
        return face;
    }
    UINT32 family_index = 0;
    BOOL found = FALSE;
    if (FAILED(style.collection->FindFamilyName(style.family.c_str(), &family_index, &found)) ||
        found == FALSE) {
        return face;
    }
    ComPtr<IDWriteFontFamily> family;
    if (FAILED(style.collection->GetFontFamily(family_index, &family)) || !family) {
        return face;
    }
    ComPtr<IDWriteFont> font;
    if (FAILED(family->GetFirstMatchingFont(style.weight, style.stretch, style.style,
                                            font.GetAddressOf())) ||
        !font) {
        return face;
    }
    ComPtr<IDWriteFontFace> resolved;
    if (FAILED(font->CreateFontFace(resolved.GetAddressOf())) || !resolved) {
        return face;
    }
    return resolved;
}

std::vector<UINT32> specimen_code_points(std::wstring_view text) {
    std::vector<UINT32> code_points;
    for (std::size_t index = 0; index < text.size(); ++index) {
        UINT32 code_point = static_cast<UINT32>(text[index]);
        if (text[index] >= 0xD800 && text[index] <= 0xDBFF && index + 1 < text.size() &&
            text[index + 1] >= 0xDC00 && text[index + 1] <= 0xDFFF) {
            code_point = 0x10000 + ((code_point - 0xD800) << 10U) +
                         (static_cast<UINT32>(text[index + 1]) - 0xDC00);
            ++index;
        }
        if (code_point <= 0x20 || code_point == 0x7F || code_point == 0xA0) {
            continue;
        }
        if (code_point == 0x200B || (code_point >= 0x2000 && code_point <= 0x200A) ||
            code_point == 0x202F || code_point == 0x205F || code_point == 0x3000) {
            continue;
        }
        code_points.push_back(code_point);
    }
    return code_points;
}

bool specimen_glyph_coverage(std::wstring_view text, const SpecimenStyle& style, bool require_all) {
    const std::vector<UINT32> code_points = specimen_code_points(text);
    if (code_points.empty()) {
        return true;
    }
    ComPtr<IDWriteFontFace> face = specimen_face(style);
    if (!face) {
        return false;
    }
    std::vector<UINT16> glyphs(code_points.size(), 0);
    if (FAILED(face->GetGlyphIndices(code_points.data(), static_cast<UINT32>(code_points.size()),
                                     glyphs.data()))) {
        return false;
    }
    if (require_all) {
        return std::none_of(glyphs.begin(), glyphs.end(), [](UINT16 glyph) { return glyph == 0; });
    }
    return std::any_of(glyphs.begin(), glyphs.end(), [](UINT16 glyph) { return glyph != 0; });
}

} // namespace

bool Renderer::specimen_covers_all(std::wstring_view text, const SpecimenStyle& style) const {
    return specimen_glyph_coverage(text, style, true);
}

bool Renderer::specimen_covers_any(std::wstring_view text, const SpecimenStyle& style) const {
    return specimen_glyph_coverage(text, style, false);
}

ComPtr<IDWriteTextFormat> Renderer::make_specimen_format(const SpecimenStyle& style, float size,
                                                         DWRITE_TEXT_ALIGNMENT text_align,
                                                         DWRITE_PARAGRAPH_ALIGNMENT paragraph_align,
                                                         bool wrap) const {
    ComPtr<IDWriteTextFormat> format;
    if (!dwrite_factory_ || style.collection == nullptr || style.family.empty()) {
        return format;
    }
    if (FAILED(dwrite_factory_->CreateTextFormat(
            style.family.c_str(), style.collection, style.weight, style.style, style.stretch, size,
            L"en-us", format.GetAddressOf()))) {
        format.Reset();
        return format;
    }
    format->SetTextAlignment(text_align);
    format->SetParagraphAlignment(paragraph_align);
    format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    apply_trimming(format.Get(), dwrite_factory_.Get(), wrap);
    return format;
}

bool Renderer::draw_specimen(std::wstring_view text, D2D1_RECT_F rect, float size,
                             const SpecimenStyle& style, D2D1_COLOR_F color,
                             DWRITE_TEXT_ALIGNMENT text_align,
                             DWRITE_PARAGRAPH_ALIGNMENT paragraph_align, bool wrap, bool clip) {
    if (!target_ || text.empty()) {
        return false;
    }
    ComPtr<IDWriteTextFormat> format =
        make_specimen_format(style, size, text_align, paragraph_align, wrap);
    if (!format) {
        return false;
    }
    ID2D1SolidColorBrush* text_brush = brush(color);
    if (text_brush == nullptr) {
        return false;
    }
    const float width = std::max(1.0f, rect.right - rect.left);
    const float height = std::max(1.0f, rect.bottom - rect.top);
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_factory_->CreateTextLayout(text.data(), static_cast<UINT32>(text.size()),
                                                 format.Get(), width, height,
                                                 layout.GetAddressOf())) ||
        !layout) {
        return false;
    }
    target_->DrawTextLayout(D2D1::Point2F(rect.left, rect.top), layout.Get(), text_brush,
                            clip ? D2D1_DRAW_TEXT_OPTIONS_CLIP : D2D1_DRAW_TEXT_OPTIONS_NONE);
    return true;
}

float Renderer::measure_specimen_height(std::wstring_view text, float max_width, float size,
                                        const SpecimenStyle& style) const {
    if (text.empty() || max_width <= 0.0f) {
        return 0.0f;
    }
    ComPtr<IDWriteTextFormat> format = make_specimen_format(
        style, size, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
    if (!format) {
        return 0.0f;
    }
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_factory_->CreateTextLayout(text.data(), static_cast<UINT32>(text.size()),
                                                 format.Get(), std::max(1.0f, max_width), 1.0e6f,
                                                 layout.GetAddressOf())) ||
        !layout) {
        return 0.0f;
    }
    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(layout->GetMetrics(&metrics))) {
        return 0.0f;
    }
    return metrics.height;
}

ComPtr<IDWriteFontCollection> Renderer::build_file_collection(
    const std::vector<std::wstring>& files) const {
    ComPtr<IDWriteFontCollection> collection;
    core::create_file_collection(dwrite_factory_.Get(), files, collection);
    return collection;
}

ID2D1Bitmap* Renderer::mark_bitmap(bool light_theme) const noexcept {
    return light_theme ? mark_light_.Get() : mark_dark_.Get();
}

std::uint64_t Renderer::target_generation() const noexcept {
    return target_generation_;
}

float Renderer::width() const noexcept {
    return width_dip_;
}

float Renderer::height() const noexcept {
    return height_dip_;
}

float Renderer::dpi() const noexcept {
    return dpi_;
}

bool Renderer::custom_font_loaded() const noexcept {
    return custom_font_loaded_;
}

void Renderer::push_clip(D2D1_RECT_F rect) {
    if (!target_) {
        return;
    }
    target_->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    ++clip_depth_;
}

void Renderer::pop_clip() {
    if (!target_ || clip_depth_ == 0) {
        return;
    }
    target_->PopAxisAlignedClip();
    --clip_depth_;
}

void Renderer::load_marks() {
    mark_light_.Reset();
    mark_dark_.Reset();
    if (!target_ || !wic_factory_) {
        return;
    }

    const auto load_mark = [&](WORD resource_id, ComPtr<ID2D1Bitmap>& bitmap) {
        const void* data = nullptr;
        DWORD size = 0;
        if (!find_resource(GetModuleHandleW(nullptr), resource_id, data, size)) {
            return;
        }
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;
        if (SUCCEEDED(wic_factory_->CreateStream(stream.GetAddressOf())) &&
            SUCCEEDED(stream->InitializeFromMemory(static_cast<BYTE*>(const_cast<void*>(data)),
                                                   size)) &&
            SUCCEEDED(wic_factory_->CreateDecoderFromStream(stream.Get(), nullptr,
                                                            WICDecodeMetadataCacheOnLoad,
                                                            decoder.GetAddressOf())) &&
            SUCCEEDED(decoder->GetFrame(0, frame.GetAddressOf())) &&
            SUCCEEDED(wic_factory_->CreateFormatConverter(converter.GetAddressOf())) &&
            SUCCEEDED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA,
                                            WICBitmapDitherTypeNone, nullptr, 0.0,
                                            WICBitmapPaletteTypeCustom))) {
            target_->CreateBitmapFromWicBitmap(converter.Get(), nullptr, bitmap.GetAddressOf());
        }
    };

    load_mark(IDR_MARK_LIGHT, mark_light_);
    load_mark(IDR_MARK_DARK, mark_dark_);
}

} // namespace ut::ui
