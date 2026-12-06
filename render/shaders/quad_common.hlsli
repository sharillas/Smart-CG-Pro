// Partilhado por todos os shaders: um quadro desenhado como retângulo em píxeis do alvo.

cbuffer Draw : register(b0) {
  float4 g_rect;    // x, y, largura, altura, em píxeis do alvo
  float4 g_target;  // largura e altura do alvo; z e w são parâmetros do pixel shader
  float4 g_color;   // cor ou parâmetros do pixel shader
};

struct VSOut {
  float4 pos : SV_Position;
  float2 uv : TEXCOORD0;     // 0..1 dentro do retângulo
  float2 local : TEXCOORD1;  // píxeis a partir do canto do retângulo
};
