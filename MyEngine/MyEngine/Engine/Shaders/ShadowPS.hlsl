#include "SceneCommon.hlsli"

// 깊이만 쓰는 패스에서 구멍 난 머티리얼(잎사귀, 철망)이 그림자에 구멍을 남기도록
void main(PSInput input)
{
    MaterialConstants m = g_material;
    float a = g_baseColorMap.Sample(g_anisoWrap, input.texcoord * m.uvScale).a;
    clip(a - m.alphaCutoff);
}