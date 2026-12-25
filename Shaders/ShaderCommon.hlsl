#ifndef SHADERCOMMON_HLSL
#define SHADERCOMMON_HLSL

#include "Light.hlsl"

SamplerState TextureSampler: register(s0);
SamplerState AnisotropicSampler : register(s1);
SamplerComparisonState ShadowSampler : register(s2);
SamplerState DepthSampler : register(s3);

Texture2DArray<float> SimpleShadowMap : register(t2);
Texture2D    SimpleSSAOMap : register(t3);
Texture2D    SimpleTexture2DMap[TEXTURE2D_MAP_NUM] : register(t4);
TextureCube  SimpleCubeMap: register(t0);//6
TextureCubeArray<float> SimpleShadowCubeMap : register(t1);

cbuffer ObjectConstBuffer : register(b0)//b0->b14
{
	float4x4 WorldMatrix;//世界矩阵
	float4x4 ObjectTextureTransform;
	float4x4 NormalTransformation;//法线矩阵 处理不等比缩放
	uint MaterialIndex;
	uint RR1;
	uint RR2;
	uint RR3;
};

cbuffer SkinnedConstBuffer : register(b1)//b0->b14
{
	float4x4 SkinnedBoneTransform[64];
};

cbuffer ViewportConstBuffer : register(b2)//b0->b14
{
	float4 ViewportPosition;
	float4x4 ViewProjectionMatrix;

	float4x4 TexViewProjectionMatrix;
};

cbuffer LightConstBuffer : register(b3)//b0->b14
{
	Light SceneLights[16];
};

cbuffer FogConstBuffer : register(b4)//b0->b14
{
	float3 FogColor;
	float FogStart;

	float FogRange;
	float FogHeight;
	float FogTransparentCoefficient;
	float xxx2;
};

struct MaterialConstBuffer
{
	int MaterialType;
	float MaterialRoughness;
	int BaseColorIndex;
	int NormalIndex;

	int SpecularIndex;
	float Param0;//自定义
	float Param1;//自定义
	float Param2;//自定义

	float4 BaseColor;

	float3 SpecularColor;
	float Refraction;

	float3 FresnelF0;
	float Transparency;
	float4x4 TransformInformation;

	float3 Metallicity;
	int BaseColorNeedsSrgbDecode;
};

StructuredBuffer<MaterialConstBuffer> Materials : register(t0, Space1);
#endif
