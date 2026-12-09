#include "Tessellation.hlsli"

[domain("tri")]
PSInput main(
	PatchConstants pc,
	float3 bary : SV_DomainLocation,
	const OutputPatch<TessControlPoint, 3> p)
{
	// ── 무게중심 보간 ──
    float3 pos = p[0].posWorld * bary.x + p[1].posWorld * bary.y + p[2].posWorld * bary.z;
    float3 N = normalize(p[0].normalWorld * bary.x + p[1].normalWorld * bary.y + p[2].normalWorld * bary.z);
    float3 T = normalize(p[0].tangentWorld.xyz * bary.x + p[1].tangentWorld.xyz * bary.y + p[2].tangentWorld.xyz * bary.z);
    float2 uv = p[0].texcoord * bary.x + p[1].texcoord * bary.y + p[2].texcoord * bary.z;
    
    MaterialConstants mat = g_material;
    if (mat.textureFlags & MAT_TEX_HEIGHT)
    {
        float2 uvS = uv * mat.uvScale;
        
        float dist = distance(pos, g_frame.eyeWorld);
        float mip = saturate((dist - g_frame.tessMinDist) / max(g_frame.tessMaxDist - g_frame.tessMinDist, 1e-3)) * 6.0;
        float h = g_heightMap.SampleLevel(g_linearWrap, uvS, mip).r;
        
        float s = mat.heightScale * length(pc.dPdu);
        pos += N * (h - 1.0) * s;
        
        if (!(mat.textureFlags & MAT_TEX_NORMAL))
        {
            uint w, hh, mips;
            g_heightMap.GetDimensions(0, w, hh, mips);
            float2 e = exp2(mip) / float2(w, hh);
            float dhdu = (g_heightMap.SampleLevel(g_linearWrap, uvS + float2(e.x, 0), mip).r -
                          g_heightMap.SampleLevel(g_linearWrap, uvS - float2(e.x, 0), mip).r) / (2.0 * e.x);
            float dhdv = (g_heightMap.SampleLevel(g_linearWrap, uvS + float2(0, e.y), mip).r -
                          g_heightMap.SampleLevel(g_linearWrap, uvS - float2(0, e.y), mip).r) / (2.0 * e.y);
            float3 n = normalize(cross(pc.dPdu + N * dhdu * s, pc.dPdv + N * dhdv * s));
            N = dot(n, N) < 0.0 ? -n : n;
        }
    }

    PSInput o;
    o.posWorld = pos;
    o.posProj = mul(float4(pos, 1.0f), g_frame.viewProj);
    o.normalWorld = N;
    o.texcoord = uv;
    o.tangentWorld = float4(T, p[0].tangentWorld.w);
    return o;
}
