#ifndef SHADOWFUNCTION_HLSL
#define SHADOWFUNCTION_HLSL

#include "ShaderCommon.hlsl"

float2 GetDirectionalShadowDepthGradient(float4x4 ShadowTransform, float3 ReceiverNormal)
{
	// The orthographic shadow transform has three orthogonal, scaled axes.
	// Convert the receiver normal to shadow texture space to get depth change per UV unit.
	const float3x3 ShadowAxes = transpose((float3x3)ShadowTransform);
	const float3 DepthAxis = ShadowAxes[2];
	const float DepthNormal = dot(ReceiverNormal, DepthAxis);
	const float DepthScaleSquared = dot(DepthAxis, DepthAxis);
	float2 Gradient = 0.f;
	if (DepthNormal * DepthNormal > 0.01f * DepthScaleSquared * dot(ReceiverNormal, ReceiverNormal))
	{
		const float3 UAxis = ShadowAxes[0];
		const float3 VAxis = ShadowAxes[1];
		const float InverseDepthNormal = sign(DepthNormal) / max(abs(DepthNormal), 1.e-10f);
		Gradient = (-DepthScaleSquared * InverseDepthNormal) * float2(
			dot(ReceiverNormal, UAxis) / max(dot(UAxis, UAxis), 1.e-16f),
			dot(ReceiverNormal, VAxis) / max(dot(VAxis, VAxis), 1.e-16f));
	}
	return Gradient;
}

#if defined(ADVANCED_SHADOWS)
struct CascadeShadowView
{
	float4x4 Transform;
	float4 Transition;
};

cbuffer AdvancedShadowBuffer : register(b1, space3)
{
	float4 ShadowCameraDepth;
	CascadeShadowView CascadeViews[6];
};

static const float PlanarMaxRadius = 8.f;
static const float PlanarFilterPadding = 0.75f;
// Allow an extra pair for a footprint whose left edge crosses the pairing grid.
static const int PlanarMaxFilterPairs = (int)(PlanarMaxRadius + PlanarFilterPadding) + 2;

float GetPlanarPenumbra(Light L, float4x4 ShadowTransform, int Slice,
	float3 Receiver, float2 Gradient, float2 Texel)
{
	const float2 MinUV = Texel * 0.5f;
	const float SearchStep = 4.5f;
	const bool IsDirectional = L.LightType == 0;
	const float3x3 Axes = transpose((float3x3)ShadowTransform);
	const float DepthPerUnit = length(Axes[2]);
	const float BlockerFadeDepth = IsDirectional ? max(0.08f * DepthPerUnit, 1.e-6f) : 0.0005f;
	float BlockerDepthSum = 0.f;
	float BlockerWeightSum = 0.f;
	[loop]
	for (int Row = -2; Row <= 2; ++Row)
	{
		[loop]
		for (int Column = -2; Column <= 2; ++Column)
		{
			// Search beyond the largest filter footprint so its outer edge can fade out.
			const float2 Offset = float2(Column, Row);
			const float2 UV = clamp(Receiver.xy + Offset * Texel * SearchStep, MinUV, 1.f - MinUV);
			const float Blocker = SimpleShadowMap.SampleLevel(TextureSampler, float3(UV, Slice), 0.f) -
				dot(Gradient, UV - Receiver.xy);
			const float Weight = saturate((Receiver.z - Blocker) / BlockerFadeDepth) /
				(1.f + 0.30f * dot(Offset, Offset));
			BlockerDepthSum += Blocker * Weight;
			BlockerWeightSum += Weight;
		}
	}

	float Penumbra = 0.f;
	if (BlockerWeightSum > 1.e-6f)
	{
		const float Blocker = BlockerDepthSum / BlockerWeightSum;
		if (IsDirectional)
		{
			const float WorldSeparation = (Receiver.z - Blocker) / max(DepthPerUnit, 1.e-6f);
			const float TexelsPerUnit = length(Axes[0]) / Texel.x;
			// Directional emitter angular radius is fixed for this opt-in filter.
			Penumbra = WorldSeparation * 0.05f * TexelsPerUnit;
		}
		else
		{
			const float Far = L.EndAttenuation;
			const float Near = min(0.1f, Far * 0.05f);
			const float Span = Far - Near;
			const float ReceiverDistance = Near * Far / max(Far - Receiver.z * Span, 1.e-5f);
			const float BlockerDistance = Near * Far / max(Far - Blocker * Span, 1.e-5f);
			Penumbra = 6.f * (ReceiverDistance - BlockerDistance) / max(BlockerDistance, Near);
		}
	}
	return 1.f + clamp(Penumbra, 0.f, PlanarMaxRadius - 1.f) * smoothstep(0.f, 0.35f, BlockerWeightSum);
}

