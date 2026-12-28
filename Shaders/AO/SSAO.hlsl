#include "AOFunctionLibrary.hlsl"

struct MeshVertexOut
{
	float4 ViewPosition : POSITION;
	float4 Position : SV_POSITION;
	float2 TexCoord: TEXCOORD;
};

MeshVertexOut VertexShaderMain(uint VertexID : SV_VertexID)
{
	MeshVertexOut Out = (MeshVertexOut)0.f;

	Out.TexCoord = TextureCoordinates[VertexID];

	//0-1  NDC空间 
	Out.Position = float4(2.f * Out.TexCoord.x - 1.f, 1.f - 2.f * Out.TexCoord.y, 0.f, 1.f);
	
	float4 PositionH = mul(Out.Position,InversiveProjectionMatrix);//视口空间
	Out.ViewPosition.xyz = PositionH.xyz / PositionH.w;//近剪裁面

	return Out;
}

float4 PixelShaderMain(MeshVertexOut MVOut) : SV_TARGET
{
	const float DepthNDC = SampleDepthMap.SampleLevel(TextureSampler, MVOut.TexCoord, 0.f).r;
	const float3 WorldNormal = SampleNormalMap.SampleLevel(TextureSampler, MVOut.TexCoord, 0.f).xyz;
	const float3 ViewNormal = mul(WorldNormal, (float3x3)ViewMatrix);
	const float NormalLengthSquared = dot(ViewNormal, ViewNormal);
	if (!(DepthNDC < 1.f) || !(NormalLengthSquared > 1.e-8f) || !(MVOut.ViewPosition.z > 0.f))
	{
		return 1.f;
	}

	const float3 N = ViewNormal * rsqrt(NormalLengthSquared);
	const float AViewSpaceDepth = DepthNdcSpaceToViewSpace(DepthNDC);
	const float3 AViewSpacePosition = (AViewSpaceDepth / MVOut.ViewPosition.z) * MVOut.ViewPosition.xyz;

	const float3 Noise = SampleNoiseMap.SampleLevel(TextureSampler, 4.f * MVOut.TexCoord, 0.f).rgb * 2.f - 1.f;
	const float NoiseLengthSquared = dot(Noise, Noise);
	const float3 AmbientLightDirection = NoiseLengthSquared > 1.e-8f
		? Noise * rsqrt(NoiseLengthSquared) : float3(0.f, 0.f, 1.f);

	const float RadiusSquared = OcclusionRadius * OcclusionRadius;
	float OcclusionValue = 0.f;
	for (int SampleIndex = 0; SampleIndex < SAMPLE_VOLUME_NUM; ++SampleIndex)
	{
		const float3 Offset = reflect(SampleVolumeBuffer[SampleIndex].xyz, AmbientLightDirection);
		const float HemisphereSign = dot(Offset, N) >= 0.f ? 1.f : -1.f;
		const float3 BViewSpacePosition = AViewSpacePosition + HemisphereSign * Offset * OcclusionRadius;
		const float4 Projected = mul(float4(BViewSpacePosition, 1.f), TexProjectionMatrix);
		if (!(Projected.w > 1.e-6f))
		{
			continue;
		}
		const float2 SampleUV = Projected.xy / Projected.w;
		if (any(SampleUV < 0.f) || any(SampleUV >= 1.f))
		{
			continue;
		}
		const float CDepthNDC = SampleDepthMap.SampleLevel(TextureSampler, SampleUV, 0.f).r;
		if (!(CDepthNDC < 1.f))
		{
			continue;
		}

		const float CViewDepth = DepthNdcSpaceToViewSpace(CDepthNDC);
		const float3 CViewSpacePosition = (CViewDepth / Projected.w) * BViewSpacePosition;
		const float3 ToOccluder = CViewSpacePosition - AViewSpacePosition;
		const float Attenuation = OcclusionFunction(-ToOccluder.z);
		const float LengthSquared = dot(ToOccluder, ToOccluder);
		if (Attenuation > 0.f && LengthSquared > 1.e-8f)
		{
			// A nearby view depth alone does not make a projected sample a contact occluder.
			const float ContactWeight = 1.f - smoothstep(0.25f * RadiusSquared, 4.f * RadiusSquared, LengthSquared);
			OcclusionValue += saturate(dot(N, ToOccluder) * rsqrt(LengthSquared)) * Attenuation * ContactWeight;
		}
	}

	// Keep some sky contribution even when several samples meet along a seam.
	const float Visibility = saturate(1.f - OcclusionValue / SAMPLE_VOLUME_NUM);
	const float VisibilitySquared = Visibility * Visibility;
	return lerp(0.28f, 1.f, VisibilitySquared * VisibilitySquared);
}
