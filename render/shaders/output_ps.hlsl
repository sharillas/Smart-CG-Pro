#include "quad_common.hlsli"

Texture2D g_composite : register(t0);
Texture2D g_background : register(t1);  // só no modo 6: o vídeo de uma entrada, por baixo do grafismo
SamplerState g_sampler : register(s0);

// A mesma conta de smartcg::convertSignal (core/src/color.cpp): o teste do render compara as duas.
static const float kSdrGamma = 2.4;

float3 pqEncode(float3 y) {
  const float m1 = 2610.0 / 16384.0, m2 = 2523.0 / 4096.0 * 128.0, c1 = 3424.0 / 4096.0, c2 = 2413.0 / 4096.0 * 32.0, c3 = 2392.0 / 4096.0 * 32.0;
  float3 p = pow(saturate(y), m1);
  return pow((c1 + c2 * p) / (1.0 + c3 * p), m2);
}

float3 hlgEncode(float3 e) {
  const float a = 0.17883277, b = 0.28466892, c = 0.55991073;
  e = max(e, 0.0);
  float3 low = sqrt(3.0 * e);
  float3 high = a * log(max(12.0 * e - b, 1e-6)) + c;
  return float3(e.x <= 1.0 / 12.0 ? low.x : high.x, e.y <= 1.0 / 12.0 ? low.y : high.y, e.z <= 1.0 / 12.0 ? low.z : high.z);
}

// space: 0 Rec. 709, 1 Rec. 2020, 2 HLG, 3 PQ. range: 0 total, 1 legal.
float3 convertSignal(float3 v, int space, int range) {
  v = saturate(v);
  if (space != 0) {
    float3 s = pow(v, kSdrGamma);
    float3 l = float3(dot(s, float3(0.6274, 0.3293, 0.0433)), dot(s, float3(0.0691, 0.9195, 0.0114)), dot(s, float3(0.0164, 0.0880, 0.8956)));
    if (space == 3) v = pqEncode(l * (203.0 / 10000.0));
    else if (space == 2) v = hlgEncode(pow(max(l, 0.0) * (203.0 / 1000.0), 1.0 / 1.2));
    else v = pow(saturate(l), 1.0 / kSdrGamma);
    v = saturate(v);
  }
  if (range == 1) v = (16.0 + 219.0 * v) / 255.0;
  return v;
}

// Converte a composição (premultiplied) para o sinal de uma saída.
// g_target.z = modo (0 fill, 1 fill straight, 2 key, 3 antevisão, 4 fill com alfa, 5 fill straight com alfa,
// 6 grafismo sobre o vídeo da entrada, sem conversão de cor: é só para os monitores);
// g_color.x = lado do xadrez em píxeis do alvo; g_color.y = norma de cor; g_color.z = gama (0 total, 1 legal).
float4 main(VSOut i) : SV_Target {
  float4 c = saturate(g_composite.Sample(g_sampler, i.uv));
  int mode = (int)g_target.z;
  int space = (int)(g_color.y + 0.5);
  int range = (int)(g_color.z + 0.5);
  float3 straight = c.a > 0.0 ? saturate(c.rgb / c.a) : float3(0.0, 0.0, 0.0);
  if (mode == 0) return float4(convertSignal(c.rgb, space, range), 1.0);
  if (mode == 1) return float4(convertSignal(straight, space, range), 1.0);
  if (mode == 2) return float4(convertSignal(c.aaa, 0, range), 1.0);
  if (mode == 4) return float4(convertSignal(c.rgb, space, range), c.a);
  if (mode == 5) return float4(convertSignal(straight, space, range), c.a);
  if (mode == 6) return float4(c.rgb + g_background.Sample(g_sampler, i.uv).rgb * (1.0 - c.a), 1.0);

  float2 cell = floor(i.local / max(g_color.x, 1.0));
  float odd = fmod(cell.x + cell.y, 2.0);
  float3 check = lerp(float3(0x3A, 0x3C, 0x41) / 255.0, float3(0x2F, 0x31, 0x35) / 255.0, odd);
  return float4(c.rgb + check * (1.0 - c.a), 1.0);
}
