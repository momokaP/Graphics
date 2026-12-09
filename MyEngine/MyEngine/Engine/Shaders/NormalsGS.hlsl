#include "SceneCommon.hlsli"
#include "DebugLines.hlsli"

void EmitLine(inout LineStream<LineVertex> stream, float3 a, float3 b, float3 color)
{
    LineVertex v;
    v.color = color;
    v.posProj = mul(float4(a, 1.0f), g_frame.viewProj);
    stream.Append(v);
    v.posProj = mul(float4(b, 1.0f), g_frame.viewProj);
    stream.Append(v);
    stream.RestartStrip();

}

void EmitThickLine(inout TriangleStream<LineVertex> stream, float3 a, float3 b, float3 color)
{
    float4 ca = mul(float4(a, 1.0f), g_frame.viewProj);
    float4 cb = mul(float4(b, 1.0f), g_frame.viewProj);
    if (ca.w <= 0.0 || cb.w <= 0.0)
        return; // 카메라 뒤 (간단히 버림)

    float2 halfVp = 0.5 * g_debug.viewportSize;
    float2 sa = ca.xy / ca.w * halfVp; // 화면 픽셀 단위 (중심 기준)
    float2 sb = cb.xy / cb.w * halfVp;
    float2 dir = sb - sa;
    float len = length(dir);
    dir = len > 1e-4 ? dir / len : float2(1, 0); // 화면에서 점으로 보이는 선 대비

    float2 perp = float2(-dir.y, dir.x) * (0.5 * g_debug.lineWidth); // 두께 방향 (픽셀)
    float4 offA = float4(perp / halfVp * ca.w, 0, 0); // 픽셀 → 클립 공간 (w를 곱해 원근 보정)
    float4 offB = float4(perp / halfVp * cb.w, 0, 0);

    LineVertex v;
    v.color = color;
    v.posProj = ca + offA;
    stream.Append(v);
    v.posProj = ca - offA;
    stream.Append(v);
    v.posProj = cb + offB;
    stream.Append(v);
    v.posProj = cb - offB;
    stream.Append(v);
    stream.RestartStrip();
}

[maxvertexcount(36)] // 정점 3 × 선 3 × 사각형 4정점
void main(
	triangle PSInput tri[3],
	inout TriangleStream<LineVertex> stream
)
{
    float len = g_debug.lineLength;
    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        float3 p = tri[i].posWorld;
        float3 N = normalize(tri[i].normalWorld);
        float3 T = normalize(tri[i].tangentWorld.xyz);
        float3 B = cross(N, T) * tri[i].tangentWorld.w;
        EmitThickLine(stream, p, p + N * len, float3(0.0, 0.0, 1.0));
        EmitThickLine(stream, p, p + T * len, float3(1.0, 0.0, 0.0));
        EmitThickLine(stream, p, p + B * len, float3(0.0, 1.0, 0.0));
    }
}