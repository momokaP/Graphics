#include "PostCommon.hlsli"
#include "Tonemap.hlsli"

Texture2D g_scene : register(t0);
Texture2D g_bloom : register(t1);
StructuredBuffer<float> g_exposure : register(t2);

float3 DrawHistogram(float2 pixel, float3 color)
{
    float2 size = 1.0 / g_post.invSize;
    float2 p = pixel - float2(size.x - 256 - 16, size.y - 96 - 16);
    if (any(p < 0) || p.x >= 256 || p.y >= 96)
        return color;
    
    uint bin = uint(p.x);
    float h = g_exposure[EXPOSURE_HIST_OFFSET + bin];
    bool bar = bin > 0 && (96 - p.y) < h * 96;
    color = color * 0.25 + (bar ? 0.6 : 0.0);
    if (abs(p.x - g_exposure[EXPOSURE_ADAPTED_BIN]) < 1.0)
        color = float3(1, 0.2, 0.2);
    return color;
}

float4 main(float4 pos : SV_POSITION) : SV_TARGET
{
    float2 uv = pos.xy * g_post.invSize;
    float3 scene = g_scene.Sample(g_linearClamp, uv).rgb;
    float3 bloom = g_bloom.Sample(g_linearClamp, uv).rgb;

    float3 hdr = lerp(scene, bloom, g_post.bloomParam);
    float exposure = (g_post.flags & POST_FLAG_AUTO_EXPOSURE) ? g_exposure[EXPOSURE_VALUE] : g_post.exposure;
    float3 exposed = hdr * exposure;
    
    float3 display = (g_post.flags & POST_FLAG_FALSE_COLOR) ? FalseColor(exposed) : LinearToSRGB(Tonemap(exposed, g_post.tonemapper));
    if (g_post.flags & POST_FLAG_HISTOGRAM)
        display = DrawHistogram(pos.xy, display);
    return float4(display, 1.0);
}