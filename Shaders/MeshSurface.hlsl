#include "Material.hlsl"
#include "PBR.hlsl"
#include "SkyFunction.hlsl"
#include "ShadowFunction.hlsl"

cbuffer EnvironmentSettings : register(b0, space2)
{
	uint UsePrecomputedEnvironment;
	float SkyLightIntensity;
};

#if defined(PRECOMPUTED_IBL)
#include "EnvironmentLighting.hlsl"
#endif
#if defined(INDOOR_BOUNCE)
#include "IndoorLighting.hlsl"
#endif
#if defined(EXTENDED_LIGHTING)
#include "ExtendedMaterialLighting.hlsl"
#include "VolumetricLighting.hlsl"
#endif

struct MeshVertexIn
{
	float3 Position : POSITION;
	float4 Color : COLOR;
	float3 Normal : NORMAL;
	float3 UTangent: TANGENT;
	float2 TexCoord: TEXCOORD;

#ifdef SKINNED
	float3 BoneWeights : WEIGHTS;
	uint4 BoneIndices  : BONEINDICES;
#endif
};

struct MeshVertexOut
{
	float4 WorldPosition : POSITION0;
	float4 TexPositionHome : POSITION1;
	float4 Position : SV_POSITION;
	float4 Color : COLOR;
	float3 Normal : NORMAL;
	float3 UTangent : TANGENT;
	float2 TexCoord: TEXCOORD;
};

MeshVertexOut VertexShaderMain(MeshVertexIn MV)
{
	MaterialConstBuffer MatConstBuffer = Materials[MaterialIndex];

	MeshVertexOut Out;

#ifdef SKINNED
	// guoyu:顶点只存前三项权重，第四项由总权重 1 减去前三项得到。
	float Weights[4] = { 0.f,0.f,0.f,0.f };
	Weights[0] = MV.BoneWeights.x;
	Weights[1] = MV.BoneWeights.y;
	Weights[2] = MV.BoneWeights.z;
	Weights[3] = 1.f - (Weights[0] + Weights[1] + Weights[2]);

	float3 BoneWidgetPosition = float3(0.f, 0.f, 0.f);
	float3 BoneWidgetNormal = float3(0.f, 0.f, 0.f);
	float3 BoneWidgetTangent = float3(0.f, 0.f, 0.f);

	for (int i = 0; i < 4; i++)
	{
		// guoyu:导入端把骨骼索引加 1，以便用 0 标记空权重槽。
		int BoneIndices = MV.BoneIndices[i]-1;
		if (BoneIndices >= 0)
		{
			BoneWidgetPosition += Weights[i] * mul(float4(MV.Position, 1.f), SkinnedBoneTransform[BoneIndices]).xyz;
			BoneWidgetNormal += Weights[i] * mul(MV.Normal, (float3x3)SkinnedBoneTransform[BoneIndices]);
			BoneWidgetTangent += Weights[i] * mul(MV.UTangent, (float3x3)SkinnedBoneTransform[BoneIndices]);
		}
	}

	MV.Position = BoneWidgetPosition;
	MV.Normal = BoneWidgetNormal;
	MV.UTangent = BoneWidgetTangent;
#endif

	//颜色
	Out.Color = MV.Color;

	//世界坐标
	Out.WorldPosition = mul(float4(MV.Position, 1.f), WorldMatrix);

	Out.TexPositionHome = mul(Out.WorldPosition, TexViewProjectionMatrix);

	//变换到齐次剪辑空间
	Out.Position = mul(Out.WorldPosition, ViewProjectionMatrix);

	if (MatConstBuffer.MaterialType == 13)
	{
		Out.Normal = MV.Normal;
	}
	else
	{
		//转法线
		Out.Normal = mul(MV.Normal, (float3x3)NormalTransformation);
	}

	//切线
	Out.UTangent = mul(MV.UTangent, (float3x3)NormalTransformation);

	//ui坐标
	float4 MyTexCoord = mul(float4(MV.TexCoord, 0.0f, 1.f), ObjectTextureTransform);
	Out.TexCoord = mul(MyTexCoord, MatConstBuffer.TransformInformation).xy;

	return Out;
}

static const int StandardPBRMaterial = 20;

float3 GetSurfaceShadingNormal(MaterialConstBuffer Material, float2 TexCoord, float3 Normal, float3 Tangent)
{
	const float3 GeometricNormal = SafeNormalize(Normal, float3(0.f, 1.f, 0.f));
	return SafeNormalize(GetMaterialNormals(Material, TexCoord, GeometricNormal, Tangent), GeometricNormal);
}