float3 GetPlanarFilterPair(float First, float Center, float Support, float TexelDepthSlope)
{
	// A bilinear comparison uses one depth reference for both texel centers.
	// Bias toward the nearer receiver depth and fade the bias when that texel has negligible weight.
	const float2 Distance = abs(First + float2(0.f, 1.f) - Center);
	const float2 Weights = 1.f - smoothstep(0.25f * Support, Support, Distance);
	const float Weight = Weights.x + Weights.y;
	const float Fraction = Weights.y / max(Weight, 1.e-6f);
	const float OffsetToNearerTexel = TexelDepthSlope >= 0.f ? Fraction : 1.f - Fraction;
	const float DepthBias = abs(TexelDepthSlope) * OffsetToNearerTexel * saturate(32.f * (1.f - OffsetToNearerTexel));
	return float3(First + 0.5f + Fraction, Weight, DepthBias);
}

float FilterSoftPlanarShadow(float3 Receiver, float2 Gradient, float2 Texel, int Slice, float Radius)
{
	const float Support = Radius + PlanarFilterPadding;
	const float2 Center = Receiver.xy / Texel - 0.5f;
	// Keep pairing on the texel grid. Bilinear PCF covers each weighted 2x2 block
	// without the gaps that arise from stretching a fixed-size sampling lattice.
	const int2 First = int2(floor(0.5f * (Center - Support))) * 2;
	const int2 Last = int2(floor(Center + Support));
	const float2 MinUV = Texel * 0.5f;
	const float2 TexelDepthSlope = Gradient * Texel;
	const int ColumnCount = ((Last.x - First.x) >> 1) + 1;
	float3 ColumnPairs[PlanarMaxFilterPairs];
	[loop]
	for (int Column = 0; Column < ColumnCount; ++Column)
	{
		ColumnPairs[Column] = GetPlanarFilterPair(float(First.x + Column * 2), Center.x, Support, TexelDepthSlope.x);
	}
	float Sum = 0.f;
	float WeightSum = 0.f;
	[loop]
	for (int Row = First.y; Row <= Last.y; Row += 2)
	{
		const float3 RowPair = GetPlanarFilterPair(float(Row), Center.y, Support, TexelDepthSlope.y);
		[loop]
		for (int Column = 0; Column < ColumnCount; ++Column)
		{
			const float3 ColumnPair = ColumnPairs[Column];
			const float Weight = RowPair.y * ColumnPair.y;
			const float2 UV = clamp(float2(ColumnPair.x, RowPair.x) * Texel, MinUV, 1.f - MinUV);
			const float Depth = Receiver.z + dot(Gradient, UV - Receiver.xy) - ColumnPair.z - RowPair.z;
			Sum += Weight * SimpleShadowMap.SampleCmpLevelZero(ShadowSampler, float3(UV, Slice), Depth);
			WeightSum += Weight;
		}
	}
	return Sum / max(WeightSum, 1.e-6f);
}

