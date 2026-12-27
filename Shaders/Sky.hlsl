#include "ShaderCommon.hlsl"
#if defined(EXTENDED_LIGHTING)
#include "VolumetricLighting.hlsl"
#endif

struct MeshVertexIn
{
	float3 Position : POSITION;
	float3 Normal : NORMAL;
	float2 TexCoord : TEXCOORD;
};

struct MeshVertexOut
{
	float3 CubeDirection : TEXCOORD0;
#if defined(EXTENDED_LIGHTING)
	float3 WorldPosition : TEXCOORD1;
#endif
	float4 Position : SV_POSITION;
};

MeshVertexOut VertexShaderMain(MeshVertexIn Input)
{
	MeshVertexOut Output;
	const float4 WorldPosition = mul(float4(Input.Position, 1.f), WorldMatrix);
	Output.CubeDirection = Input.Position;
#if defined(EXTENDED_LIGHTING)
	Output.WorldPosition = WorldPosition.xyz;
#endif
	Output.Position = mul(WorldPosition, ViewProjectionMatrix);
	return Output;
}

float4 PixelShaderMain(MeshVertexOut Input) : SV_TARGET
{
	// guoyu:天空使用立方体贴图的颜色，避免把天空网格的距离用于场景雾化。
	float4 Color = SimpleCubeMap.Sample(AnisotropicSampler, Input.CubeDirection);
#if defined(EXTENDED_LIGHTING)
	Color.rgb = IntegrateVolumetricLighting(Color.rgb, Input.WorldPosition);
#endif
	return Color;
}
