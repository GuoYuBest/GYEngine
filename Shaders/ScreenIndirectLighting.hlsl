#ifndef SCREEN_INDIRECT_LIGHTING_HLSL
#define SCREEN_INDIRECT_LIGHTING_HLSL

// Two rings of taps gather visible diffuse transport from the current scene.
static const float2 IndirectDirections[8] = {
	float2(1, 0), float2(0, 1), float2(-1, 0), float2(0, -1),
	float2(.7071, .7071), float2(-.7071, .7071), float2(-.7071, -.7071), float2(.7071, -.7071)
};

float3 EvaluateScreenIndirectLighting(int2 Pixel, float2 UV, float Depth, float3 ViewPosition, float3 ViewNormal)
{
	uint Width, Height;
	ScreenDepth.GetDimensions(Width, Height);
	const int2 Dimensions = int2(Width, Height);
	const float2 PixelSize = rcp(float2(Dimensions));
	const float Radius = clamp(Height * .9f / max(ViewPosition.z, 1.f), 6.f, 100.f);
	float3 Incoming = 0.f;
	[unroll]
	for (int Tap = 0; Tap < 8; ++Tap)
	{
		const float Scale = Tap < 4 ? .45f : 1.f;
		const int2 SourcePixel = Pixel + int2(round(IndirectDirections[Tap] * (Radius * Scale)));
		if (any(SourcePixel < 0) || any(SourcePixel >= Dimensions))
		{
			continue;
		}
		const float SourceDepth = ScreenDepth.Load(int3(SourcePixel, 0));
		const float4 Source = ScreenNormals.Load(int3(SourcePixel, 0));
		if (!(SourceDepth < 1.f) || !IsScreenLightingSurface(Source))
		{
			continue;
		}
		const float2 SourceUV = (SourcePixel + .5f) * PixelSize;
		const float3 SourcePosition = ReconstructScreenPosition(SourceUV, SourceDepth);
		const float3 Delta = SourcePosition - ViewPosition;
		const float DistanceSquared = dot(Delta, Delta);
		const float3 Direction = Delta * rsqrt(max(DistanceSquared, .01f));
		const float3 SourceNormal = normalize(mul(float4(Source.xyz, 0.f), ReflectionView).xyz);
		const float ProjectedArea = saturate(dot(ViewNormal, Direction)) * saturate(dot(SourceNormal, -Direction));
		if (ProjectedArea <= .001f || DistanceSquared > 6.25f)
		{
			continue;
		}

		// Reject a tap if a nearer visible surface intersects the segment.
		const float3 Midpoint = (SourcePosition + ViewPosition) * .5f;
		const float4 MidClip = mul(float4(Midpoint, 1.f), ReflectionProjection);
		const float2 MidUV = MidClip.xy / MidClip.w * float2(.5f, -.5f) + .5f;
		const int2 MidPixel = clamp(int2(MidUV * Dimensions), int2(0, 0), Dimensions - 1);
		const float MidDepth = ScreenDepth.Load(int3(MidPixel, 0));
		const float3 MidSurface = ReconstructScreenPosition((MidPixel + .5f) * PixelSize, MidDepth);
		if (MidDepth < 1.f && MidSurface.z + .18f < Midpoint.z)
		{
			continue;
		}

		const float Falloff = saturate(1.f - DistanceSquared / 6.25f);
		Incoming += min(SceneColor.Load(int3(SourcePixel, 0)).rgb, 4.f) *
			(ProjectedArea * Falloff * Falloff * .10f / (1.f + DistanceSquared));
	}
	return min(Incoming, .2f);
}

#endif
