Texture2D<float4> SceneColor : register(t0);

cbuffer ToneMapSettings : register(b0)
{
    float ExposureEV;
};

float4 VertexShaderMain(uint VertexIndex : SV_VertexID) : SV_POSITION
{
    const float2 Position = float2((VertexIndex << 1) & 2, VertexIndex & 2);
    return float4(Position * float2(2.f, -2.f) + float2(-1.f, 1.f), 0.f, 1.f);
}

float3 LinearToSRGB(float3 Color)
{
    const float3 Low = Color * 12.92f;
    const float3 High = 1.055f * pow(Color, 1.f / 2.4f) - 0.055f;
    return lerp(Low, High, step(0.0031308f, Color));
}

float4 PixelShaderMain(float4 Position : SV_POSITION) : SV_TARGET
{
    const float3 LinearColor = clamp(SceneColor.Load(int3(Position.xy, 0)).rgb, 0.f, 65504.f);
    const float3 Exposed = LinearColor * exp2(ExposureEV);

    // guoyu:先把曝光后的高光压进显示范围，再编码到非 sRGB 格式的交换链。
    const float3 Mapped = saturate((Exposed * (2.51f * Exposed + 0.03f))
        / (Exposed * (2.43f * Exposed + 0.59f) + 0.14f));
    return float4(LinearToSRGB(Mapped), 1.f);
}
