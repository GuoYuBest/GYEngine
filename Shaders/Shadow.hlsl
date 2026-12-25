#include "ShaderCommon.hlsl"

struct ShadowVertexIn
{
	float3 Position : POSITION;
#ifdef SKINNED
	float3 BoneWeights : WEIGHTS;
	uint4 BoneIndices : BONEINDICES;
#endif
};

struct ShadowVertexOut
{
	float4 Position : SV_POSITION;
#ifdef POINT_SHADOW_PASS
	float3 WorldPosition : TEXCOORD0;
#endif
};

ShadowVertexOut VertexShaderMain(ShadowVertexIn Vertex)
{
	float3 Position = Vertex.Position;
#ifdef SKINNED
	// guoyu:阴影使用主通道已上传的骨骼矩阵、权重和一基索引。
	const float4 Weights = float4(Vertex.BoneWeights, 1.f - dot(Vertex.BoneWeights, float3(1.f, 1.f, 1.f)));
	Position = 0.f;
	[unroll]
	for (int Slot = 0; Slot < 4; ++Slot)
	{
		const uint Index = Vertex.BoneIndices[Slot];
		if (Index > 0 && Index <= 64)
		{
			Position += Weights[Slot] * mul(float4(Vertex.Position, 1.f), SkinnedBoneTransform[Index - 1]).xyz;
		}
	}
#endif
	const float4 WorldPosition = mul(float4(Position, 1.f), WorldMatrix);
	ShadowVertexOut Out;
	Out.Position = mul(WorldPosition, ViewProjectionMatrix);
#ifdef POINT_SHADOW_PASS
	Out.WorldPosition = WorldPosition.xyz;
#endif
	return Out;
}

#ifdef POINT_SHADOW_PASS
float PixelShaderMain(ShadowVertexOut Vertex) : SV_TARGET
{
	return saturate(distance(Vertex.WorldPosition, ViewportPosition.xyz) / ViewportPosition.w);
}
#else
void PixelShaderMain(ShadowVertexOut Vertex)
{
}
#endif
