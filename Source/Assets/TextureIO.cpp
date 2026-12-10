#include "TextureIO.h"

#include <DirectXTex.h>
#include <objbase.h>

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <cstring>
#include <iomanip>
#include <limits>
#include <sstream>
#include <utility>

namespace Transdersal::Assets {
namespace {

bool Fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

std::wstring LowerExt(const std::filesystem::path& path) {
    std::wstring extension = path.extension().wstring();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](wchar_t value) {
        return static_cast<wchar_t>(std::towlower(value));
    });
    return extension;
}

std::string DescribeHRESULT(HRESULT hr) {
    std::ostringstream message;
    message << "DirectXTex failed to decode the image (HRESULT 0x" << std::hex << std::uppercase
        << static_cast<std::uint32_t>(hr) << ").";
    return message.str();
}

} // namespace

bool TextureIO::LoadImageFile(const std::filesystem::path& path, TextureImage& image, std::string* error) {
    if (!std::filesystem::exists(path)) return Fail(error, "Texture file not found: " + path.string());

    DirectX::ScratchImage decoded;
    DirectX::TexMetadata metadata{};
    const std::wstring extension = LowerExt(path);
    HRESULT hr = E_FAIL;
    bool initializedCom = false;
    if (extension == L".dds") {
        hr = DirectX::LoadFromDDSFile(path.c_str(), DirectX::DDS_FLAGS_NONE, &metadata, decoded);
    } else if (extension == L".tga") {
        hr = DirectX::LoadFromTGAFile(path.c_str(), DirectX::TGA_FLAGS_NONE, &metadata, decoded);
    } else if (extension == L".hdr") {
        hr = DirectX::LoadFromHDRFile(path.c_str(), &metadata, decoded);
    } else {
        const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        initializedCom = SUCCEEDED(comHr);
        if (FAILED(comHr) && comHr != RPC_E_CHANGED_MODE)
            return Fail(error, "Could not initialize COM for WIC texture decoding.");
        hr = DirectX::LoadFromWICFile(path.c_str(), DirectX::WIC_FLAGS_NONE, &metadata, decoded);
    }

    if (initializedCom) CoUninitialize();
    if (FAILED(hr)) return Fail(error, DescribeHRESULT(hr) + " File: " + path.string());

    if (metadata.width == 0 || metadata.height == 0 || metadata.width > 8192 || metadata.height > 8192)
        return Fail(error, "Invalid or oversized texture dimensions.");

    const DirectX::Image* source = decoded.GetImage(0, 0, 0);
    if (!source) return Fail(error, "The decoded texture has no base image.");

    // DirectXTex rejects a conversion where the source already has the target
    // format (E_INVALIDARG), and WIC decodes some BMP/PNG files straight to
    // RGBA8. Keep the decoded image in that case and only convert otherwise.
    DirectX::ScratchImage rgbaImage;
    const DirectX::Image* rgba = source;
    if (source->format != DXGI_FORMAT_R8G8B8A8_UNORM) {
        hr = DirectX::Convert(*source, DXGI_FORMAT_R8G8B8A8_UNORM,
            DirectX::TEX_FILTER_DEFAULT, DirectX::TEX_THRESHOLD_DEFAULT, rgbaImage);
        if (FAILED(hr)) return Fail(error, DescribeHRESULT(hr) + " Could not convert to RGBA8.");
        rgba = rgbaImage.GetImage(0, 0, 0);
    }
    if (!rgba || rgba->rowPitch < static_cast<std::size_t>(metadata.width) * 4u)
        return Fail(error, "DirectXTex returned an invalid RGBA image layout.");

    const std::uint64_t byteCount = static_cast<std::uint64_t>(metadata.width) * metadata.height * 4ull;
    if (byteCount > (std::numeric_limits<std::size_t>::max)())
        return Fail(error, "Texture exceeds the available address space.");

    TextureImage loaded;
    loaded.width = static_cast<std::uint32_t>(metadata.width);
    loaded.height = static_cast<std::uint32_t>(metadata.height);
    loaded.rgba.resize(static_cast<std::size_t>(byteCount));
    const std::size_t rowBytes = static_cast<std::size_t>(loaded.width) * 4u;
    for (std::uint32_t row = 0; row < loaded.height; ++row) {
        std::memcpy(loaded.rgba.data() + static_cast<std::size_t>(row) * rowBytes,
            rgba->pixels + static_cast<std::size_t>(row) * rgba->rowPitch, rowBytes);
    }

    image = std::move(loaded);
    if (error) error->clear();
    return true;
}

} // namespace Transdersal::Assets