float FilterAdvancedPlanarShadow(Light L, float4 WorldPosition, float3 ReceiverNormal,
	float4x4 ShadowTransform, int Slice, bool UseSoftShadows)
{
	float Visibility = 1.f;
	const float4 Clip = mul(WorldPosition, ShadowTransform);
	if (Clip.w > 0.f)
	{
		const float3 Projected = Clip.xyz / Clip.w;
		if (all(Projected >= 0.f) && all(Projected <= 1.f))
		{
			uint Width, Height, Slices, Mips;
			SimpleShadowMap.GetDimensions(0, Width, Height, Slices, Mips);
			const float2 Texel = 1.f / float2(Width, Height);
			const float2 MinUV = Texel * 0.5f;
			const bool IsDirectional = L.LightType == 0;
			const float2 Gradient = IsDirectional ? GetDirectionalShadowDepthGradient(ShadowTransform, ReceiverNormal) : 0.f;
			const float Depth = Projected.z - (IsDirectional ? 0.00002f : 0.0001f);
			[branch]
			if (UseSoftShadows)
			{
				const float3 Receiver = float3(Projected.xy, Depth);
				const float Radius = GetPlanarPenumbra(L, ShadowTransform, Slice, Receiver, Gradient, Texel);
				Visibility = FilterSoftPlanarShadow(Receiver, Gradient, Texel, Slice, Radius);
			}
			else
			{
				float Sum = 0.f;
				[unroll]
				for (int Row = -1; Row <= 1; ++Row)
				{
					[unroll]
					for (int Column = -1; Column <= 1; ++Column)
					{
						const float2 UV = clamp(Projected.xy + float2(Column, Row) * Texel, MinUV, 1.f - MinUV);
						const float SampleDepth = Depth + dot(Gradient, UV - Projected.xy);
						Sum += SimpleShadowMap.SampleCmpLevelZero(ShadowSampler, float3(UV, Slice), SampleDepth);
					}
				}
				Visibility = Sum / 9.f;
			}
		}
	}
	return Visibility;
}

float GetCascadedShadow(Light L, float4 WorldPosition, float3 ReceiverNormal, bool UseSoftShadows)
{
	const float ViewDepth = dot(WorldPosition, ShadowCameraDepth);
	const int First = L.ShadowIndex;
	const int Last = First + 2;
	float Visibility = 1.f;
	if (ViewDepth < CascadeViews[Last].Transition.x)
	{
		int Slice = First;
		if (ViewDepth > CascadeViews[First].Transition.x)
		{
			++Slice;
		}
		if (ViewDepth > CascadeViews[First + 1].Transition.x)
		{
			++Slice;
		}
		Visibility = FilterAdvancedPlanarShadow(L, WorldPosition, ReceiverNormal,
			CascadeViews[Slice].Transform, Slice, UseSoftShadows);
		const float2 Transition = CascadeViews[Slice].Transition.xy;
		if (ViewDepth > Transition.y)
		{
			float Next = 1.f;
			if (Slice < Last)
			{
				Next = FilterAdvancedPlanarShadow(L, WorldPosition, ReceiverNormal,
					CascadeViews[Slice + 1].Transform, Slice + 1, UseSoftShadows);
			}
			Visibility = lerp(Visibility, Next, smoothstep(Transition.y, Transition.x, ViewDepth));
		}
	}
	return Visibility;
}
#endif

float3 GetPointShadowTexelRay(float3 Direction, float FaceSize)
{
	const float3 Magnitude = abs(Direction);
	const float Major = max(Magnitude.x, max(Magnitude.y, Magnitude.z));
	const float3 FaceRay = Direction / Major;
	const float3 Texel = clamp(floor((FaceRay * 0.5f + 0.5f) * FaceSize), 0.f, FaceSize - 1.f);
	float3 CenterRay = 2.f * (Texel + 0.5f) / FaceSize - 1.f;
	// Keep the selected face's major component intact; only its two texture axes are snapped.
	if (Magnitude.x == Major)
	{
		CenterRay.x = FaceRay.x;
	}
	else if (Magnitude.y == Major)
	{
		CenterRay.y = FaceRay.y;
	}
	else
	{
		CenterRay.z = FaceRay.z;
	}
	return normalize(CenterRay);
}

