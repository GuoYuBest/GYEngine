#ifndef VOLUMETRIC_LIGHTING_HLSL
#define VOLUMETRIC_LIGHTING_HLSL

#include "ShadowFunction.hlsl"

cbuffer VolumetricLightingSettings : register(b2, space3)
{
	uint UseVolumetricLighting;
	uint VolumetricDirectionalIndex;
	uint VolumetricPointIndex;
};

float SampleVolumeDirectionalShadow(Light Source, float3 Position)
{
	float Visibility = 1.f;
	if (Source.ShadowIndex >= 0)
	{
		const float4 WorldPoint = float4(Position, 1.f);
		int Slice = Source.ShadowIndex;
		float4x4 Transform = Source.ShadowTransform;
		bool InShadowRange = true;
#if defined(ADVANCED_SHADOWS)
		if (((uint)Source.xx2 & 1u) != 0u)
		{
			const float ViewDepth = dot(WorldPoint, ShadowCameraDepth);
			const int First = Slice;
			InShadowRange = ViewDepth < CascadeViews[First + 2].Transition.x;
			Slice += ViewDepth > CascadeViews[First].Transition.x ? 1 : 0;
			Slice += ViewDepth > CascadeViews[First + 1].Transition.x ? 1 : 0;
			Transform = CascadeViews[Slice].Transform;
		}
#endif
		if (InShadowRange)
		{
			const float4 Clip = mul(WorldPoint, Transform);
			if (Clip.w > 1.e-6f)
			{
				const float3 Projected = Clip.xyz / Clip.w;
				if (all(Projected >= 0.f) && all(Projected <= 1.f))
				{
					// Volume samples have no receiver plane for surface PCF or PCSS.
					Visibility = SimpleShadowMap.SampleCmpLevelZero(ShadowSampler,
						float3(Projected.xy, Slice), Projected.z - 0.00002f);
				}
			}
		}
	}
	return Visibility;
}

float EvaluateVolumePhase(float Cosine)
{
	const float Anisotropy = 0.44f;
	const float PhaseBase = 1.f + Anisotropy * Anisotropy -
		2.f * Anisotropy * clamp(Cosine, -1.f, 1.f);
	return 0.0795774715f * (1.f - Anisotropy * Anisotropy) / (PhaseBase * sqrt(PhaseBase));
}

float3 EvaluateVolumePoint(Light Source, float3 Position, float3 RayDirection)
{
	const float3 ToLight = Source.Position - Position;
	const float DistanceSquared = dot(ToLight, ToLight);
	float3 Incident = 0.f;
	if (DistanceSquared < Source.EndAttenuation * Source.EndAttenuation)
	{
		const float Distance = sqrt(DistanceSquared);
		const float3 L = Distance > 1.e-4f ? ToLight / max(Distance, 1.e-4f) : RayDirection;
		float Visibility = 1.f;
		if (Source.ShadowIndex >= 0 && Distance > 1.e-4f)
		{
			const float SampleDepth = SimpleShadowCubeMap.SampleLevel(
				TextureSampler, float4(-ToLight, Source.ShadowIndex), 0.f);
			const float Bias = max(0.02f, 0.002f * Distance);
			Visibility = step((Distance - Bias) / Source.EndAttenuation, SampleDepth);
		}
		// The renderer selects a point light, so the shared radiance function can omit the spot branch.
		Source.LightType = 1;
		Incident = ComputeLightRadiance(Source, DistanceSquared, L) *
			(Visibility * EvaluateVolumePhase(dot(L, RayDirection)));
	}
	return Incident;
}

float3 IntegrateVolumetricSegment(float3 SurfaceColor, float3 WorldPosition)
{
	const float3 Origin = ViewportPosition.xyz;
	const float3 Ray = WorldPosition - Origin;
	const float RayLength = length(Ray);
	const float3 RayDirection = SafeNormalize(Ray, float3(0.f, 0.f, 1.f));
	const float Distance = min(RayLength, 35.f);
	const float Extinction = 0.058f;
	const float ScatterAlbedo = 0.88f;
	const uint StepCount = 4u;
	const float StepLength = Distance / StepCount;
	const float StepTransmittance = exp(-Extinction * StepLength);
	float Transmittance = 1.f;
	float3 Scatter = 0.f;

	const bool HasDirectional = VolumetricDirectionalIndex < 16u;
	const bool HasPoint = VolumetricPointIndex < 16u;
	Light DirectionalSource = (Light)0;
	Light PointSource = (Light)0;
	float3 DirectionalIncident = 0.f;
	[branch]
	if (HasDirectional)
	{
		DirectionalSource = SceneLights[VolumetricDirectionalIndex];
		const float3 ToLight = SafeNormalize(-DirectionalSource.LightDirection, RayDirection);
		DirectionalIncident = max(DirectionalSource.LightIntensity, 0.f) *
			EvaluateVolumePhase(dot(ToLight, RayDirection));
	}
	[branch]
	if (HasPoint)
	{
		PointSource = SceneLights[VolumetricPointIndex];
	}

	[loop]
	for (uint Step = 0u; Step < StepCount; ++Step)
	{
		const float3 Position = Origin + RayDirection * ((Step + 0.5f) * StepLength);
		float3 Incident = 0.f;
		[branch]
		if (HasDirectional)
		{
			Incident += DirectionalIncident * SampleVolumeDirectionalShadow(DirectionalSource, Position);
		}
		[branch]
		if (HasPoint)
		{
			Incident += EvaluateVolumePoint(PointSource, Position, RayDirection);
		}
		Scatter += Transmittance * (1.f - StepTransmittance) * ScatterAlbedo * Incident;
		Transmittance *= StepTransmittance;
	}
	return SurfaceColor * Transmittance + Scatter;
}

float3 IntegrateVolumetricLighting(float3 SurfaceColor, float3 WorldPosition)
{
	float3 Result = SurfaceColor;
	[branch]
	if (UseVolumetricLighting != 0u)
	{
		Result = IntegrateVolumetricSegment(SurfaceColor, WorldPosition);
	}
	return Result;
}

#endif