bool GetAnalyticLightAtSurface(Light SceneLight, float3 WorldPosition, out float3 Direction, out float3 Radiance)
{
	const float3 LightVector = GetLightDirection(SceneLight, WorldPosition);
	const float DistanceSquared = dot(LightVector, LightVector);
	const bool ValidDistance = DistanceSquared > 1.e-8f;
	Direction = LightVector * rsqrt(max(DistanceSquared, 1.e-8f));
	Radiance = ValidDistance ? ComputeLightRadiance(SceneLight, DistanceSquared, Direction) : 0.f;
	return any(Radiance > 0.f);
}

float3 EvaluateShadowedPBRLight(Light SceneLight, float4 WorldPosition, float3 ReceiverNormal,
	float3 ModelNormal, float3 ViewDirection, float3 LightDirection, float3 Radiance,
	float3 BaseColor, float3 Metallic, float Roughness, float3 F0)
{
	const float3 Direct = EvaluatePBRDirectLight(ModelNormal, ViewDirection, LightDirection,
		BaseColor, Metallic, Roughness, F0);
	float3 Result = 0.f;
	if (any(Direct > 0.f))
	{
		Result = Direct * Radiance * GetLightShadowFactor(SceneLight, WorldPosition, ReceiverNormal);
	}
	return Result;
}

float3 EvaluatePBRIndirectLight(float3 WorldPosition, float3 ModelNormal, float3 ViewDirection,
	float3 BaseColor, float3 Metallic, float Roughness, float3 F0, float AmbientAccessibility)
{
	float3 Indirect;
#if defined(PRECOMPUTED_IBL)
	if (UsePrecomputedEnvironment != 0)
	{
		Indirect = EvaluatePrecomputedEnvironment(WorldPosition, ModelNormal, ViewDirection,
			BaseColor, Metallic, Roughness, F0, AmbientAccessibility);
	}
	else
#endif
	{
		const float SkyMaxMip = GetSkyMaxMip();
		const float3 SkyDiffuse = SampleSkyDiffuse(ModelNormal, SkyMaxMip) * SkyLightIntensity;
		const float NoV = saturate(dot(ModelNormal, ViewDirection));
		const float3 Fresnel = FresnelSchlickRoughness(NoV, F0, Roughness);
		const float3 Diffuse = SkyDiffuse * BaseColor * (1.f - Metallic) * (1.f - Fresnel);
		const float3 Reflection = reflect(-ViewDirection, ModelNormal);
		float3 Reflected = SampleSkySpecular(Reflection, Roughness, SkyMaxMip) * SkyLightIntensity;
#if defined(PRECOMPUTED_IBL) && defined(LOCAL_REFLECTION_PROBES)
		Reflected = BlendLocalReflections(WorldPosition, Reflection, Roughness, Reflected);
#endif
		Indirect = Diffuse * AmbientAccessibility + Reflected * Fresnel * lerp(1.f, AmbientAccessibility, Roughness);
	}

#if defined(INDOOR_BOUNCE)
	if (UseIndoorBounce != 0 && any(Metallic < 1.f))
	{
		const float NoV = saturate(dot(ModelNormal, ViewDirection));
		const float3 Fresnel = FresnelSchlickRoughness(NoV, F0, Roughness);
		const float3 Bounce = SampleIndoorBounce(WorldPosition, ModelNormal);
		// The volume already accounts for static visibility. Keep SSAO as a local contact correction.
		const float BounceAccessibility = lerp(1.f, AmbientAccessibility, 0.35f);
		Indirect += Bounce * BaseColor * (1.f - Metallic) * (1.f - Fresnel) * BounceAccessibility;
	}
#endif
	return Indirect;
}

float4 ShadeSurfaceFog(float4 Color, float3 WorldPosition)
{
	Color = GetFogValue(Color, WorldPosition);
#if defined(EXTENDED_LIGHTING)
	Color.rgb = IntegrateVolumetricLighting(Color.rgb, WorldPosition);
#endif
	return Color;
}