float ComparePointShadow(float3 Direction, int Slice, float FaceSize, float3 ReceiverNormal,
	float PlaneDepth, float CenterDepth, float Bias)
{
	const float3 TexelRay = GetPointShadowTexelRay(Direction, FaceSize);
	const float Facing = dot(ReceiverNormal, TexelRay);
	float Depth = CenterDepth;
	// Compare the receiver plane and the occluder on the same ray. Near the horizon,
	// keep the center reference if the neighboring ray cannot intersect the plane reliably.
	if (abs(Facing) > 1.e-4f && PlaneDepth * Facing > 0.f)
	{
		Depth = min(PlaneDepth / Facing, 1.f);
	}
	const float Occluder = SimpleShadowCubeMap.SampleLevel(TextureSampler, float4(TexelRay, Slice), 0.f);
	return Depth - Bias <= Occluder ? 1.f : 0.f;
}

float GetPointShadow(Light L, float3 Direction, float3 ReceiverNormal, bool UseFilter)
{
	const float Distance = length(Direction);
	if (!(Distance > 1.e-4f && Distance < L.EndAttenuation))
	{
		return 1.f;
	}

	uint Width, Height, Cubes, Mips;
	SimpleShadowCubeMap.GetDimensions(0, Width, Height, Cubes, Mips);
	const float FaceSize = max(Width, 1u);
	const float3 PlaneNormal = ReceiverNormal * rsqrt(max(dot(ReceiverNormal, ReceiverNormal), 1.e-20f));
	const float InverseRange = 1.f / L.EndAttenuation;
	const float PlaneDepth = dot(PlaneNormal, Direction) * InverseRange;
	const float CenterDepth = Distance * InverseRange;
	const float Bias = max(0.02f, 0.002f * Distance) * InverseRange;

#if defined(ADVANCED_SHADOWS)
	[branch]
	if (UseFilter)
	{
		const float3 Axis = Direction / Distance;
		const float3 Reference = abs(Axis.y) < 0.99f ? float3(0.f, 1.f, 0.f) : float3(1.f, 0.f, 0.f);
		const float3 Tangent = SafeNormalize(cross(Reference, Axis), float3(0.f, 0.f, 1.f));
		const float3 Bitangent = cross(Axis, Tangent);
		const float Radius = 2.5f / FaceSize;
		float Sum = 0.f;
		[unroll]
		for (int Row = -1; Row <= 1; ++Row)
		{
			[unroll]
			for (int Column = -1; Column <= 1; ++Column)
			{
				const float3 Offset = (Tangent * Column + Bitangent * Row) * Radius;
				Sum += ComparePointShadow(Axis + Offset, L.ShadowIndex, FaceSize, PlaneNormal, PlaneDepth, CenterDepth, Bias);
			}
		}
		return Sum / 9.f;
	}
#endif
	return ComparePointShadow(Direction, L.ShadowIndex, FaceSize, PlaneNormal, PlaneDepth, CenterDepth, Bias);
}

