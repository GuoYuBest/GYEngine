#ifndef MATERIAL_HLSL
#define MATERIAL_HLSL

#include "ShaderCommon.hlsl"
#include "ShaderFunctionLibrary.hlsl"

struct FMaterial
{
	//通用材质
	float4 BaseColor;
};

float3 FresnelSchlickMethod(float3 InF0,float3 InObjectPointNormal,float3 InDirection,int InPowM)
{
	return InF0 + (1.f - InF0) * pow(1.f - saturate(dot(InObjectPointNormal, InDirection)),InPowM);
}

float4 GetMaterialBaseColor(MaterialConstBuffer MatConstBuffer,float2 InTexCoord)
{
	float4 Color = MatConstBuffer.BaseColor;
	if (MatConstBuffer.BaseColorIndex != -1)
	{
		Color = SimpleTexture2DMap[MatConstBuffer.BaseColorIndex].Sample(TextureSampler, InTexCoord);
	}

	return Color;
}

float4 GetLinearMaterialBaseColor(MaterialConstBuffer Material, float2 TexCoord)
{
	float4 Color = GetMaterialBaseColor(Material, TexCoord);
	if (Material.BaseColorIndex >= 0 && Material.BaseColorNeedsSrgbDecode != 0)
	{
		// guoyu:只解码旧 DDS 底色的 RGB，法线、标注了 sRGB 的贴图和透明度保持各自的格式。
		const float3 LinearLow = Color.rgb / 12.92f;
		const float3 LinearHigh = pow((max(Color.rgb, 0.f) + 0.055f) / 1.055f, 2.4f);
		Color.rgb = lerp(LinearLow, LinearHigh, step(0.04045f, Color.rgb));
	}
	return Color;
}

float3 GetMaterialNormals(
	MaterialConstBuffer MatConstBuffer, 
	float2 InTexCoord,
	float3 InUnitWorldNormal,
	float3 InWorldTangent)
{
	float3 Normal = InUnitWorldNormal;
	if (MatConstBuffer.NormalIndex != -1)
	{
		float4 SampleNormal = SimpleTexture2DMap[MatConstBuffer.NormalIndex].Sample(AnisotropicSampler, InTexCoord);
	
		//[0,1]->[-1,1] => [0,1] * 2.f = [0,2] => [0-2]-1.f = [-1,1];
		float3 NormalsInTangentSpace = 2.0f * SampleNormal.rgb - 1.f;

		//拿到世界TBN
		float3x3 TBN = GetBuildTBNMatrix(InUnitWorldNormal, InWorldTangent);

		//把切线空间下的采样法线转为世界的法线
		Normal = mul(NormalsInTangentSpace, TBN);
	}

	return Normal;
}

float4 GetMaterialSpecular(MaterialConstBuffer MatConstBuffer, float2 InTexCoord)
{
	float4 Specular = float4(MatConstBuffer.SpecularColor, 1.f);
	if (MatConstBuffer.SpecularIndex != -1)
	{
		Specular = SimpleTexture2DMap[MatConstBuffer.SpecularIndex].Sample(TextureSampler, InTexCoord);
	}

	return Specular;
}

float3 GetReflect(float3 InUnitWorldNormal,float3 WorldPosition)
{
	float3 ViewDirection = normalize(ViewportPosition.xyz - WorldPosition);
	return reflect(-ViewDirection, InUnitWorldNormal);
}

float3 GetRefract(float3 InUnitWorldNormal, float3 WorldPosition,float InRefractiveValue)
{
	float3 ViewDirection = normalize(ViewportPosition.xyz - WorldPosition);
	return refract(-ViewDirection,InUnitWorldNormal,InRefractiveValue);
}

float3 GetReflectionSampleColor(float3 InUnitWorldNormal,float3 NewReflect)
{
	return SimpleCubeMap.Sample(AnisotropicSampler, NewReflect).rgb;
}

