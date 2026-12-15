#include "quad_common.hlsli"

Texture2D g_texture : register(t0);
SamplerState g_sampler : register(s0);

// Um frame de vídeo. g_color.xy = a parte da textura que tem imagem (o resto é enchimento dos blocos de 4x4);
// g_color.z = como ler a cor: 0 já multiplicada pelo alfa, 1 com alfa direto, 2 YCoCg do HAP Q, 3 opaca.
// g_target.w = opacidade.
float4 main(VSOut i) : SV_Target {
  float4 c = g_texture.Sample(g_sampler, i.uv * g_color.xy);
  const int mode = (int)(g_color.z + 0.5);
  if (mode == 1) {
    c.rgb *= c.a;
  } else if (mode == 2) {
    // HAP Q: R = Co, G = Cg, B = escala, A = Y (a norma do HAP).
    const float scale = c.b * (255.0 / 8.0) + 1.0;
    const float co = (c.r - 0.50196078431373) / scale;
    const float cg = (c.g - 0.50196078431373) / scale;
    c = float4(saturate(float3(c.a + co - cg, c.a + cg, c.a - co - cg)), 1.0);
  } else if (mode == 3) {
    c.a = 1.0;
  }
  return c * g_target.w;
}