float GetLightShadowFactor(Light L, float4 WorldPosition, float3 ReceiverNormal)
{
	float Result = 1.f;
	if (L.ShadowIndex >= 0)
	{
#if defined(ADVANCED_SHADOWS)
		const uint ShadowFlags = (uint)L.xx2;
		if ((ShadowFlags & 1u) != 0u && L.LightType == 0)
		{
			Result = GetCascadedShadow(L, WorldPosition, ReceiverNormal, (ShadowFlags & 2u) != 0u);
		}
		else if ((ShadowFlags & 2u) != 0u && L.LightType != 1)
		{
			Result = FilterAdvancedPlanarShadow(L, WorldPosition, ReceiverNormal, L.ShadowTransform, L.ShadowIndex, true);
		}
		else
#endif
		if (L.LightType == 1)
		{
			const float3 Direction = WorldPosition.xyz - L.Position;
#if defined(ADVANCED_SHADOWS)
			Result = GetPointShadow(L, Direction, ReceiverNormal, (ShadowFlags & 4u) != 0u);
#else
			Result = GetPointShadow(L, Direction, ReceiverNormal, false);
#endif
		}
		else
		{
			const float4 Clip = mul(WorldPosition, L.ShadowTransform);
			if (!(Clip.w <= 0.f))
			{
				const float3 Projected = Clip.xyz / Clip.w;
				if (!(any(Projected < 0.f) || any(Projected > 1.f)))
				{
					uint Width = 1;
					uint Height = 1;
					uint Slices = 0;
					uint Mips = 0;
					SimpleShadowMap.GetDimensions(0, Width, Height, Slices, Mips);
					const float2 Texel = 1.f / float2(Width, Height);
					const float2 MinUV = Texel * 0.5f;
				const bool IsDirectional = L.LightType == 0;
				const float2 DepthGradient = IsDirectional
					? GetDirectionalShadowDepthGradient(L.ShadowTransform, ReceiverNormal) : 0.f;
				const float Depth = Projected.z - (IsDirectional ? 0.00002f : 0.0001f);
					float Visibility = 0.f;
					[unroll]
					for (int Row = -1; Row <= 1; ++Row)
					{
						[unroll]
						for (int Column = -1; Column <= 1; ++Column)
						{
							const float2 UV = clamp(Projected.xy + float2(Column, Row) * Texel, MinUV, 1.f - MinUV);
							const float SampleDepth = Depth + dot(DepthGradient, UV - Projected.xy);
							Visibility += SimpleShadowMap.SampleCmpLevelZero(ShadowSampler, float3(UV, L.ShadowIndex), SampleDepth);
						}
					}
					Result = Visibility / 9.f;
				}
			}
		}
	}
	return Result;
}

//笛卡尔转球面
float3 GetPointSphericalCoordinates(float3 InPoint)
{
    float AnglePre = (180.f / 3.1415926f);

    float R = sqrt(InPoint.x * InPoint.x + InPoint.y * InPoint.y + InPoint.z * InPoint.z);
    float Thata = acos(InPoint.y / R) * AnglePre;
    float Fai = atan2(InPoint.z, InPoint.x) * AnglePre;

    return float3(R, Thata, Fai);
}

bool IsAngleRange(float InAngle, float X, float Y)
{
    if (InAngle >= min(X, Y))
    {
        if (InAngle <= max(X, Y))
        {
            return true;
        }
    }

    return false;
}

bool IsAngleAxisRange(
    float InAngle,
    float X,
    float Y,
    float InCriticalValue,
    bool bComMin)
{
    if (bComMin) //比小
    {
        if (InAngle > InCriticalValue)
        {
            if (InAngle <= max(X, Y))
            {
                return true;
            }
        }
        else if (InAngle < InCriticalValue)
        {
            if (InAngle >= min(X, Y))
            {
                return true;
            }
        }
        else if (InAngle == 0.f)
        {
            return true;
        }
    }
    else
    {
        if (InAngle > 0.f) //+
        {
            if (InAngle >= max(X, Y))
            {
                if (InAngle <= InCriticalValue)
                {
                    return true;
                }
            }
        }
        else
        {
            if (InAngle <= min(X, Y))
            {
                if (InAngle >= -InCriticalValue)
                {
                    return true;
                }
            }
        }
    }

    return false;
}

bool IsPointInCubeMapViewport(
    float InPointTheta,
    float InPointFai,
    float4 InCompareValue,
    int bAxisRange,
    float InCriticalValue,
    bool bComMin)
{
    if (IsAngleRange(InPointTheta, InCompareValue.x, InCompareValue.y))
    {
        if (bAxisRange == 0)
        {
            if (IsAngleAxisRange(InPointFai, InCompareValue.z, InCompareValue.w, InCriticalValue, bComMin))
            {
                return true;
            }
        }
        else if (bAxisRange == 1)
        {
            if (InPointFai >= InCompareValue.z)
            {
                if (InPointFai <= InCompareValue.w)
                {
                    return true;
                }
            }
        }
        else if (bAxisRange == 2)
        {
            if (InPointFai <= InCompareValue.z)
            {
                if (InPointFai >= InCompareValue.w)
                {
                    return true;
                }
            }
        }
        else
        {
            if (IsAngleRange(InPointFai, InCompareValue.z, InCompareValue.w))
            {
                return true;
            }
        }
    }

    return false;
}

