#if !defined(SELECTION_STENCIL_MASK)
#include "ShaderCommon.hlsl"
#include "Material.hlsl"

struct MeshVertexIn
{
	float3 Position : POSITION;
	float3 Normal : NORMAL;
	float2 TexCoord : TEXCOORD;
};

struct MeshVertexOut
{
	float4 WorldPosition : POSITION;
	float4 PositionH : SV_POSITION;
	float3 Normal : NORMAL;
	float2 TexCoord  : TEXCOORD;
};

MeshVertexOut VertexShaderMain(MeshVertexIn MV)
{
	MaterialConstBuffer MatConstBuffer = Materials[MaterialIndex];

	MeshVertexOut Out = (MeshVertexOut)0;

	Out.WorldPosition = mul(float4(MV.Position, 1.0f), WorldMatrix);

	float3 ViewDirection = normalize(ViewportPosition.xyz - Out.WorldPosition.xyz);
	Out.WorldPosition.xyz += ViewDirection;

	Out.PositionH = mul(Out.WorldPosition, ViewProjectionMatrix);

	//ui坐标
	float4 MyTexCoord = mul(float4(MV.TexCoord, 0.0f, 1.f), ObjectTextureTransform);
	Out.TexCoord = mul(MyTexCoord, MatConstBuffer.TransformInformation).xy;

	//法线
	Out.Normal = mul(MV.Normal, (float3x3)NormalTransformation);

	return Out;
}

float4 PixelShaderMain(MeshVertexOut MVOut) :SV_TARGET
{
	float3 ModelNormal = normalize(MVOut.Normal);

	float3 ViewDirection = normalize(ViewportPosition.xyz - MVOut.WorldPosition.xyz);


	float NoV = dot(ModelNormal, ViewDirection);
	if (NoV <= 0.3f)
	{
		return float4(1.f, 1.f, 0.f, 1.f);
	}

	return float4(0.f, 0.f, 0.f, 0.f);
}

#else
float4 PixelShaderSelectionMask() : SV_TARGET
{
	// The selection PSO disables color writes; passage through the depth test updates stencil.
	return 0.f;
}
#endif
