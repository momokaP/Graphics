#include "Tessellation.hlsli"

// 에지 계수: 에지 중점이 가까우면 tessMaxFactor, 멀면 1
//   ⚠ 에지의 두 끝점만 사용 → 이웃 패치도 같은 값 → 틈 없음
float EdgeFactor(float3 a, float3 b)
{
    float d = distance((a + b) * 0.5, g_frame.eyeWorld);
    float t = saturate((d - g_frame.tessMinDist) / max(g_frame.tessMaxDist - g_frame.tessMinDist, 1e-3));
    return lerp(g_frame.tessMaxFactor, 1.0, t);

}

PatchConstants PatchConstantsFunc(InputPatch<TessControlPoint, 3> p)
{
    PatchConstants o;
    o.edges[0] = EdgeFactor(p[1].posWorld, p[2].posWorld);
    o.edges[1] = EdgeFactor(p[2].posWorld, p[0].posWorld);
    o.edges[2] = EdgeFactor(p[0].posWorld, p[1].posWorld);
    o.inside = (o.edges[0] + o.edges[1] + o.edges[2]) / 3.0;
    
    float2 s = g_material.uvScale;
    float3 e1 = p[1].posWorld - p[0].posWorld, e2 = p[2].posWorld - p[0].posWorld;
    float2 d1 = (p[1].texcoord - p[0].texcoord) * s, d2 = (p[2].texcoord - p[0].texcoord) * s;
    float det = d1.x * d2.y - d2.x * d1.y;
    float r = abs(det) > 1e-10 ? 1.0 / det : 0.0;
    o.dPdu = (e1 * d2.y - e2 * d1.y) * r;
    o.dPdv = (e2 * d1.x - e1 * d2.x) * r;
    return o;
}

[domain("tri")]
[partitioning("fractional_odd")]
[outputtopology("triangle_cw")]
[outputcontrolpoints(3)]
[patchconstantfunc("PatchConstantsFunc")]
[maxtessfactor(64.0)]
TessControlPoint main( 
	InputPatch<TessControlPoint, 3> p,
	uint i : SV_OutputControlPointID)
{
    return p[i];
}
