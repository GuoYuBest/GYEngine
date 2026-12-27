#include "Material.hlsl"

struct MeshVertexIn
{
	float3 Position : POSITION;
	float3 Normal : NORMAL;
	float3 UTangent: TANGENT;
	float2 TexCoord: TEXCOORD;
#if defined(SKINNED)
	float3 BoneWeights : WEIGHTS;
	uint4 BoneIndices : BONEINDICES;
#endif
};

struct MeshVertexOut
{
	float4 WorldPosition : POSITION;
	float4 Position : SV_POSITION;
	float3 Normal : NORMAL;
	float3 UTangent : TANGENT;
	float2 TexCoord: TEXCOORD;
};

MeshVertexOut VertexShaderMain(MeshVertexIn MV)
{
	MaterialConstBuffer MatConstBuffer = Materials[MaterialIndex];

	MeshVertexOut Out = (MeshVertexOut)0.f;
#if defined(SKINNED)
	const float4 Weights = float4(MV.BoneWeights, 1.f - (MV.BoneWeights.x + MV.BoneWeights.y + MV.BoneWeights.z));
	float3 SkinnedPosition = 0.f;
	float3 SkinnedNormal = 0.f;
	for (int Index = 0; Index < 4; ++Index)
	{
		// Import reserves index zero for empty slots, as in the main mesh pass.
		const int BoneIndex = MV.BoneIndices[Index] - 1;
		if (BoneIndex >= 0)
		{
			SkinnedPosition += Weights[Index] * mul(float4(MV.Position, 1.f), SkinnedBoneTransform[BoneIndex]).xyz;
			SkinnedNormal += Weights[Index] * mul(MV.Normal, (float3x3)SkinnedBoneTransform[BoneIndex]);
		}
	}
	MV.Position = SkinnedPosition;
	MV.Normal = SkinnedNormal;
#endif

	//世界坐标
	Out.WorldPosition = mul(float4(MV.Position, 1.f), WorldMatrix);

	//变换到齐次剪辑空间
	Out.Position = mul(Out.WorldPosition, ViewProjectionMatrix);

	//转法线
	Out.Normal = mul(MV.Normal, (float3x3)NormalTransformation);

	//切线
	Out.UTangent = mul(MV.UTangent, (float3x3)WorldMatrix);

	//ui坐标
	float4 MyTexCoord = mul(float4(MV.TexCoord, 0.0f, 1.f), ObjectTextureTransform);
	Out.TexCoord = mul(MyTexCoord, MatConstBuffer.TransformInformation).xy;

	return Out;
}

float4 PixelShaderMain(MeshVertexOut MVOut) :SV_TARGET
{
	const float LengthSquared = dot(MVOut.Normal, MVOut.Normal);
	const float3 WorldNormal = LengthSquared > 1.e-8f ? MVOut.Normal * rsqrt(LengthSquared) : 0.f;
#if defined(SCREEN_LIGHTING_NORMALS)
	const MaterialConstBuffer Material = Materials[MaterialIndex];
	const float4 BaseColor = GetLinearMaterialBaseColor(Material, MVOut.TexCoord);
	const float Metallic = saturate(max(Material.Metallicity.x, max(Material.Metallicity.y, Material.Metallicity.z)));
	const float Smoothness = saturate((0.65f - Material.MaterialRoughness) / 0.65f);
	const bool IsTransparent = Material.MaterialType == 15 || BaseColor.a < 0.995f;
	const float ReflectionWeight = Material.MaterialType == 20 && !IsTransparent
		? lerp(0.22f, 0.85f, Metallic) * Smoothness * Smoothness : 0.f;
	const float3 DiffuseAlbedo = saturate(BaseColor.rgb) * (1.f - saturate(Material.Metallicity));
	const float DiffuseWeight = dot(DiffuseAlbedo, float3(0.2126f, 0.7152f, 0.0722f));
	// Binary16 exactly stores integers up to 2048. AO only reads RGB.
	const uint PackedWeights = (uint(round(ReflectionWeight * 63.f)) << 5u) | uint(round(DiffuseWeight * 31.f));
	return float4(WorldNormal, IsTransparent ? -1.f : float(PackedWeights));
#else
	return float4(WorldNormal, 0.f);
#endif
}
