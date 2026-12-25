#ifndef LIGHT_HLSL
#define LIGHT_HLSL

struct Light
{
	float3 LightIntensity;
	float StartAttenuation;

	float3 LightDirection;
	float EndAttenuation;

	float3 Position;
	int LightType;

	float ConicalInnerCorner;
	float ConicalOuterCorner;
	int ShadowIndex;
	float xx2;

	float4x4 ShadowTransform;
};

float3 SafeNormalize(float3 Direction, float3 Fallback)
{
	const float LengthSquared = dot(Direction, Direction);
	return LengthSquared > 1.e-8f ? Direction * rsqrt(max(LengthSquared, 1.e-8f)) : Fallback;
}

// guoyu:返回从表面指向灯源的向量，聚光锥检测则用相反方向。
float3 GetLightDirection(Light SceneLight, float3 WorldPosition)
{
	return SceneLight.LightType == 0 ? -SceneLight.LightDirection : SceneLight.Position - WorldPosition;
}

float3 ComputeLightRadiance(Light SceneLight, float DistanceSquared, float3 SurfaceToLight)
{
	float3 Radiance = max(SceneLight.LightIntensity, 0.f);
	if (SceneLight.LightType != 0)
	{
		const float End = max(SceneLight.EndAttenuation, 0.f);
		const float Distance = sqrt(DistanceSquared);
		// guoyu:起始距离以内保持原强度，之后按距离平方衰减，并在灯光边界平滑归零。
		const float Start = clamp(SceneLight.StartAttenuation, 0.f, End);
		const float ReferenceDistance = max(Start, 1.f);
		const float Range = saturate((End - Distance) / max(End - Start, 1.e-4f));
		float Attenuation = Range * Range * (3.f - 2.f * Range) *
			(ReferenceDistance * ReferenceDistance / max(DistanceSquared, ReferenceDistance * ReferenceDistance));

		if (SceneLight.LightType == 2)
		{
			const float3 SpotDirection = SafeNormalize(SceneLight.LightDirection, 0.f);
			const float CosInner = cos(clamp(SceneLight.ConicalInnerCorner, 0.f, 1.5707f));
			const float CosOuter = cos(clamp(SceneLight.ConicalOuterCorner, 0.f, 1.5707f));
			const float Cosine = dot(-SurfaceToLight, SpotDirection);
			const float Cone = CosInner > CosOuter
				? saturate((Cosine - CosOuter) / max(CosInner - CosOuter, 1.e-5f))
				: step(CosOuter, Cosine);
			Attenuation *= Cone * Cone * (3.f - 2.f * Cone);
		}

		Radiance *= Attenuation;
	}

	return Radiance;
}

#endif
