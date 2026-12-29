Texture2D<float4> SceneColor : register(t0);
SamplerState SceneSampler : register(s0);
#if defined(EDITOR_SELECTION_OUTLINE)
Texture2D<uint2> SceneStencil : register(t3);
#endif
#if defined(RUNTIME_GAMEPLAY_HUD)
Texture2D<float4> GameplayHud : register(t4);
#endif

cbuffer ToneMapSettings : register(b0)
{
    float ExposureEV;
#if defined(RUNTIME_GAMEPLAY_HUD)
    int HudLeft;
    int HudTop;
    int HudRight;
    int HudBottom;
#endif
};

float4 VertexShaderMain(uint VertexIndex : SV_VertexID) : SV_POSITION
{
    const float2 Position = float2((VertexIndex << 1) & 2, VertexIndex & 2);
    return float4(Position * float2(2.f, -2.f) + float2(-1.f, 1.f), 0.f, 1.f);
}

float3 LinearToSRGB(float3 Color)
{
    const float3 Low = Color * 12.92f;
    const float3 High = 1.055f * pow(max(Color, 0.f), 1.f / 2.4f) - 0.055f;
    return lerp(Low, High, step(0.0031308f, Color));
}

#if defined(EDITOR_SELECTION_OUTLINE)
uint SelectionAt(int2 Pixel)
{
    return SceneStencil.Load(int3(Pixel, 0)).g & 1u;
}
#endif

float4 ComposeDisplayColor(float3 Mapped, int2 Pixel)
{
    float3 Color = LinearToSRGB(Mapped);
#if defined(EDITOR_SELECTION_OUTLINE)
    [branch]
    if (SelectionAt(Pixel) == 0u)
    {
        const uint Inner = SelectionAt(Pixel + int2(-1, 0)) | SelectionAt(Pixel + int2(1, 0)) |
            SelectionAt(Pixel + int2(0, -1)) | SelectionAt(Pixel + int2(0, 1));
        const uint Outer = SelectionAt(Pixel + int2(-2, 0)) | SelectionAt(Pixel + int2(2, 0)) |
            SelectionAt(Pixel + int2(0, -2)) | SelectionAt(Pixel + int2(0, 2)) |
            SelectionAt(Pixel + int2(-1, -1)) | SelectionAt(Pixel + int2(1, -1)) |
            SelectionAt(Pixel + int2(-1, 1)) | SelectionAt(Pixel + int2(1, 1));
        const float Coverage = max(float(Inner), float(Outer) * 0.45f);
        Color = lerp(Color, float3(1.f, 0.76f, 0.12f), Coverage);
    }
#endif
#if defined(RUNTIME_GAMEPLAY_HUD)
    const int2 Offset = Pixel - int2(HudLeft, HudTop);
    [branch]
    if (all(Offset >= 0) && all(Pixel < int2(HudRight, HudBottom)))
    {
        const float4 Hud = GameplayHud.Load(int3(Offset, 0));
        Color = Hud.rgb + Color * (1.f - Hud.a);
    }
#endif
    return float4(Color, 1.f);
}

float3 MapSceneColor(float3 LinearColor, float Exposure)
{
    const float3 Exposed = clamp(LinearColor, 0.f, 65504.f) * Exposure;
    // guoyu:先把曝光后的高光压进显示范围，再编码到非 sRGB 格式的交换链。
    return saturate((Exposed * (2.51f * Exposed + 0.03f))
        / (Exposed * (2.43f * Exposed + 0.59f) + 0.14f));
}

float DisplayLuminance(float3 MappedColor)
{
    return sqrt(dot(MappedColor, float3(0.2126f, 0.7152f, 0.0722f)));
}

