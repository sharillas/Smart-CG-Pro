#include "quad_common.hlsli"

VSOut main(float2 unit : POSITION) {
  VSOut o;
  float2 px = g_rect.xy + unit * g_rect.zw;
  o.pos = float4(px.x / g_target.x * 2.0 - 1.0, 1.0 - px.y / g_target.y * 2.0, 0.0, 1.0);
  o.uv = unit;
  o.local = unit * g_rect.zw;
  return o;
}
