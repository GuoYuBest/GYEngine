#ifndef EXTENDED_MATERIAL_LIGHTING_HLSL
#define EXTENDED_MATERIAL_LIGHTING_HLSL

#include "PBR.hlsl"

static const int KajiyaKayMaterial = 10;
static const int SubsurfaceSkinMaterial = 21;
static const int RectLightType = 3;

float3 EvaluateSkinDirect(float3 N, float3 V, float3 L, float3 BaseColor,
	float Roughness, float3 F0, float Thickness)
{
	const float SignedNoL = dot(N, L);
	const float NoL = saturate(SignedNoL);
	const float3 HalfVector = SafeNormalize(V + L, N);
	const float3 Fresnel = GetPBRFresnel(F0, dot(V, HalfVector));
	const float3 DiffuseScale = (1.f - Fresnel) * BaseColor * 0.318309886f;
	const float3 Reflection = EvaluatePBRDirectLight(N, V, L, BaseColor, 0.f, Roughness, F0);

	// Longer red travel spreads the local diffuse response across the terminator.
	const float3 Wrap = float3(0.54f, 0.26f, 0.14f);
	const float3 Wrapped = saturate((SignedNoL + Wrap) / (1.f + Wrap));
	const float3 Diffusion = Wrapped * Wrapped * (1.f + 0.45f * Wrap);
	const float OpticalThickness = Thickness > 0.f ? clamp(Thickness, 0.03f, 5.f) : 0.45f;
	const float3 Transmission = exp(-OpticalThickness * float3(1.2f, 3.6f, 6.3f)) *
		saturate(-SignedNoL) * pow(saturate(dot(V, -L)), 3.f) * 0.4f;
	return max(Reflection - DiffuseScale * NoL, 0.f) + DiffuseScale * (Diffusion + Transmission);
}

float KajiyaKayLobe(float3 Tangent, float3 HalfVector, float Exponent)
{
	const float TangentProjection = dot(Tangent, HalfVector);
	return pow(saturate(1.f - TangentProjection * TangentProjection), 0.5f * Exponent);
}

float3 EvaluateHairDirect(float3 N, float3 V, float3 L, float3 Tangent, float3 BaseColor, float Roughness)
{
	const float3 ReferenceAxis = abs(N.y) < 0.99f ? float3(0.f, 1.f, 0.f) : float3(1.f, 0.f, 0.f);
	const float3 StableTangent = SafeNormalize(Tangent - N * dot(N, Tangent), normalize(cross(ReferenceAxis, N)));
	const float3 HalfVector = SafeNormalize(L + V, N);
	const float LongitudinalExponent = lerp(96.f, 9.f, Roughness);
	const float3 PrimaryTangent = normalize(StableTangent + 0.10f * N);
	const float3 SecondaryTangent = normalize(StableTangent - 0.19f * N);
	const float LightProjection = dot(StableTangent, L);
	const float CylindricalDiffuse = sqrt(saturate(1.f - LightProjection * LightProjection));
	const float SpecularPrimary = KajiyaKayLobe(PrimaryTangent, HalfVector, LongitudinalExponent);
	const float SpecularSecondary = KajiyaKayLobe(SecondaryTangent, HalfVector, LongitudinalExponent * 0.55f);
	const float SurfaceFacing = saturate(0.25f + 0.75f * dot(N, L));
	return SurfaceFacing * CylindricalDiffuse *
		(BaseColor * 0.23f + SpecularPrimary * 0.18f + SpecularSecondary * sqrt(BaseColor) * 0.22f);
}

float3 EvaluateExtendedSurfaceDirect(int MaterialType, float3 N, float3 V, float3 L,
	float3 Tangent, float3 BaseColor, float3 Metallic, float Roughness, float3 F0, float Thickness)
{
	float3 Result = 0.f;
	[branch]
	if (MaterialType == SubsurfaceSkinMaterial)
	{
		Result = EvaluateSkinDirect(N, V, L, BaseColor, Roughness, F0, Thickness);
	}
	else if (MaterialType == KajiyaKayMaterial)
	{
		Result = EvaluateHairDirect(N, V, L, Tangent, BaseColor, Roughness);
	}
	else
	{
		Result = EvaluatePBRDirectLight(N, V, L, BaseColor, Metallic, Roughness, F0);
	}
	return Result;
}

float3 EvaluateRectLight(Light SceneLight, float3 WorldPosition, int MaterialType, float3 Normal, float3 ViewDirection,
	float3 Tangent, float3 BaseColor, float3 Metallic, float Roughness, float3 F0, float Thickness)
{
	const float3 EmitterNormal = SafeNormalize(SceneLight.LightDirection, float3(0.f, 0.f, 1.f));
	const float3 FromEmitter = WorldPosition - SceneLight.Position;
	const float Range = max(SceneLight.EndAttenuation, 0.01f);
	float3 Integral = 0.f;
	[branch]
	if (dot(FromEmitter, EmitterNormal) > 0.f && dot(FromEmitter, FromEmitter) < Range * Range)
	{
		const float3 UpReference = abs(EmitterNormal.y) < 0.99f ? float3(0.f, 1.f, 0.f) : float3(0.f, 0.f, 1.f);
		const float3 ReferenceRight = normalize(cross(UpReference, EmitterNormal));
		const float3 ReferenceUp = cross(EmitterNormal, ReferenceRight);
		float SinRoll, CosRoll;
		sincos(SceneLight.xx2, SinRoll, CosRoll);
		const float3 Right = ReferenceRight * CosRoll + ReferenceUp * SinRoll;
		const float3 Up = ReferenceUp * CosRoll - ReferenceRight * SinRoll;
		const float2 HalfSize = max(float2(SceneLight.ConicalInnerCorner, SceneLight.ConicalOuterCorner), 0.f);
		const float PatchArea = HalfSize.x * HalfSize.y;
		const float InvRangeSquared = rcp(Range * Range);
		[loop]
		for (uint SampleIndex = 0; SampleIndex < 4; ++SampleIndex)
		{
			// Two-point Gauss quadrature on each axis integrates a finite one-sided emitter.
			const float2 Offset = (float2(SampleIndex & 1u, SampleIndex >> 1u) * 2.f - 1.f) * HalfSize * 0.577350269f;
			const float3 ToEmitter = Right * Offset.x + Up * Offset.y - FromEmitter;
			const float DistanceSquared = max(dot(ToEmitter, ToEmitter), 1.e-6f);
			const float3 L = ToEmitter * rsqrt(DistanceSquared);
			const float EmitterCosine = saturate(dot(-L, EmitterNormal));
			const float RangeWeight = saturate(1.f - DistanceSquared * InvRangeSquared);
			const float SolidAngleWeight = EmitterCosine * PatchArea * RangeWeight * RangeWeight /
				max(DistanceSquared, max(PatchArea * 0.25f, 0.015625f));
			Integral += EvaluateExtendedSurfaceDirect(MaterialType, Normal, ViewDirection, L,
				Tangent, BaseColor, Metallic, Roughness, F0, Thickness) * SolidAngleWeight;
		}
	}
	return max(SceneLight.LightIntensity, 0.f) * Integral;
}

#endif
