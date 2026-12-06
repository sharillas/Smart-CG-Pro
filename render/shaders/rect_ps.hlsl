#include "quad_common.hlsli"

// Retângulo de cor, com cantos redondos por distância assinada.
// g_target.z = raio em píxeis, g_target.w = opacidade, g_color = cor premultiplied.
float4 main(VSOut i) : SV_Target {
  float radius = g_target.z;
  float coverage = 1.0;
  if (radius > 0.0) {
    float2 halfSize = g_rect.zw * 0.5;
    float2 q = abs(i.local - halfSize) - (halfSize - radius);
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
    coverage = saturate(0.5 - d);  // suavização de 1 px na aresta
  }
  return g_color * (g_target.w * coverage);
}
