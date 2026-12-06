#include "quad_common.hlsli"

// Retângulo de cor, com cantos redondos por distância assinada; com raio negativo, a elipse inscrita.
// g_target.z = raio em píxeis (negativo: elipse), g_target.w = opacidade, g_color = cor premultiplied.
float4 main(VSOut i) : SV_Target {
  float radius = g_target.z;
  float coverage = 1.0;
  if (radius < 0.0) {
    // Distância à aresta da elipse, em píxeis: (k − 1) a dividir pelo que k varia por píxel.
    float2 halfSize = g_rect.zw * 0.5;
    float2 p = (i.local - halfSize) / halfSize;
    float k = length(p);
    float perPixel = length(p / halfSize) / max(k, 1e-6);
    coverage = saturate(0.5 - (k - 1.0) / max(perPixel, 1e-6));
  } else if (radius > 0.0) {
    float2 halfSize = g_rect.zw * 0.5;
    float2 q = abs(i.local - halfSize) - (halfSize - radius);
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
    coverage = saturate(0.5 - d);  // suavização de 1 px na aresta
  }
  return g_color * (g_target.w * coverage);
}
