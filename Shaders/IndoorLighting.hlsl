#ifndef INDOOR_LIGHTING_HLSL
#define INDOOR_LIGHTING_HLSL

Texture3D<float4> IndoorBounceVolume : register(t3, space2);
cbuffer IndoorLightingSettings : register(b0, space3)
{
	uint UseIndoorBounce;
#if defined(INDOOR_BAKE_BOUNDS)
	float3 IndoorBounceMin;
	float3 IndoorBounceMax;
#endif
};

float3 SampleIndoorBounceLobe(float3 Texel, uint Lobe)
{
	// Texel coordinates are centered within each lobe so filtering never mixes neighboring slabs.
	const float3 UVW = (Texel + float3(0.5f, 0.5f, 0.5f + 28 * Lobe)) / float3(28.f, 16.f, 168.f);
	return IndoorBounceVolume.SampleLevel(DepthSampler, UVW, 0.f).rgb;
}

float3 SampleIndoorBounce(float3 WorldPosition, float3 Normal)
{
#if defined(INDOOR_BAKE_BOUNDS)
	const float3 BoundsMin = IndoorBounceMin;
	const float3 BoundsMax = IndoorBounceMax;
#else
	const float3 BoundsMin = float3(-6.1f, 0.f, -3.6f);
	const float3 BoundsMax = float3(6.5f, 6.5f, 8.4f);
#endif
	const float BoundaryEpsilon = 0.001f;
	float3 Bounce = 0.f;
	[branch]
	if (all(WorldPosition >= BoundsMin - BoundaryEpsilon) && all(WorldPosition <= BoundsMax + BoundaryEpsilon))
	{
		// Fade out at the open ends, with full weight at the floor and the two enclosing walls.
		const float3 OpenDistances = float3(BoundsMax.x - WorldPosition.x,
			BoundsMax.y - WorldPosition.y, WorldPosition.z - BoundsMin.z);
		const float3 AxisFade = saturate(OpenDistances / 0.75f);
		const float Fade = AxisFade.x * AxisFade.y * AxisFade.z;
		const float3 Texel = saturate((WorldPosition - BoundsMin) / (BoundsMax - BoundsMin)) *
			float3(27.f, 15.f, 27.f);
		const float3 Weights = Normal * Normal;
		Bounce = Fade * (
			Weights.x * SampleIndoorBounceLobe(Texel, Normal.x >= 0.f ? 0u : 1u) +
			Weights.y * SampleIndoorBounceLobe(Texel, Normal.y >= 0.f ? 2u : 3u) +
			Weights.z * SampleIndoorBounceLobe(Texel, Normal.z >= 0.f ? 4u : 5u));
	}
	return Bounce;
}

#endif
