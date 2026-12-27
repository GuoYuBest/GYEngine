#ifndef SCREEN_REFLECTION_HLSL
#define SCREEN_REFLECTION_HLSL

Texture2D<float> ScreenDepth : register(t1);
Texture2D<float4> ScreenNormals : register(t2);

cbuffer ScreenLightingSettings : register(b1)
{
    row_major float4x4 ReflectionProjection;
    row_major float4x4 ReflectionInverseProjection;
    row_major float4x4 ReflectionView;
    uint ScreenEffectsFlags;
};

float3 ReconstructScreenPosition(float2 UV, float Depth)
{
    const float4 View = mul(float4(UV.x * 2.f - 1.f, 1.f - UV.y * 2.f, Depth, 1.f), ReflectionInverseProjection);
    return View.xyz / max(View.w, 1.e-6f);
}

bool IsScreenLightingSurface(float4 Normal)
{
    return Normal.w >= 0.f && dot(Normal.xyz, Normal.xyz) >= 0.5f;
}

bool FindDepthAlongReflection(float3 Position, uint2 Size, out float2 UV, out float ViewDepthDelta)
{
    UV = 0.f;
    ViewDepthDelta = 0.f;
    const float4 Clip = mul(float4(Position, 1.f), ReflectionProjection);
    bool OnScreen = false;
    if (Clip.w > 0.05f)
    {
        UV = Clip.xy / Clip.w * float2(0.5f, -0.5f) + 0.5f;
        OnScreen = all(UV > 0.f) && all(UV < 1.f);
        if (OnScreen)
        {
            const uint2 Pixel = min(uint2(UV * Size), Size - 1u);
            const float Depth = ScreenDepth.Load(int3(Pixel, 0));
            // Sky is not a hit and imposes no foreground depth.
            ViewDepthDelta = Depth < 1.f
                ? Position.z - ReconstructScreenPosition((Pixel + 0.5f) / Size, Depth).z : -1000.f;
        }
    }
    return OnScreen;
}

float3 EvaluateScreenReflection(float3 Scene, uint2 Pixel, uint2 Size, float3 ViewPosition,
    float3 ViewNormal, float MaterialWeight)
{
    const float3 ViewRay = normalize(ViewPosition);
    const float Facing = saturate(dot(ViewNormal, -ViewRay));
    float3 Result = Scene;
    const float3 Direction = reflect(ViewRay, ViewNormal);
    const float3 Origin = ViewPosition + ViewNormal * max(0.04f, ViewPosition.z * 0.003f);
    float StepSize = clamp(ViewPosition.z * 0.032f, 0.11f, 0.7f);
    float Travel = 0.f;
    float PreviousTravel = 0.f;
    float PreviousDelta = -1.f;

    [loop]
    for (int Index = 0; Index < 20 && MaterialWeight > 0.001f && Facing > 0.02f; ++Index)
    {
        Travel += StepSize;
        if (Travel > 32.f)
        {
            break;
        }
        StepSize *= 1.105f;

        float2 HitUV;
        float DepthDelta;
        if (!FindDepthAlongReflection(Origin + Direction * Travel, Size, HitUV, DepthDelta))
        {
            break;
        }

        if (DepthDelta >= 0.f && PreviousDelta < 0.f)
        {
            float Near = PreviousTravel;
            float Far = Travel;
            [unroll]
            for (int Refinement = 0; Refinement < 4; ++Refinement)
            {
                const float Mid = (Near + Far) * 0.5f;
                float2 UV;
                float Delta;
                if (FindDepthAlongReflection(Origin + Direction * Mid, Size, UV, Delta) && Delta >= 0.f)
                {
                    Far = Mid;
                    DepthDelta = Delta;
                    HitUV = UV;
                }
                else
                {
                    Near = Mid;
                }
            }

            const float2 FromReceiver = HitUV * Size - (Pixel + 0.5f);
            const float Thickness = max(0.10f, ViewPosition.z * 0.013f);
            const uint2 HitPixel = min(uint2(HitUV * Size), Size - 1u);
            if (DepthDelta <= Thickness && dot(FromReceiver, FromReceiver) > 6.25f && Far > 0.12f &&
                IsScreenLightingSurface(ScreenNormals.Load(int3(HitPixel, 0))))
            {
                const float2 EdgeDistance = min(HitUV, 1.f - HitUV);
                const float EdgeFade = saturate(min(EdgeDistance.x, EdgeDistance.y) * 12.f);
                const float LengthFade = saturate(1.f - Far / 32.f);
                const float FresnelWeight = lerp(0.38f, 1.f, pow(1.f - Facing, 3.f));
                const float Confidence = MaterialWeight * EdgeFade * LengthFade * FresnelWeight;
                Result = lerp(Scene, SceneColor.Load(int3(HitPixel, 0)).rgb, Confidence);
                break;
            }
        }

        PreviousTravel = Travel;
        PreviousDelta = DepthDelta;
    }
    return Result;
}

#endif