float3 FilterSceneEdges(float2 PixelPosition, float3 Center, float Exposure)
{
    uint Width;
    uint Height;
    SceneColor.GetDimensions(Width, Height);
    const float2 TexelSize = rcp(float2(Width, Height));
    const float2 UV = PixelPosition * TexelSize;

    const float LumaCenter = DisplayLuminance(Center);
    const float LumaTopLeft = DisplayLuminance(MapSceneColor(
        SceneColor.SampleLevel(SceneSampler, UV, 0.f, int2(-1, -1)).rgb, Exposure));
    const float LumaTopRight = DisplayLuminance(MapSceneColor(
        SceneColor.SampleLevel(SceneSampler, UV, 0.f, int2(1, -1)).rgb, Exposure));
    const float LumaBottomLeft = DisplayLuminance(MapSceneColor(
        SceneColor.SampleLevel(SceneSampler, UV, 0.f, int2(-1, 1)).rgb, Exposure));
    const float LumaBottomRight = DisplayLuminance(MapSceneColor(
        SceneColor.SampleLevel(SceneSampler, UV, 0.f, int2(1, 1)).rgb, Exposure));

    const float LumaMin = min(LumaCenter, min(min(LumaTopLeft, LumaTopRight), min(LumaBottomLeft, LumaBottomRight)));
    const float LumaMax = max(LumaCenter, max(max(LumaTopLeft, LumaTopRight), max(LumaBottomLeft, LumaBottomRight)));

    float3 FilteredColor = Center;
    // guoyu:用色调映射后的亮度识别边缘，低对比度区域直接保留原色。
    [branch]
    if (LumaMax - LumaMin >= max(0.03125f, LumaMax * 0.125f))
    {
        const float Top = LumaTopLeft + LumaTopRight;
        const float Bottom = LumaBottomLeft + LumaBottomRight;
        const float2 Direction = float2(Bottom - Top, LumaTopLeft + LumaBottomLeft - LumaTopRight - LumaBottomRight);
        const float DirectionBias = max((Top + Bottom) * 0.03125f, 0.0078125f);
        const float2 Offset = clamp(Direction / (min(abs(Direction.x), abs(Direction.y)) + DirectionBias), -6.f, 6.f)
            * TexelSize;

        // guoyu:沿边缘方向做对称采样，较远采样只有在局部亮度范围内才参与混合。
        const float3 Near = 0.5f * (
            MapSceneColor(SceneColor.SampleLevel(SceneSampler, UV - Offset / 6.f, 0.f).rgb, Exposure) +
            MapSceneColor(SceneColor.SampleLevel(SceneSampler, UV + Offset / 6.f, 0.f).rgb, Exposure));
        const float3 Far = 0.5f * Near + 0.25f * (
            MapSceneColor(SceneColor.SampleLevel(SceneSampler, UV - Offset * 0.5f, 0.f).rgb, Exposure) +
            MapSceneColor(SceneColor.SampleLevel(SceneSampler, UV + Offset * 0.5f, 0.f).rgb, Exposure));
        const float FarLuma = DisplayLuminance(Far);
        FilteredColor = FarLuma < LumaMin || FarLuma > LumaMax ? Near : Far;
    }
    return FilteredColor;
}

// guoyu:保留无需静态采样器的入口，供仍使用旧根签名的可执行文件加载。
float4 PixelShaderMain(float4 Position : SV_POSITION) : SV_TARGET
{
    const float3 Mapped = MapSceneColor(SceneColor.Load(int3(Position.xy, 0)).rgb, exp2(ExposureEV));
    return float4(LinearToSRGB(Mapped), 1.f);
}

float4 PixelShaderAntiAlias(float4 Position : SV_POSITION) : SV_TARGET
{
    const float Exposure = exp2(ExposureEV);
    const float3 Center = MapSceneColor(SceneColor.Load(int3(Position.xy, 0)).rgb, Exposure);
    const float3 Mapped = FilterSceneEdges(Position.xy, Center, Exposure);
    return ComposeDisplayColor(Mapped, int2(Position.xy));
}

#if defined(SCREEN_SPACE_REFLECTIONS)
#include "ScreenReflection.hlsl"
#include "ScreenIndirectLighting.hlsl"

float4 PixelShaderScreenReflections(float4 Position : SV_POSITION) : SV_TARGET
{
    const uint2 Pixel = uint2(Position.xy);
    uint2 Size;
    SceneColor.GetDimensions(Size.x, Size.y);

    const float Exposure = exp2(ExposureEV);
    const float3 Original = SceneColor.Load(int3(Pixel, 0)).rgb;
    const float3 BaseMapped = MapSceneColor(Original, Exposure);
    const float3 Filtered = FilterSceneEdges(Position.xy, BaseMapped, Exposure);
    const float Depth = ScreenDepth.Load(int3(Pixel, 0));
    const float4 Normal = ScreenNormals.Load(int3(Pixel, 0));
    if (Depth >= 1.f || !IsScreenLightingSurface(Normal))
    {
        return ComposeDisplayColor(Filtered, int2(Pixel));
    }

    const float2 UV = Position.xy / Size;
    const float3 ViewPosition = ReconstructScreenPosition(UV, Depth);
    const float3 ViewNormal = normalize(mul(Normal.xyz, (float3x3)ReflectionView));
    const uint PackedWeights = uint(Normal.w);
    const float ReflectionWeight = float(PackedWeights >> 5u) / 63.f;
    const float DiffuseWeight = float(PackedWeights & 31u) / 31.f;
    float3 Lit = Original;
    if ((ScreenEffectsFlags & 1u) != 0u)
    {
        Lit = EvaluateScreenReflection(Lit, Pixel, Size, ViewPosition, ViewNormal, ReflectionWeight);
    }
    if ((ScreenEffectsFlags & 2u) != 0u && DiffuseWeight > 0.f)
    {
        Lit += DiffuseWeight * EvaluateScreenIndirectLighting(int2(Pixel), UV, Depth, ViewPosition, ViewNormal);
    }
    const float3 Mapped = saturate(Filtered + MapSceneColor(Lit, Exposure) - BaseMapped);
    return ComposeDisplayColor(Mapped, int2(Pixel));
}
#endif
