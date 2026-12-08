#include "SceneCommon.hlsli"

PSInput main(VSInput input)
{
    PSInput output;

    float4 posWorld = mul(float4(input.posModel, 1.0f), g_object.world);
    output.posWorld = posWorld.xyz;
    output.posProj = mul(posWorld, g_frame.viewProj); // view * proj를 CPU에서 미리 곱해 둠

    output.normalWorld = normalize(mul(float4(input.normalModel, 0.0f), g_object.worldInvTranspose).xyz);
    output.texcoord = input.texcoord;
    
    // 탄젠트는 표면 위의 '방향'이라 world로 변환 (노멀만 역전치)
    float3 t = mul(float4(input.tangentModel.xyz, 0.0f), g_object.world).xyz;
    output.tangentWorld = float4(normalize(t), input.tangentModel.w);
    
    return output;
}