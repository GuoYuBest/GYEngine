// Main-view G-buffer layout. The world position alpha is zero for pixels
// without deferred geometry and stores 1 + the material alpha otherwise.
struct GBufferOutput
{
	float4 BaseColorRoughness : SV_TARGET0;
	float4 NormalMetallicR : SV_TARGET1;
	float4 WorldPositionAlpha : SV_TARGET2;
	float4 MetallicGBReceiverNormal : SV_TARGET3;
};

Texture2D<float4> GBufferBaseColorRoughness : register(t0, space4);
Texture2D<float4> GBufferNormalMetallicR : register(t1, space4);
Texture2D<float4> GBufferWorldPositionAlpha : register(t2, space4);
Texture2D<float4> GBufferMetallicGBReceiverNormal : register(t3, space4);

float2 SignNotZero(float2 Value)
{
	return lerp(-1.f, 1.f, step(0.f, Value));
}

float2 EncodeReceiverNormal(float3 Normal)
{
	const float AxisSum = dot(abs(Normal), 1.f);
	Normal /= max(AxisSum, 1.e-20f);
	const float2 Encoded = Normal.z >= 0.f ? Normal.xy : (1.f - abs(Normal.yx)) * SignNotZero(Normal.xy);
	return AxisSum > 1.e-20f ? Encoded : float2(2.f, 2.f);
}

float3 DecodeReceiverNormal(float2 EncodedNormal)
{
	float3 Normal = float3(EncodedNormal, 1.f - abs(EncodedNormal.x) - abs(EncodedNormal.y));
	if (Normal.z < 0.f)
	{
		Normal.xy = (1.f - abs(Normal.yx)) * SignNotZero(Normal.xy);
	}
	return any(abs(EncodedNormal) > 1.f) ? 0.f : normalize(Normal);
}

GBufferOutput PixelShaderGBuffer(MeshVertexOut Input)
{
	// Preserve the receiver plane used by shadow filtering. Reconstructing
	// derivatives during lighting would cross geometry boundaries.
	const float3 ReceiverNormal = cross(ddx(Input.WorldPosition.xyz), ddy(Input.WorldPosition.xyz));
	const MaterialConstBuffer Material = Materials[MaterialIndex];
	clip(Material.MaterialType == StandardPBRMaterial ? 1.f : -1.f);
	const float4 BaseColor = GetLinearMaterialBaseColor(Material, Input.TexCoord);
	const float3 Normal = GetSurfaceShadingNormal(Material, Input.TexCoord, Input.Normal, Input.UTangent);
	const float Roughness = clamp(Material.MaterialRoughness, 0.08f, 1.f);
	const float3 Metallic = saturate(Material.Metallicity);

	GBufferOutput Output;
	Output.BaseColorRoughness = float4(saturate(BaseColor.rgb), Roughness);
	Output.NormalMetallicR = float4(Normal, Metallic.r);
	Output.WorldPositionAlpha = float4(Input.WorldPosition.xyz, 1.f + saturate(BaseColor.a));
	Output.MetallicGBReceiverNormal = float4(Metallic.gb, EncodeReceiverNormal(ReceiverNormal));
	return Output;
}

float4 VertexShaderDeferredLighting(uint VertexId : SV_VertexID) : SV_POSITION
{
	const float2 Corner = float2((VertexId << 1u) & 2u, VertexId & 2u);
	return float4(Corner * float2(2.f, -2.f) + float2(-1.f, 1.f), 0.f, 1.f);
}

float4 PixelShaderDeferredLighting(float4 Position : SV_POSITION) : SV_TARGET
{
	const int3 Texel = int3(Position.xy, 0);
	const float4 PositionAlpha = GBufferWorldPositionAlpha.Load(Texel);
	clip(PositionAlpha.w - 0.5f);
	const float4 ColorRoughness = GBufferBaseColorRoughness.Load(Texel);
	const float4 NormalMetallicR = GBufferNormalMetallicR.Load(Texel);
	const float4 MetallicGBReceiver = GBufferMetallicGBReceiverNormal.Load(Texel);

	const float4 WorldPosition = float4(PositionAlpha.xyz, 1.f);
	const float3 Normal = SafeNormalize(NormalMetallicR.xyz, float3(0.f, 1.f, 0.f));
	const float3 ReceiverNormal = DecodeReceiverNormal(MetallicGBReceiver.zw);
	const float3 ViewDirection = SafeNormalize(ViewportPosition.xyz - WorldPosition.xyz, Normal);
	const float3 BaseColor = ColorRoughness.rgb;
	const float Roughness = ColorRoughness.a;
	const float3 Metallic = float3(NormalMetallicR.w, MetallicGBReceiver.xy);
	const float3 F0 = lerp(0.04f, BaseColor, Metallic);
	const float4 TexPosition = mul(WorldPosition, TexViewProjectionMatrix);
	const float AmbientAccessibility =
		saturate(SimpleSSAOMap.SampleLevel(TextureSampler, TexPosition.xy / TexPosition.w, 0.f).r);

	float3 Color = 0.f;
	[loop]
	for (int Index = 0; Index < 16; ++Index)
	{
		const Light SceneLight = SceneLights[Index];
		if (any(SceneLight.LightIntensity > 0.f))
		{
#if defined(EXTENDED_LIGHTING)
			if (SceneLight.LightType == RectLightType)
			{
				Color += EvaluateRectLight(SceneLight, WorldPosition.xyz, StandardPBRMaterial,
					Normal, ViewDirection, 0.f, BaseColor, Metallic, Roughness, F0, 0.f);
				continue;
			}
#endif
			float3 LightDirection, Radiance;
			if (GetAnalyticLightAtSurface(SceneLight, WorldPosition.xyz, LightDirection, Radiance))
			{
				Color += EvaluateShadowedPBRLight(SceneLight, WorldPosition, ReceiverNormal, Normal,
					ViewDirection, LightDirection, Radiance, BaseColor, Metallic, Roughness, F0);
			}
		}
	}

	Color += EvaluatePBRIndirectLight(WorldPosition.xyz, Normal, ViewDirection, BaseColor,
		Metallic, Roughness, F0, AmbientAccessibility);
	return ShadeSurfaceFog(float4(Color, PositionAlpha.w - 1.f), WorldPosition.xyz);
}