struct FCubeMapAxialRangeR
{
    float4 PositiveX;
    float4 NegativeX;

    float4 PositiveY;
    float4 NegativeY;

    float4 PositiveZ;
    float4 NegativeZ;
};

int GetCubeMapFaceIndex(float3 InPointPosition)
{
    FCubeMapAxialRangeR CubeMapAxialRangeRight;
    CubeMapAxialRangeRight.PositiveX = float4(45.f, 135.f, 45.f, -45.f);//fai 属于 0-45  0--45
    CubeMapAxialRangeRight.NegativeX = float4(45.f, 135.f, 135.f, -135.f);//fail 属于 135-180 -135--180 //确保它已经转为CubeMapViewport下的坐标
    CubeMapAxialRangeRight.PositiveY = float4(0.f, 45.f, 360.f, -360.f);//theta 属于 0-45 //转为球面坐标
    CubeMapAxialRangeRight.NegativeY = float4(135.f, 180.f, 360.f, -360.f);//theta 属于 135-180
    CubeMapAxialRangeRight.PositiveZ = float4(45.f, 135.f, 45.f, 135.f);
    CubeMapAxialRangeRight.NegativeZ = float4(45.f, 135.f, -45.f, -135.f); //球面坐标值

    float3 Point = GetPointSphericalCoordinates(InPointPosition);

    float PointTheta = Point.y;
    float PointFai = Point.z;

    if (IsPointInCubeMapViewport(PointTheta, PointFai, CubeMapAxialRangeRight.PositiveX, 3, 0.f, true))
    {
        return 0;
    }
    else if (IsPointInCubeMapViewport(PointTheta, PointFai, CubeMapAxialRangeRight.NegativeX, 0, 180.f, false))
    {
        return 1;
    }
    else if (IsPointInCubeMapViewport(PointTheta, PointFai, CubeMapAxialRangeRight.PositiveY, 3,0.f,false))
    {
        return 2;
    }
    else if (IsPointInCubeMapViewport(PointTheta, PointFai, CubeMapAxialRangeRight.NegativeY, 3, 0.f, false))
    {
        return 3;
    }
    else if (IsPointInCubeMapViewport(PointTheta, PointFai, CubeMapAxialRangeRight.PositiveZ, 1, 0.f, false))
    {
        return 4;
    }
    else if (IsPointInCubeMapViewport(PointTheta, PointFai, CubeMapAxialRangeRight.NegativeZ, 2, 0.f, false))
    {
        return 5;
    }

    return 6;
}

float4 GetCubeMapFaceDebugColor(int Index)
{
    if (Index == 0)
    {
       return float4(1.f,0.f,0.f,1.f);
    }
    else if (Index == 1)
    {
        return float4(1.f, 1.f, 0.f, 1.f);
    }
    else if (Index == 2)
    {
        return float4(1.f, 0.f, 1.f, 1.f);
    }
    else if (Index == 3)
    {
        return float4(0.f, 1.f, 1.f, 1.f);
    }
    else if (Index == 4)
    {
        return float4(1.f, 0.5f, 1.f, 1.f);
    }
    else if (Index == 5)
    {
        return float4(0.5f, 1.f, 1.f, 1.f);
    }

    return float4(0.f, 0.f, 0.f, 1.f);
}

float SampleBuildCDTexture(float2 InTexCoord)
{
    const float TwoPi = 6.2831853f;
    const float2 TexCoord = InTexCoord - 0.5f;
    const float Angle = atan2(TexCoord.x, TexCoord.y);
    if (Angle > 0.f)
    {
        return Angle / TwoPi;
    }
    if (Angle < 0.f)
    {
        return (Angle + TwoPi) / TwoPi;
    }
    return 0.f;
}

#endif
