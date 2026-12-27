cbuffer PreviewCamera : register(b0)
{
    row_major float4x4 ViewProjection;
};

struct FPreviewVertex
{
    float3 Position : POSITION;
    float3 Normal : NORMAL;
};

struct FPreviewPixel
{
    float4 Position : SV_Position;
    float3 WorldPosition : TEXCOORD0;
    float3 Normal : TEXCOORD1;
};

FPreviewPixel VertexShaderMain(FPreviewVertex Input)
{
    FPreviewPixel Output;
    Output.Position = mul(float4(Input.Position, 1.0f), ViewProjection);
    Output.WorldPosition = Input.Position;
    Output.Normal = Input.Normal;
    return Output;
}

float4 PixelShaderMain(FPreviewPixel Input) : SV_Target
{
    const float3 FaceNormal = cross(ddx(Input.WorldPosition), ddy(Input.WorldPosition));
    const float3 SurfaceNormal = dot(Input.Normal, Input.Normal) > 1e-8f ? Input.Normal : FaceNormal;
    const float3 Normal = SurfaceNormal * rsqrt(max(dot(SurfaceNormal, SurfaceNormal), 1e-16f));
    const float3 LightDirection = normalize(float3(-0.55f, 0.80f, -0.65f));
    const float Light = dot(Normal, LightDirection);
    const float Intensity = 0.34f + 0.64f * saturate(Light) + 0.14f * saturate(-Light);
    const float3 BaseColor = float3(0.65f, 0.74f, 0.83f);
    return float4(BaseColor * Intensity, 1.0f);
}
