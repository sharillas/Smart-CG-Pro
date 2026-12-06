#include "quad_common.hlsli"

Texture2D g_composite : register(t0);
SamplerState g_sampler : register(s0);

// Converte a composição (premultiplied) para o sinal de uma saída.
// g_target.z = modo (0 fill, 1 fill straight, 2 key, 3 antevisão, 4 fill com alfa, 5 fill straight com alfa);
// g_color.x = lado do xadrez em píxeis do alvo.
float4 main(VSOut i) : SV_Target {
  float4 c = saturate(g_composite.Sample(g_sampler, i.uv));
  int mode = (int)g_target.z;
  if (mode == 0) return float4(c.rgb, 1.0);
  if (mode == 1) return float4(c.a > 0.0 ? saturate(c.rgb / c.a) : float3(0.0, 0.0, 0.0), 1.0);
  if (mode == 2) return float4(c.aaa, 1.0);
  if (mode == 4) return c;
  if (mode == 5) return float4(c.a > 0.0 ? saturate(c.rgb / c.a) : float3(0.0, 0.0, 0.0), c.a);

  float2 cell = floor(i.local / max(g_color.x, 1.0));
  float odd = fmod(cell.x + cell.y, 2.0);
  float3 check = lerp(float3(0x3A, 0x3C, 0x41) / 255.0, float3(0x2F, 0x31, 0x35) / 255.0, odd);
  return float4(c.rgb + check * (1.0 - c.a), 1.0);
}
