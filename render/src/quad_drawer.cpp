#include <cmath>
#include "quad_drawer.h"

#include <cstring>

#include "shaders/quad_vs.h"
#include "win_util.h"

namespace smartcg {

QuadDrawer::QuadDrawer(GpuDevice& gpu) : gpu_(gpu) {
  ID3D11Device* device = gpu_.device();

  check(device->CreateVertexShader(g_quad_vs, sizeof(g_quad_vs), nullptr, &vertexShader_), "CreateVertexShader");
  const D3D11_INPUT_ELEMENT_DESC elements[] = {
      {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
  };
  check(device->CreateInputLayout(elements, 1, g_quad_vs, sizeof(g_quad_vs), &layout_), "CreateInputLayout");

  // Quadrado unitário em tira de triângulos.
  const float corners[] = {0, 0, 1, 0, 0, 1, 1, 1};
  D3D11_BUFFER_DESC vertexDesc{};
  vertexDesc.ByteWidth = sizeof(corners);
  vertexDesc.Usage = D3D11_USAGE_IMMUTABLE;
  vertexDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
  const D3D11_SUBRESOURCE_DATA vertexData{corners, 0, 0};
  check(device->CreateBuffer(&vertexDesc, &vertexData, &vertices_), "CreateBuffer (vértices)");

  D3D11_BUFFER_DESC constantDesc{};
  constantDesc.ByteWidth = sizeof(DrawConstants);
  constantDesc.Usage = D3D11_USAGE_DYNAMIC;
  constantDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  constantDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
  check(device->CreateBuffer(&constantDesc, nullptr, &constants_), "CreateBuffer (constantes)");

  D3D11_SAMPLER_DESC samplerDesc{};
  samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
  samplerDesc.AddressU = samplerDesc.AddressV = samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
  samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
  check(device->CreateSamplerState(&samplerDesc, &sampler_), "CreateSamplerState");

  D3D11_RASTERIZER_DESC rasterDesc{};
  rasterDesc.FillMode = D3D11_FILL_SOLID;
  rasterDesc.CullMode = D3D11_CULL_NONE;
  rasterDesc.DepthClipEnable = TRUE;
  rasterDesc.ScissorEnable = TRUE;  // para os recortes; sem recorte a tesoura cobre o alvo inteiro
  check(device->CreateRasterizerState(&rasterDesc, &rasterizer_), "CreateRasterizerState");
}

void QuadDrawer::bind() {
  ID3D11DeviceContext* context = gpu_.context();
  ID3D11Buffer* vertexBuffer = vertices_.Get();
  const UINT stride = sizeof(float) * 2, offset = 0;
  context->IASetInputLayout(layout_.Get());
  context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
  context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
  context->VSSetShader(vertexShader_.Get(), nullptr, 0);
  context->GSSetShader(nullptr, nullptr, 0);
  ID3D11Buffer* constantBuffer = constants_.Get();
  context->VSSetConstantBuffers(0, 1, &constantBuffer);
  context->PSSetConstantBuffers(0, 1, &constantBuffer);
  ID3D11SamplerState* sampler = sampler_.Get();
  context->PSSetSamplers(0, 1, &sampler);
  context->RSSetState(rasterizer_.Get());
  clearClip();
  context->OMSetDepthStencilState(nullptr, 0);
}

void QuadDrawer::draw(const DrawConstants& constants, ID3D11PixelShader* shader, ID3D11ShaderResourceView* texture, ID3D11ShaderResourceView* second) {
  ID3D11DeviceContext* context = gpu_.context();
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(context->Map(constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
  std::memcpy(mapped.pData, &constants, sizeof(constants));
  context->Unmap(constants_.Get(), 0);
  context->PSSetShader(shader, nullptr, 0);
  context->PSSetShaderResources(0, 1, &texture);
  if (second) context->PSSetShaderResources(1, 1, &second);
  context->Draw(4, 0);
}

void QuadDrawer::setClip(float left, float top, float right, float bottom) {
  const D3D11_RECT rect{static_cast<LONG>(std::lround(left)), static_cast<LONG>(std::lround(top)), static_cast<LONG>(std::lround(right)),
                        static_cast<LONG>(std::lround(bottom))};
  gpu_.context()->RSSetScissorRects(1, &rect);
}

void QuadDrawer::clearClip() {
  const D3D11_RECT everything{0, 0, 16384, 16384};
  gpu_.context()->RSSetScissorRects(1, &everything);
}

void QuadDrawer::unbindTexture() {
  ID3D11ShaderResourceView* none[2] = {nullptr, nullptr};
  gpu_.context()->PSSetShaderResources(0, 2, none);
}

}  // namespace smartcg
