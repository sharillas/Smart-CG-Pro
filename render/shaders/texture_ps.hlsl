#include "quad_common.hlsli"

Texture2D g_texture : register(t0);
SamplerState g_sampler : register(s0);

// Textura premultiplied. g_target.w = opacidade.
float4 main(VSOut i) : SV_Target {
  return g_texture.Sample(g_sampler, i.uv) * g_target.w;
}
