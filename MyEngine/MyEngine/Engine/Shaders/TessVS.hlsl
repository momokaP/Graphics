#include "Tessellation.hlsli"

TessControlPoint main(VSInput input)
{
    TessControlPoint o;
    o.posWorld = mul(float4(input.posModel, 1.0f), g_object.world).xyz;
    o.normalWorld = normalize(mul(float4(input.normalModel, 0.0f), g_object.worldInvTranspose).xyz);
    float3 t = mul(float4(input.tangentModel.xyz, 0.0f), g_object.world).xyz;
    o.tangentWorld = float4(normalize(t), input.tangentModel.w);
    o.texcoord = input.texcoord;
	return o;
}