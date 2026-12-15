#include "core/fonts/font_collection.h"

#include <utility>

using Microsoft::WRL::ComPtr;

namespace ut::core {
namespace {

std::wstring read_at(IDWriteLocalizedStrings* strings, UINT32 index) {
    UINT32 length = 0;
    if (FAILED(strings->GetStringLength(index, &length))) {
        return {};
    }
    std::wstring value(static_cast<std::size_t>(length) + 1, L'\0');
    if (FAILED(strings->GetString(index, value.data(), length + 1))) {
        return {};
    }
    value.resize(length);
    return value;
}

} // namespace

std::wstring localized_string(IDWriteLocalizedStrings* strings, std::wstring_view preferred,
                               std::wstring_view fallback, std::wstring_view second_fallback) {
    if (strings == nullptr || strings->GetCount() == 0) {
        return {};
    }
    const std::wstring_view candidates[] = { preferred, fallback, second_fallback };
    for (const std::wstring_view candidate : candidates) {
        if (candidate.empty()) {
            continue;
        }
        const std::wstring locale(candidate);
        UINT32 index = 0;
        BOOL exists = FALSE;
        if (SUCCEEDED(strings->FindLocaleName(locale.c_str(), &index, &exists)) &&
            exists != FALSE) {
            std::wstring value = read_at(strings, index);
            if (!value.empty()) {
                return value;
            }
        }
    }
    return read_at(strings, 0);
}

std::wstring font_file_path(IDWriteFontFile* file) {
    if (file == nullptr) {
        return {};
    }
    const void* key = nullptr;
    UINT32 key_size = 0;
    if (FAILED(file->GetReferenceKey(&key, &key_size)) || key == nullptr) {
        return {};
    }
    ComPtr<IDWriteFontFileLoader> loader;
    if (FAILED(file->GetLoader(&loader)) || !loader) {
        return {};
    }
    ComPtr<IDWriteLocalFontFileLoader> local;
    if (FAILED(loader.As(&local)) || !local) {
        return {};
    }
    UINT32 length = 0;
    if (FAILED(local->GetFilePathLengthFromKey(key, key_size, &length))) {
        return {};
    }
    std::wstring path(static_cast<std::size_t>(length) + 1, L'\0');
    if (FAILED(local->GetFilePathFromKey(key, key_size, path.data(), length + 1))) {
        return {};
    }
    path.resize(length);
    return path;
}

bool create_file_collection(IDWriteFactory* factory, const std::vector<std::wstring>& files,
                            ComPtr<IDWriteFontCollection>& out, std::vector<std::wstring>* rejected,
                            const CancelCheck& cancelled) {
    out.Reset();
    if (factory == nullptr || files.empty()) {
        return false;
    }
    if (cancelled && cancelled()) {
        return false;
    }
    ComPtr<IDWriteFactory5> factory5;
    if (FAILED(factory->QueryInterface(IID_PPV_ARGS(&factory5))) || !factory5) {
        if (rejected != nullptr) {
            *rejected = files;
        }
        return false;
    }
    ComPtr<IDWriteFontSetBuilder1> builder;
    if (FAILED(factory5->CreateFontSetBuilder(&builder)) || !builder) {
        if (rejected != nullptr) {
            *rejected = files;
        }
        return false;
    }

    std::size_t added = 0;
    for (const std::wstring& path : files) {
        if (cancelled && cancelled()) {
            out.Reset();
            return false;
        }
        ComPtr<IDWriteFontFile> font_file;
        const HRESULT reference_result =
            factory->CreateFontFileReference(path.c_str(), nullptr, &font_file);
        if (FAILED(reference_result) || !font_file ||
            FAILED(builder->AddFontFile(font_file.Get()))) {
            if (rejected != nullptr) {
                rejected->push_back(path);
            }
            continue;
        }
        ++added;
    }
    if (added == 0) {
        return false;
    }

    ComPtr<IDWriteFontSet> font_set;
    if (FAILED(builder->CreateFontSet(&font_set)) || !font_set) {
        return false;
    }
    if (cancelled && cancelled()) {
        return false;
    }
    ComPtr<IDWriteFontCollection1> collection1;
    if (FAILED(factory5->CreateFontCollectionFromFontSet(font_set.Get(), &collection1)) ||
        !collection1) {
        return false;
    }
    ComPtr<IDWriteFontCollection> collection;
    if (FAILED(collection1.As(&collection)) || !collection) {
        return false;
    }
    out = std::move(collection);
    return true;
}

} // namespace ut::core
