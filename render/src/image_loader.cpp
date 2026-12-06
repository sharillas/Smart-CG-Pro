#include <smartcg/render/image_loader.h>

#include <smartcg/render/strings.h>
#include <wincodec.h>

#include "win_util.h"

namespace smartcg {

using Microsoft::WRL::ComPtr;

ImagePixels decodeImage(const std::filesystem::path& file) {
  const std::string name = narrow(file.filename().wstring());
  const auto fail = [&](const char* why) { return ImageError("imagem \"" + name + "\": " + why); };

  const ComScope com;
  ComPtr<IWICImagingFactory> factory;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
    throw fail("o Windows não tem o componente de imagens (WIC)");

  std::error_code ec;
  if (!std::filesystem::is_regular_file(file, ec)) throw fail("o ficheiro não existe");

  ComPtr<IWICBitmapDecoder> decoder;
  if (FAILED(factory->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder)))
    throw fail("não é uma imagem que se consiga abrir");
  ComPtr<IWICBitmapFrameDecode> frame;
  if (FAILED(decoder->GetFrame(0, &frame))) throw fail("não tem nenhuma imagem dentro");

  ComPtr<IWICFormatConverter> converter;
  if (FAILED(factory->CreateFormatConverter(&converter)) ||
      FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom)))
    throw fail("tem um formato de cor que não se consegue converter");

  UINT width = 0, height = 0;
  if (FAILED(converter->GetSize(&width, &height)) || width == 0 || height == 0) throw fail("não tem tamanho");
  if (width > 16384 || height > 16384) throw fail("é grande demais (máximo 16384 px de lado)");

  ImagePixels pixels;
  pixels.width = static_cast<int>(width);
  pixels.height = static_cast<int>(height);
  pixels.bgra.resize(static_cast<std::size_t>(width) * height * 4);
  if (FAILED(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.bgra.size()), pixels.bgra.data())))
    throw fail("está estragada");
  return pixels;
}

Texture loadImage(GpuDevice& gpu, const std::filesystem::path& file) {
  const ImagePixels pixels = decodeImage(file);

  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = static_cast<UINT>(pixels.width);
  desc.Height = static_cast<UINT>(pixels.height);
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_IMMUTABLE;
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  const D3D11_SUBRESOURCE_DATA data{pixels.bgra.data(), static_cast<UINT>(pixels.width) * 4, 0};

  Texture texture;
  if (FAILED(gpu.device()->CreateTexture2D(&desc, &data, &texture.tex)) ||
      FAILED(gpu.device()->CreateShaderResourceView(texture.tex.Get(), nullptr, &texture.srv)))
    throw ImageError("imagem \"" + narrow(file.filename().wstring()) + "\": a gráfica não a aceitou");
  texture.width = pixels.width;
  texture.height = pixels.height;
  return texture;
}

}  // namespace smartcg
