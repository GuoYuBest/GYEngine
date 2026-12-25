#ifndef PBR_HLSL
#define PBR_HLSL

#include "Light.hlsl"

float3 GetPBRFresnel(float3 F0, float VoH)
{
	return F0 + (1.f - F0) * pow(1.f - saturate(VoH), 5.f);
}

float3 EvaluatePBRDirectLight(
	float3 Normal, float3 ViewDirection, float3 LightDirection,
	float3 BaseColor, float3 Metallic, float Roughness, float3 F0)
{
	const float NoL = saturate(dot(Normal, LightDirection));
	const float NoV = saturate(dot(Normal, ViewDirection));
	float3 DirectLighting = 0.f;
	if (NoL > 0.f && NoV > 0.f)
	{
		const float3 HalfDirection = SafeNormalize(ViewDirection + LightDirection, Normal);
		const float NoH = saturate(dot(Normal, HalfDirection));
		const float VoH = saturate(dot(ViewDirection, HalfDirection));
		const float Alpha = Roughness * Roughness;
		const float AlphaSquared = Alpha * Alpha;
		const float DDenominator = (1.f - NoH * NoH) + NoH * NoH * AlphaSquared;
		const float Distribution = AlphaSquared / max(3.14159265f * DDenominator * DDenominator, 1.e-8f);

		// guoyu:相关 Smith 可见性包含几何项和分母，避免掠射角出现除零。
		const float ViewVisibility = NoL * sqrt(NoV * NoV * (1.f - AlphaSquared) + AlphaSquared);
		const float LightVisibility = NoV * sqrt(NoL * NoL * (1.f - AlphaSquared) + AlphaSquared);
		const float Visibility = 0.5f / max(ViewVisibility + LightVisibility, 1.e-5f);
		const float3 Fresnel = GetPBRFresnel(F0, VoH);
		const float3 Diffuse = (1.f - Fresnel) * (1.f - Metallic) * BaseColor * 0.318309886f;
		DirectLighting = (Diffuse + Distribution * Visibility * Fresnel) * NoL;
	}
	return DirectLighting;
}

#endif
