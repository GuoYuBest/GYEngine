#ifndef ENVIRONMENT_LIGHTING_HLSL
#define ENVIRONMENT_LIGHTING_HLSL

TextureCube<float4> EnvironmentIrradiance : register(t0, space2);
TextureCube<float4> EnvironmentSpecular : register(t1, space2);
Texture2D<float2> EnvironmentBRDF : register(t2, space2);

cbuffer EnvironmentSettings : register(b0, space2)
{
	uint UsePrecomputedEnvironment;
};

float3 EvaluatePrecomputedEnvironment(float3 Normal, float3 ViewDirection, float3 BaseColor,
	float3 Metallic, float Roughness, float3 F0, float AmbientAccessibility)
{
	const float NoV = saturate(dot(Normal, ViewDirection));
	const float3 Fresnel = FresnelSchlickRoughness(NoV, F0, Roughness);
	// The irradiance cube stores the cosine integral divided by pi.
	const float3 Irradiance = EnvironmentIrradiance.SampleLevel(DepthSampler, Normal, 0.f).rgb;
	const float3 Diffuse = Irradiance * BaseColor * (1.f - Metallic) * (1.f - Fresnel);

	uint Width, Height, MipCount;
	EnvironmentSpecular.GetDimensions(0, Width, Height, MipCount);
	const float3 Reflection = reflect(-ViewDirection, Normal);
	const float3 FilteredRadiance = EnvironmentSpecular.SampleLevel(
		DepthSampler, Reflection, Roughness * float(MipCount - 1u)).rgb;

	EnvironmentBRDF.GetDimensions(Width, Height);
	const float2 HalfTexel = 0.5f / float2(Width, Height);
	const float2 LutUV = clamp(float2(NoV, Roughness), HalfTexel, 1.f - HalfTexel);
	const float2 Brdf = EnvironmentBRDF.SampleLevel(DepthSampler, LutUV, 0.f);
	const float3 Specular = FilteredRadiance * (F0 * Brdf.x + Brdf.y);
	return Diffuse * AmbientAccessibility + Specular * lerp(1.f, AmbientAccessibility, Roughness);
}

#endif
