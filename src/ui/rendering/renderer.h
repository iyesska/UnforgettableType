#pragma once

#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <dwrite_3.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ut::ui {

struct TextKey {
    int size_tenths = 0;
    int weight = 0;
    int text_align = 0;
    int paragraph_align = 0;
    bool wrap = false;

    [[nodiscard]] bool operator==(const TextKey&) const = default;
};

struct TextKeyHash {
    std::size_t operator()(const TextKey& key) const noexcept;
};

/// Describes the typeface used to draw specimen text. The collection must outlive the call.
struct SpecimenStyle {
    IDWriteFontCollection* collection = nullptr;
    std::wstring family;
    DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_REGULAR;
    DWRITE_FONT_STYLE style = DWRITE_FONT_STYLE_NORMAL;
    DWRITE_FONT_STRETCH stretch = DWRITE_FONT_STRETCH_NORMAL;
};

class Renderer {
public:
    Renderer();
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool Initialize(HWND window, std::wstring& error);
    void Shutdown();

    void Resize(UINT width_px, UINT height_px, float dpi);
    void RecreateTarget();

    bool Begin(D2D1_COLOR_F clear_color);
    bool End();

    [[nodiscard]] ID2D1HwndRenderTarget* target() const noexcept;
    [[nodiscard]] ID2D1Factory* d2d_factory() const noexcept;
    [[nodiscard]] IDWriteFactory* dwrite_factory() const noexcept;
    [[nodiscard]] IDWriteFontCollection* font_collection() const noexcept;
    [[nodiscard]] IDWriteFontCollection* system_collection() const noexcept;
    /// Re-reads the installed font collection, for example after installing or removing a font.
    void RefreshSystemCollection();

    ID2D1SolidColorBrush* brush(D2D1_COLOR_F color);
    IDWriteTextFormat* text_format(float size, DWRITE_FONT_WEIGHT weight,
                                   DWRITE_TEXT_ALIGNMENT text_align = DWRITE_TEXT_ALIGNMENT_LEADING,
                                   DWRITE_PARAGRAPH_ALIGNMENT paragraph_align =
                                       DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
                                   bool wrap = false);

    void draw_text(std::wstring_view text, D2D1_RECT_F rect, float size, DWRITE_FONT_WEIGHT weight,
                   D2D1_COLOR_F color,
                   DWRITE_TEXT_ALIGNMENT text_align = DWRITE_TEXT_ALIGNMENT_LEADING,
                   DWRITE_PARAGRAPH_ALIGNMENT paragraph_align =
                       DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
                   bool wrap = false);

    void draw_tracked_text(std::wstring_view text, D2D1_RECT_F rect, float size,
                           DWRITE_FONT_WEIGHT weight, D2D1_COLOR_F color, float tracking,
                           DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);

    [[nodiscard]] float measure_text(std::wstring_view text, float size,
                                     DWRITE_FONT_WEIGHT weight) const;
    /// Height of wrapped text at the given width, used by scrolling previews.
    [[nodiscard]] float measure_wrapped_text_height(std::wstring_view text, float max_width,
                                                    float size,
                                                    DWRITE_FONT_WEIGHT weight) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<IDWriteTextLayout>
    create_layout(std::wstring_view text, float size, DWRITE_FONT_WEIGHT weight) const;

    /// Draws text in an arbitrary installed or loose typeface. Returns false when the family is
    /// missing from the collection.
    bool draw_specimen(std::wstring_view text, D2D1_RECT_F rect, float size,
                       const SpecimenStyle& style, D2D1_COLOR_F color,
                       DWRITE_TEXT_ALIGNMENT text_align = DWRITE_TEXT_ALIGNMENT_LEADING,
                       DWRITE_PARAGRAPH_ALIGNMENT paragraph_align =
                           DWRITE_PARAGRAPH_ALIGNMENT_CENTER,
                       bool wrap = false, bool clip = true);
    /// Height the specimen needs at a given width, including line spacing.
    [[nodiscard]] float measure_specimen_height(std::wstring_view text, float max_width,
                                                float size, const SpecimenStyle& style) const;
    /// True when the face described by the style has a glyph for every visible character in
    /// text. Icon and symbol fonts fail this check for ordinary words.
    [[nodiscard]] bool specimen_covers_all(std::wstring_view text,
                                           const SpecimenStyle& style) const;
    /// True when the face has a glyph for at least one visible character in text.
    [[nodiscard]] bool specimen_covers_any(std::wstring_view text,
                                           const SpecimenStyle& style) const;
    /// Builds a collection for loose font files so they can be previewed without installing.
    [[nodiscard]] Microsoft::WRL::ComPtr<IDWriteFontCollection>
    build_file_collection(const std::vector<std::wstring>& files) const;

    [[nodiscard]] ID2D1Bitmap* mark_bitmap(bool light_theme) const noexcept;
    [[nodiscard]] std::uint64_t target_generation() const noexcept;
    [[nodiscard]] float width() const noexcept;
    [[nodiscard]] float height() const noexcept;
    [[nodiscard]] float dpi() const noexcept;
    [[nodiscard]] bool custom_font_loaded() const noexcept;

    void push_clip(D2D1_RECT_F rect);
    void pop_clip();

private:
    bool create_target();
    bool load_fonts(std::wstring& error);
    void load_marks();
    [[nodiscard]] Microsoft::WRL::ComPtr<IDWriteTextFormat>
    make_specimen_format(const SpecimenStyle& style, float size, DWRITE_TEXT_ALIGNMENT text_align,
                         DWRITE_PARAGRAPH_ALIGNMENT paragraph_align, bool wrap) const;

    HWND window_ = nullptr;
    UINT pixel_width_ = 1;
    UINT pixel_height_ = 1;
    float dpi_ = 96.0f;
    float width_dip_ = 1.0f;
    float height_dip_ = 1.0f;
    std::uint32_t clip_depth_ = 0;
    std::uint64_t target_generation_ = 0;

    Microsoft::WRL::ComPtr<ID2D1Factory> d2d_factory_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_factory_;
    Microsoft::WRL::ComPtr<IDWriteFactory5> dwrite_factory5_;
    Microsoft::WRL::ComPtr<IDWriteFontCollection> font_collection_;
    Microsoft::WRL::ComPtr<IDWriteFontCollection> system_collection_;
    Microsoft::WRL::ComPtr<IDWriteInMemoryFontFileLoader> memory_font_loader_;
    std::vector<Microsoft::WRL::ComPtr<IDWriteFontFile>> font_files_;
    std::wstring font_family_;
    bool custom_font_loaded_ = false;

    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;
    Microsoft::WRL::ComPtr<IWICImagingFactory> wic_factory_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> mark_light_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> mark_dark_;

    std::unordered_map<std::uint32_t, Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>> brushes_;
    std::unordered_map<TextKey, Microsoft::WRL::ComPtr<IDWriteTextFormat>, TextKeyHash>
        text_formats_;
};

} // namespace ut::ui
