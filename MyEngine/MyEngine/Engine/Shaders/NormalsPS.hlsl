#include "SceneCommon.hlsli"
#include "DebugLines.hlsli"

float4 main(LineVertex input) : SV_TARGET
{
	return float4(input.color * g_debug.tint, 1.0f);
}