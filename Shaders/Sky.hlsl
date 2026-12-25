#include "ShaderCommon.hlsl"

struct MeshVertexIn
{
	float3 Position : POSITION;
	float3 Normal : NORMAL;
	float2 TexCoord : TEXCOORD;
};

struct MeshVertexOut
{
	float3 CubeDirection : TEXCOORD0;
	float4 Position : SV_POSITION;
};

MeshVertexOut VertexShaderMain(MeshVertexIn Input)
{
	MeshVertexOut Output;
	const float4 WorldPosition = mul(float4(Input.Position, 1.f), WorldMatrix);
	Output.CubeDirection = Input.Position;
	Output.Position = mul(WorldPosition, ViewProjectionMatrix);
	return Output;
}

float4 PixelShaderMain(MeshVertexOut Input) : SV_TARGET
{
	// guoyu:天空使用立方体贴图的颜色，避免把天空网格的距离用于场景雾化。
	return SimpleCubeMap.Sample(AnisotropicSampler, Input.CubeDirection);
}
