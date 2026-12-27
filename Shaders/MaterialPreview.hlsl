#include "PBR.hlsl"

cbuffer PreviewCamera : register(b0)
{
	row_major float4x4 ViewProjection;
};

cbuffer PreviewMaterial : register(b1)
{
	float3 CameraPosition;
	float Roughness;
	float3 BaseColor;
	float Metallic;
	uint HasBaseColorTexture;
	uint HasNormalTexture;
	uint BaseColorNeedsSrgbDecode;
	uint Padding;
};

Texture2D BaseColorTexture : register(t0);
Texture2D NormalTexture : register(t1);
SamplerState MaterialSampler : register(s0);

struct FPreviewVertex
{
	float3 Position : POSITION;
	float3 Normal : NORMAL;
	float3 Tangent : TANGENT;
	float2 TexCoord : TEXCOORD;
};

struct FPreviewPixel
{
	float4 Position : SV_Position;
	float3 WorldPosition : TEXCOORD0;
	float3 Normal : TEXCOORD1;
	float3 Tangent : TEXCOORD2;
	float2 TexCoord : TEXCOORD3;
};

FPreviewPixel VertexShaderMain(FPreviewVertex Input)
{
	FPreviewPixel Output;
	Output.Position = mul(float4(Input.Position, 1.f), ViewProjection);
	Output.WorldPosition = Input.Position;
	Output.Normal = Input.Normal;
	Output.Tangent = Input.Tangent;
	Output.TexCoord = Input.TexCoord;
	return Output;
}

float3 DecodeSRGB(float3 Color)
{
	const float3 LinearLow = Color / 12.92f;
	const float3 LinearHigh = pow((max(Color, 0.f) + 0.055f) / 1.055f, 2.4f);
	return lerp(LinearLow, LinearHigh, step(0.04045f, Color));
}

float3 EncodeSRGB(float3 Color)
{
	const float3 DisplayLow = 12.92f * Color;
	const float3 DisplayHigh = 1.055f * pow(Color, 1.f / 2.4f) - 0.055f;
	return lerp(DisplayLow, DisplayHigh, step(0.0031308f, Color));
}

float4 PixelShaderMain(FPreviewPixel Input) : SV_Target
{
	float3 SurfaceColor = BaseColor;
	if (HasBaseColorTexture != 0)
	{
		SurfaceColor = BaseColorTexture.Sample(MaterialSampler, Input.TexCoord).rgb;
		if (BaseColorNeedsSrgbDecode != 0)
		{
			SurfaceColor = DecodeSRGB(SurfaceColor);
		}
	}

	float3 Normal = normalize(Input.Normal);
	if (HasNormalTexture != 0)
	{
		const float3 Tangent = normalize(Input.Tangent - Normal * dot(Normal, Input.Tangent));
		const float3 Bitangent = cross(Normal, Tangent);
		const float3 TangentNormal = NormalTexture.Sample(MaterialSampler, Input.TexCoord).rgb * 2.f - 1.f;
		Normal = SafeNormalize(mul(TangentNormal, float3x3(Tangent, Bitangent, Normal)), Normal);
	}

	const float3 ViewDirection = SafeNormalize(CameraPosition - Input.WorldPosition, Normal);
	const float SurfaceRoughness = clamp(Roughness, 0.045f, 1.f);
	const float SurfaceMetallic = saturate(Metallic);
	const float3 F0 = lerp(0.04f, SurfaceColor, SurfaceMetallic);
	const float3 KeyDirection = normalize(float3(-0.55f, 0.72f, -0.62f));
	const float3 FillDirection = normalize(float3(0.65f, 0.25f, 0.62f));
	float3 Radiance = EvaluatePBRDirectLight(Normal, ViewDirection, KeyDirection,
		SurfaceColor, SurfaceMetallic, SurfaceRoughness, F0) * 2.8f;
	Radiance += EvaluatePBRDirectLight(Normal, ViewDirection, FillDirection,
		SurfaceColor, SurfaceMetallic, SurfaceRoughness, F0) * float3(0.73f, 0.87f, 1.16f);

	// A broad studio reflection keeps metallic surfaces readable without a scene cubemap.
	const float3 Reflection = reflect(-ViewDirection, Normal);
	const float ReflectionWidth = lerp(38.f, 3.f, SurfaceRoughness);
	const float ReflectionAmount = pow(saturate(dot(Reflection, KeyDirection)), ReflectionWidth)
		+ 0.35f * pow(saturate(dot(Reflection, FillDirection)), ReflectionWidth);
	Radiance += GetPBRFresnel(F0, dot(Normal, ViewDirection)) * (0.08f + 0.55f * ReflectionAmount);
	Radiance += SurfaceColor * (1.f - SurfaceMetallic) * (0.12f + 0.12f * saturate(Normal.y));
	Radiance = max(Radiance, 0.f);
	return float4(EncodeSRGB(Radiance / (1.f + Radiance)), 1.f);
}