float4 PixelShaderMain(MeshVertexOut MVOut) :SV_TARGET
{
	// Compute the triangle plane before branching, independent of the shading normals.
	const float3 ReceiverNormal = cross(ddx(MVOut.WorldPosition.xyz), ddy(MVOut.WorldPosition.xyz));
	MaterialConstBuffer MatConstBuffer = Materials[MaterialIndex];

	MVOut.TexPositionHome /= MVOut.TexPositionHome.w;
	float AmbientAccessibility = saturate(SimpleSSAOMap.Sample(TextureSampler, MVOut.TexPositionHome.xy).r);
	
	if (MatConstBuffer.MaterialType == 101)
	{
		return float4(AmbientAccessibility, AmbientAccessibility, AmbientAccessibility, 1.f);
	}
	
	FMaterial Material;

	//获取BaseColor
	Material.BaseColor = GetLinearMaterialBaseColor(MatConstBuffer, MVOut.TexCoord);

	//BaseColor
	if (MatConstBuffer.MaterialType == 12)
	{
		float4 Specular = GetMaterialSpecular(MatConstBuffer, MVOut.TexCoord);
		return Material.BaseColor * Specular + Material.BaseColor + 0.1f;
	}
	else if (MatConstBuffer.MaterialType == 13)
	{
		return float4(MVOut.Normal, 1.f);
	}
	else if (MatConstBuffer.MaterialType == 14)
	{
		return float4(MVOut.Normal,1.f);
	}

	const float3 ModelNormal = GetSurfaceShadingNormal(MatConstBuffer, MVOut.TexCoord, MVOut.Normal, MVOut.UTangent);
	const float3 ViewDirection = SafeNormalize(ViewportPosition.xyz - MVOut.WorldPosition.xyz, ModelNormal);
	const bool IsPBR = MatConstBuffer.MaterialType == StandardPBRMaterial
#if defined(EXTENDED_LIGHTING)
		|| MatConstBuffer.MaterialType == SubsurfaceSkinMaterial
#endif
		;
	const float Roughness = clamp(MatConstBuffer.MaterialRoughness, 0.08f, 1.f);
	const float3 Metallic = saturate(MatConstBuffer.Metallicity);
	const float3 BaseColor = saturate(Material.BaseColor.rgb);
	const float3 F0 = lerp(0.04f, BaseColor, Metallic);
	const float4 SurfaceSpecular = IsPBR ? 0.f : GetMaterialSpecular(MatConstBuffer, MVOut.TexCoord);
	float3 FinalColor = 0.f;

	[loop]
	for (int i = 0; i < 16; i++)
	{
		const Light SceneLight = SceneLights[i];
		if (any(SceneLight.LightIntensity > 0.f))
		{
#if defined(EXTENDED_LIGHTING)
			if (SceneLight.LightType == RectLightType)
			{
				FinalColor += EvaluateRectLight(SceneLight, MVOut.WorldPosition.xyz, MatConstBuffer.MaterialType,
					ModelNormal, ViewDirection, MVOut.UTangent, BaseColor, Metallic, Roughness, F0, MatConstBuffer.Param0);
				continue;
			}
#endif
			float3 NormalizeLightDirection, Radiance;
			if (!GetAnalyticLightAtSurface(SceneLight, MVOut.WorldPosition.xyz, NormalizeLightDirection, Radiance))
			{
				continue;
			}

#if defined(EXTENDED_LIGHTING)
			if (MatConstBuffer.MaterialType == SubsurfaceSkinMaterial || MatConstBuffer.MaterialType == KajiyaKayMaterial)
			{
				const float3 Direct = EvaluateExtendedSurfaceDirect(MatConstBuffer.MaterialType, ModelNormal,
					ViewDirection, NormalizeLightDirection, MVOut.UTangent, BaseColor, Metallic, Roughness,
					F0, MatConstBuffer.Param0);
				if (any(Direct > 0.f))
				{
					FinalColor += Direct * Radiance * GetLightShadowFactor(SceneLight, MVOut.WorldPosition, ReceiverNormal);
				}
				continue;
			}
#endif
			if (IsPBR)
			{
				FinalColor += EvaluateShadowedPBRLight(SceneLight, MVOut.WorldPosition, ReceiverNormal,
					ModelNormal, ViewDirection, NormalizeLightDirection, Radiance, BaseColor, Metallic, Roughness, F0);
				continue;
			}

			float DotValue = 0.f;
			float4 Specular = SurfaceSpecular;
			//兰伯特
			if (MatConstBuffer.MaterialType == 0)
			{
				DotValue = pow(max(dot(ModelNormal, NormalizeLightDirection), 0.0),2.f);
			}
			//半兰伯特
			else if (MatConstBuffer.MaterialType == 1)
			{
				float DiffuseReflection = dot(ModelNormal, NormalizeLightDirection);
				DotValue = max((DiffuseReflection * 0.5f + 0.5f), 0.0);//[-1,1] => [0,1]
			}
			//phong
			else if (MatConstBuffer.MaterialType == 2)
			{
				float3 ReflectDirection = normalize(-reflect(NormalizeLightDirection, ModelNormal));

				DotValue = pow(max(dot(ModelNormal, NormalizeLightDirection), 0.0), 2.f);

				float MaterialShininess = 1.f - saturate(MatConstBuffer.MaterialRoughness);
				float M = MaterialShininess * 100.f;

				Specular *= saturate((M + 2.0f) * pow(max(dot(ViewDirection, ReflectDirection), 0.f), M) / 3.1415926);
			}
			//blinn-phong 
			else if (MatConstBuffer.MaterialType == 3)
			{
				float3 HalfDirection = SafeNormalize(ViewDirection + NormalizeLightDirection, ModelNormal);

				// guoyu:在半兰伯特漫反射上减去固定阈值，再平方压低暗部。
				DotValue = pow(max(0.0,(dot(ModelNormal, NormalizeLightDirection) * 0.5f + 0.5f) - 0.2f),2);

				float MaterialShininess = 1.f - saturate(MatConstBuffer.MaterialRoughness);
				float M = MaterialShininess * 100.f;

				Specular *= saturate((M + 2.0f) * pow(max(dot(HalfDirection, ModelNormal), 0.f), M) / 3.1415926);
			}
			else if (MatConstBuffer.MaterialType == 4)//Wrap 早期模拟皮肤的效果
			{

				float WrapValue = 2.6f;

				float DiffuseReflection = dot(ModelNormal, NormalizeLightDirection);
				DotValue = max((DiffuseReflection + WrapValue) / (1.f + WrapValue), 0.0);//[-1,1] => [0,1]
			}
			else if (MatConstBuffer.MaterialType == 5)//Minnaert 模拟月球和天鹅绒效果
			{

				float DotLight = pow(max(dot(ModelNormal, NormalizeLightDirection), 0.0), 2.f);
				float DotView = max(dot(ModelNormal, ViewDirection), 0.0);

				float MaterialShininess = 1.f - saturate(MatConstBuffer.MaterialRoughness);
				float M = MaterialShininess * 10.f;
				DotValue = saturate(DotLight * pow(DotLight * DotView, M));
			}
			else if (MatConstBuffer.MaterialType == 6)//Banded 卡通
			{
				if (i == 0)
				{
					//融入半兰伯特思想
					float DiffuseReflection = (dot(ModelNormal, NormalizeLightDirection) + 1.f) * 0.5f;

					float Layered = 4.f;

					DotValue = floor(DiffuseReflection * Layered) / Layered;
				}
			}
			else if (MatConstBuffer.MaterialType == 7)//Banded 卡通
			{
				if (i == 0)
				{
					float4 Color2 = { 245.f / 255.f,88.f / 255.f,.0f,1.f };

					//灯光点乘值
					float LightDotValue = dot(ModelNormal, NormalizeLightDirection);

					float DiffuseReflection = (LightDotValue + 1.f) * 0.5f;

					float Layered = 7.f;
					DotValue = floor(DiffuseReflection * Layered) / Layered;

					Material.BaseColor = lerp(Color2, Material.BaseColor, LightDotValue);
				}
			}
			else if (MatConstBuffer.MaterialType == 8)//最终 Banded 卡通
			{
				if (i == 0)
				{
					//融入半兰伯特思想
					float DiffuseReflection = (dot(ModelNormal, NormalizeLightDirection) + 1.f) * 0.5f;

					//分层思想
					float Layered = 4.f;
					DotValue = floor(DiffuseReflection * Layered) / Layered;

					//菲尼尔效果
					float3 F0 = { 0.05f,0.05f,0.05f };
					Specular.xyz = FresnelSchlickMethod(F0, ModelNormal, ViewDirection, 3).xyz;

					//反射
					float3 ReflectDirection = normalize(-reflect(NormalizeLightDirection, ModelNormal));

					//高光
					if (DotValue > 0.f)
					{
						float MaterialShininess = 1.f - saturate(MatConstBuffer.MaterialRoughness);
						float M = MaterialShininess * 60.f;

						Specular += saturate(pow(max(dot(ViewDirection, ReflectDirection), 0.f), M) / 0.0314f);
					}
				}
			}
			else if (MatConstBuffer.MaterialType == 9)// Back Light模型
			{
				//phong
				float3 ReflectDirection = normalize(-reflect(NormalizeLightDirection, ModelNormal));

				//wrap
				float WrapValue = 1.2f;
				float DiffuseReflection = dot(ModelNormal, NormalizeLightDirection);
				DotValue = max((DiffuseReflection + WrapValue) / (1.f + WrapValue), 0.0);//[-1,1] => [0,1]

				//高光
				if (DotValue > 0.f)
				{
					float MaterialShininess = 1.f - saturate(MatConstBuffer.MaterialRoughness);
					float M = MaterialShininess * 100.f;

					Specular = saturate(pow(max(dot(ViewDirection, ReflectDirection), 0.f), M));
				}

				//模拟透射效果
				float SSSValue = 1.3f;
				float TransmissionIntensity = 2.f;
				float TransmissionScope = 1.5f;

				float3 LightNormalizeValue = -SafeNormalize(ModelNormal * SSSValue + NormalizeLightDirection, ModelNormal);
				DotValue = DotValue + pow(saturate(dot(LightNormalizeValue, ViewDirection)), TransmissionScope) * TransmissionIntensity;
			}
			else if (MatConstBuffer.MaterialType == 11)//OrenNayar
			{

				float NormalLight = saturate(pow(max(dot(ModelNormal, NormalizeLightDirection), 0.0), 2.f));//兰伯特
				float NormalView = saturate(dot(ModelNormal, ViewDirection));

				float Phiri =
					length(ViewDirection - ModelNormal * NormalView) +
					length(NormalizeLightDirection - ModelNormal * NormalLight);

				float ACosNormalView = acos(NormalView);//[0,1]
				float ACosNormalLight = acos(NormalLight);

				float Alpha = max(ACosNormalView, ACosNormalLight);
				float Beta = min(ACosNormalView, ACosNormalLight);

				float MyRoughness = pow(MatConstBuffer.MaterialRoughness, 2);

				float A = 1 - 0.5f * (MyRoughness / (MyRoughness + 0.33f));
				float B = 0.45f * (MyRoughness / (MyRoughness + 0.09f));

				DotValue = NormalLight * (A + B * max(0, Phiri) * sin(Alpha) * tan(Beta));
			}
			else if (MatConstBuffer.MaterialType == 15)//透明物体
			{
			}
			//菲尼尔
			else if (MatConstBuffer.MaterialType == 100)
			{
				//另一种菲尼尔方法
				DotValue = pow(1.f - max(dot(ModelNormal, ViewDirection), 0.0), 2.f);

				//Schlick 菲尼尔方法
			}

			if (DotValue > 0.f)
			{
			const float ShadowFactor = GetLightShadowFactor(SceneLight, MVOut.WorldPosition, ReceiverNormal);
				FinalColor += max(Material.BaseColor.rgb + saturate(Specular.rgb), 0.f) * Radiance * DotValue * ShadowFactor;
			}
		}
	}

	// 直射光使用各自的阴影，屏幕空间遮蔽衰减间接光。
	if (IsPBR)
	{
		FinalColor += EvaluatePBRIndirectLight(MVOut.WorldPosition.xyz, ModelNormal, ViewDirection,
			BaseColor, Metallic, Roughness, F0, AmbientAccessibility);
	}
	else
	{
		const float3 SkyDiffuse = SampleSkyDiffuse(ModelNormal, GetSkyMaxMip()) * SkyLightIntensity;
		FinalColor += Material.BaseColor.rgb * SkyDiffuse * AmbientAccessibility;
	}
	MVOut.Color = float4(FinalColor, Material.BaseColor.a);

	switch (MatConstBuffer.MaterialType)
	{
		case 2:
		case 3:
		case 9:	
		{
			//计算反射
			float3 ReflectionColor = GetReflectionColor(MatConstBuffer, ModelNormal, MVOut.WorldPosition.xyz);
			MVOut.Color.xyz += ReflectionColor;
			break;
		}
		case 15: //透明杯子
		{
			//先计算折射
			float3 NewRefract = GetRefract(ModelNormal, MVOut.WorldPosition.xyz, MatConstBuffer.Refraction);
			float3 SampleRefractColor = GetReflectionSampleColor(ModelNormal, NewRefract);

			//计算反射
			float3 NewReflect = GetReflect(ModelNormal, MVOut.WorldPosition.xyz);
			float3 SampleReflectionColor = GetReflectionSampleColor(ModelNormal, NewReflect);
			
			//算A通道
			float Shininess = GetShininess(MatConstBuffer);
			float3 FresnelFactor = FresnelSchlickFactor(MatConstBuffer, ModelNormal, ViewDirection);

			float3 Color = lerp(SampleRefractColor , SampleReflectionColor, pow(Shininess * FresnelFactor,2));

			MVOut.Color.xyz += Color;
			break;
		}
	}

	if (MatConstBuffer.MaterialType == 15)
	{
		//透明的
		MVOut.Color.a = MatConstBuffer.Transparency;
	}
	else
	{
		//透明的
		MVOut.Color.a = Material.BaseColor.a;
	}
	
	return ShadeSurfaceFog(MVOut.Color, MVOut.WorldPosition.xyz);
}

#include "DeferredLighting.hlsl"
