#include <smartcg/render/readback.h>

#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <system_error>

#include "win_util.h"

namespace smartcg {
namespace {

using Microsoft::WRL::ComPtr;

float halfToFloat(std::uint16_t h) {
  const std::uint32_t exponent = (h >> 10) & 0x1Fu, mantissa = h & 0x3FFu;
  float value;
  if (exponent == 0) {
    value = static_cast<float>(mantissa) * (1.0f / 16777216.0f);  // subnormal: mantissa × 2^-24
  } else if (exponent == 31) {
    value = mantissa ? 0.0f : 65504.0f;  // NaN conta como 0; infinito como o máximo
  } else {
    const std::uint32_t bits = ((exponent + 112u) << 23) | (mantissa << 13);
    std::memcpy(&value, &bits, sizeof(value));
  }
  return (h & 0x8000u) ? -value : value;
}

std::uint8_t toByte(float v) {
  if (!(v > 0.0f)) return 0;
  return static_cast<std::uint8_t>(std::lround(std::min(v, 1.0f) * 255.0f));
}

// Escreve os píxeis num codificador PNG já ligado ao seu destino.
bool writePng(IWICImagingFactory* factory, IStream* stream, const std::vector<std::uint8_t>& bgra, int width, int height) {
  ComPtr<IWICBitmapEncoder> encoder;
  if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) return false;
  if (FAILED(encoder->Initialize(stream, WICBitmapEncoderNoCache))) return false;
  ComPtr<IWICBitmapFrameEncode> frame;
  if (FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr))) return false;
  if (FAILED(frame->SetSize(static_cast<UINT>(width), static_cast<UINT>(height)))) return false;
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  if (FAILED(frame->SetPixelFormat(&format)) || !IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA)) return false;
  const UINT stride = static_cast<UINT>(width) * 4;
  if (FAILED(frame->WritePixels(static_cast<UINT>(height), stride, static_cast<UINT>(bgra.size()), const_cast<BYTE*>(bgra.data()))))
    return false;
  return SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

bool validPixels(const std::vector<std::uint8_t>& bgra, int width, int height) {
  return width > 0 && height > 0 && bgra.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
}

}  // namespace

std::vector<std::uint8_t> readBgra8(GpuDevice& gpu, ID3D11Texture2D* texture) {
  if (!texture) throw std::runtime_error("readBgra8: falta a textura");
  D3D11_TEXTURE2D_DESC desc{};
  texture->GetDesc(&desc);
  const bool bgra = desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM, rgba = desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM,
             half = desc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT;
  if (!bgra && !rgba && !half) throw std::runtime_error("readBgra8: formato de textura não suportado");

  D3D11_TEXTURE2D_DESC stagingDesc = desc;
  stagingDesc.MipLevels = 1;
  stagingDesc.ArraySize = 1;
  stagingDesc.Usage = D3D11_USAGE_STAGING;
  stagingDesc.BindFlags = 0;
  stagingDesc.MiscFlags = 0;
  stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  ComPtr<ID3D11Texture2D> staging;
  check(gpu.device()->CreateTexture2D(&stagingDesc, nullptr, &staging), "CreateTexture2D (leitura)");
  gpu.context()->CopySubresourceRegion(staging.Get(), 0, 0, 0, 0, texture, 0, nullptr);

  D3D11_MAPPED_SUBRESOURCE mapped{};
  check(gpu.context()->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Map (leitura)");
  const std::size_t width = desc.Width, height = desc.Height;
  std::vector<std::uint8_t> out(width * height * 4);
  for (std::size_t y = 0; y < height; y++) {
    const auto* row = static_cast<const std::uint8_t*>(mapped.pData) + y * mapped.RowPitch;
    std::uint8_t* dst = out.data() + y * width * 4;
    if (bgra) {
      std::memcpy(dst, row, width * 4);
    } else if (rgba) {
      for (std::size_t x = 0; x < width; x++) {
        dst[x * 4 + 0] = row[x * 4 + 2];
        dst[x * 4 + 1] = row[x * 4 + 1];
        dst[x * 4 + 2] = row[x * 4 + 0];
        dst[x * 4 + 3] = row[x * 4 + 3];
      }
    } else {
      const auto* texels = reinterpret_cast<const std::uint16_t*>(row);
      for (std::size_t x = 0; x < width; x++) {
        dst[x * 4 + 0] = toByte(halfToFloat(texels[x * 4 + 2]));
        dst[x * 4 + 1] = toByte(halfToFloat(texels[x * 4 + 1]));
        dst[x * 4 + 2] = toByte(halfToFloat(texels[x * 4 + 0]));
        dst[x * 4 + 3] = toByte(halfToFloat(texels[x * 4 + 3]));
      }
    }
  }
  gpu.context()->Unmap(staging.Get(), 0);
  return out;
}

bool savePng(const std::filesystem::path& file, const std::vector<std::uint8_t>& bgra, int width, int height) {
  if (!validPixels(bgra, width, height)) return false;
  std::error_code ignored;
  if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ignored);

  const ComScope com;
  ComPtr<IWICImagingFactory> factory;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) return false;
  ComPtr<IWICStream> stream;
  if (FAILED(factory->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(file.c_str(), GENERIC_WRITE))) return false;
  return writePng(factory.Get(), stream.Get(), bgra, width, height);
}

std::vector<std::uint8_t> encodePng(const std::vector<std::uint8_t>& bgra, int width, int height) {
  std::vector<std::uint8_t> out;
  if (!validPixels(bgra, width, height)) return out;

  const ComScope com;
  ComPtr<IWICImagingFactory> factory;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) return out;
  ComPtr<IStream> memory;
  if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &memory))) return out;
  if (!writePng(factory.Get(), memory.Get(), bgra, width, height)) return out;

  STATSTG stat{};
  if (FAILED(memory->Stat(&stat, STATFLAG_NONAME))) return out;
  out.resize(static_cast<std::size_t>(stat.cbSize.QuadPart));
  const LARGE_INTEGER start{};
  ULONG read = 0;
  if (FAILED(memory->Seek(start, STREAM_SEEK_SET, nullptr)) || FAILED(memory->Read(out.data(), static_cast<ULONG>(out.size()), &read)) ||
      read != out.size())
    out.clear();
  return out;
}

std::vector<std::uint8_t> loadPngRaw(const std::filesystem::path& file, int& width, int& height) {
  std::vector<std::uint8_t> out;
  width = height = 0;

  const ComScope com;
  ComPtr<IWICImagingFactory> factory;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) return out;
  ComPtr<IWICBitmapDecoder> decoder;
  if (FAILED(factory->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder))) return out;
  ComPtr<IWICBitmapFrameDecode> frame;
  if (FAILED(decoder->GetFrame(0, &frame))) return out;
  ComPtr<IWICBitmapSource> converted;
  if (FAILED(WICConvertBitmapSource(GUID_WICPixelFormat32bppBGRA, frame.Get(), &converted))) return out;
  UINT w = 0, h = 0;
  if (FAILED(converted->GetSize(&w, &h)) || w == 0 || h == 0) return out;
  out.resize(static_cast<std::size_t>(w) * h * 4);
  if (FAILED(converted->CopyPixels(nullptr, w * 4, static_cast<UINT>(out.size()), out.data()))) {
    out.clear();
    return out;
  }
  width = static_cast<int>(w);
  height = static_cast<int>(h);
  return out;
}

}  // namespace smartcg
