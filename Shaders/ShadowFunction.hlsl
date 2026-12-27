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
		Gradient = (-DepthScaleSquared / DepthNormal) * float2(
			dot(ReceiverNormal, UAxis) / dot(UAxis, UAxis),
			dot(ReceiverNormal, VAxis) / dot(VAxis, VAxis));
	}
	return Gradient;
}

float GetLightShadowFactor(Light L, float4 WorldPosition, float3 ReceiverNormal)
{
	float Result = 1.f;
	if (L.ShadowIndex >= 0)
	{
		if (L.LightType == 1)
		{
			const float3 Direction = WorldPosition.xyz - L.Position;
			const float Range = L.EndAttenuation;
			const float Distance = length(Direction);
			if (!(Distance <= 1.e-4f || Distance >= Range))
			{
				// guoyu:立方图保存从光源到遮挡物的径向距离，比较时使用相同的范围和单位。
				const float Occluder = SimpleShadowCubeMap.SampleLevel(TextureSampler, float4(Direction, L.ShadowIndex), 0.f);
				const float Bias = max(0.02f, 0.002f * Distance);
				Result = (Distance - Bias) / Range <= Occluder ? 1.f : 0.f;
			}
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
