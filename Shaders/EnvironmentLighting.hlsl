#ifndef ENVIRONMENT_LIGHTING_HLSL
#define ENVIRONMENT_LIGHTING_HLSL

TextureCube<float4> EnvironmentIrradiance : register(t0, space2);
TextureCube<float4> EnvironmentSpecular : register(t1, space2);
Texture2D<float2> EnvironmentBRDF : register(t2, space2);

#if defined(LOCAL_REFLECTION_PROBES)
TextureCube<float4> LocalReflectionProbe0 : register(t4, space2);
TextureCube<float4> LocalReflectionProbe1 : register(t5, space2);
cbuffer LocalReflectionSettings : register(b3, space3)
{
	float4 LocalReflectionBounds[2];
};

float GetLocalProbeWeight(float3 WorldPosition, float4 Bounds)
{
	float Weight = Bounds.w > 0.f ? saturate(1.f - length(WorldPosition - Bounds.xyz) / Bounds.w) : 0.f;
	return Weight * Weight * (3.f - 2.f * Weight);
}

float3 BlendLocalReflections(float3 WorldPosition, float3 Reflection, float Roughness, float3 SkyRadiance)
{
	const float Weight0 = GetLocalProbeWeight(WorldPosition, LocalReflectionBounds[0]);
	const float Weight1 = GetLocalProbeWeight(WorldPosition, LocalReflectionBounds[1]);
	const float Sum = Weight0 + Weight1;
	[branch]
	if (Sum <= 0.f)
	{
		return SkyRadiance;
	}
	float3 Probes = 0.f;
	uint Width, Height, Mips;
	[branch]
	if (Weight0 > 0.f)
	{
		LocalReflectionProbe0.GetDimensions(0, Width, Height, Mips);
		Probes += Weight0 * LocalReflectionProbe0.SampleLevel(DepthSampler, Reflection, Roughness * (Mips - 1)).rgb;
	}
	[branch]
	if (Weight1 > 0.f)
	{
		LocalReflectionProbe1.GetDimensions(0, Width, Height, Mips);
		Probes += Weight1 * LocalReflectionProbe1.SampleLevel(DepthSampler, Reflection, Roughness * (Mips - 1)).rgb;
	}
	return SkyRadiance * (1.f - saturate(Sum)) + Probes / max(1.f, Sum);
}
#endif

cbuffer EnvironmentSettings : register(b0, space2)
{
	uint UsePrecomputedEnvironment;
};

float3 EvaluatePrecomputedEnvironment(float3 WorldPosition, float3 Normal, float3 ViewDirection, float3 BaseColor,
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
	float3 FilteredRadiance = EnvironmentSpecular.SampleLevel(
		DepthSampler, Reflection, Roughness * float(MipCount - 1u)).rgb;
#if defined(LOCAL_REFLECTION_PROBES)
	FilteredRadiance = BlendLocalReflections(WorldPosition, Reflection, Roughness, FilteredRadiance);
#endif

	EnvironmentBRDF.GetDimensions(Width, Height);
	const float2 HalfTexel = 0.5f / float2(Width, Height);
	const float2 LutUV = clamp(float2(NoV, Roughness), HalfTexel, 1.f - HalfTexel);
	const float2 Brdf = EnvironmentBRDF.SampleLevel(DepthSampler, LutUV, 0.f);
	const float3 Specular = FilteredRadiance * (F0 * Brdf.x + Brdf.y);
	return Diffuse * AmbientAccessibility + Specular * lerp(1.f, AmbientAccessibility, Roughness);
}

#endif