float GetSkyMaxMip()
{
#if CUBE_MAP_NUM > 0
	uint Width, Height, MipCount;
	SimpleCubeMap.GetDimensions(0, Width, Height, MipCount);
	return float(max(MipCount, 1u) - 1u);
#else
	return 0.f;
#endif
}

float3 SampleSkyDiffuse(float3 Normal, float MaxMip)
{
#if CUBE_MAP_NUM > 0
	// guoyu:用低分辨率天空和五个法线半球方向近似漫反射光照。
	const float3 Axis = abs(Normal.y) < 0.99f ? float3(0.f, 1.f, 0.f) : float3(1.f, 0.f, 0.f);
	const float3 Tangent = normalize(cross(Axis, Normal));
	const float3 Bitangent = cross(Normal, Tangent);
	const float Mip = max(MaxMip - 1.f, 0.f);
	const float3 Center = SimpleCubeMap.SampleLevel(AnisotropicSampler, Normal, Mip).rgb;
	const float3 Sides =
		SimpleCubeMap.SampleLevel(AnisotropicSampler, Normal + Tangent, Mip).rgb +
		SimpleCubeMap.SampleLevel(AnisotropicSampler, Normal - Tangent, Mip).rgb +
		SimpleCubeMap.SampleLevel(AnisotropicSampler, Normal + Bitangent, Mip).rgb +
		SimpleCubeMap.SampleLevel(AnisotropicSampler, Normal - Bitangent, Mip).rgb;
	return Center * 0.25f + Sides * 0.1875f;
#else
	return 0.f;
#endif
}

float3 SampleSkySpecular(float3 Reflection, float Roughness, float MaxMip)
{
#if CUBE_MAP_NUM > 0
	// guoyu:复用天空 DDS 的普通 mip 近似高粗糙度反射，粗糙表面取更模糊的一层。
	return SimpleCubeMap.SampleLevel(AnisotropicSampler, Reflection, Roughness * MaxMip).rgb;
#else
	return 0.f;
#endif
}

float GetShininess(MaterialConstBuffer MatConstBuffer)
{
	return 1.f - MatConstBuffer.MaterialRoughness;
}

float3 FresnelSchlickFactor(MaterialConstBuffer MatConstBuffer, float3 InUnitWorldNormal, float3 InReflect)
{
	return FresnelSchlickMethod(MatConstBuffer.FresnelF0, InUnitWorldNormal, InReflect,5);
}

float3 FresnelSchlickRoughness(float NV, float3 F0, float Roughness)
{
	return F0 + (max(float3(1.0 - Roughness, 1.0 - Roughness, 1.0 - Roughness), F0) - F0) * pow(1.0 - NV, 5.0);
}
//获取反射的颜色
float3 GetReflectionColor(MaterialConstBuffer MatConstBuffer, float3 InUnitWorldNormal, float3 WorldPosition)
{
	float3 NewReflect = GetReflect(InUnitWorldNormal, WorldPosition);
	float3 SampleReflectionColor = GetReflectionSampleColor(InUnitWorldNormal, NewReflect);
	float Shininess = GetShininess(MatConstBuffer);
	float3 FresnelFactor = FresnelSchlickFactor(MatConstBuffer, InUnitWorldNormal, NewReflect);

	return SampleReflectionColor * FresnelFactor * Shininess;
}

//获取折射的颜色 
float3 GetRefractColor(MaterialConstBuffer MatConstBuffer, float3 InUnitWorldNormal, float3 WorldPosition)
{
	float3 NewRefract = GetRefract(InUnitWorldNormal, WorldPosition, MatConstBuffer.Refraction);
	float3 SampleReflectionColor = GetReflectionSampleColor(InUnitWorldNormal,NewRefract);
	float Shininess = GetShininess(MatConstBuffer);
	float3 FresnelFactor = FresnelSchlickFactor(MatConstBuffer, InUnitWorldNormal, NewRefract);

	return SampleReflectionColor * FresnelFactor * Shininess;
}
#endif
