#include "GeometryMap.h"
#include "../../../Buffer/ConstructBuffer.h"
#include "../../../../../Mesh/Core/ObjectTransformation.h"
#include "../../../../../Core/Viewport/ViewportTransformation.h"
#include "../../../../../Mesh/Core/Mesh.h"
#include "../../../../../Mesh/Core/MeshManage.h"
#include "../../../../../Mesh/Core/Material/MaterialConstantBuffer.h"
#include "../../../../../Component/Light/Core/LightConstantBuffer.h"
#include "../../../../../Component/Light/SpotLightComponent.h"
#include "../../../../../Component/Sky/FogComponent.h"
#include "../../../../../Mesh/Core/Material/Material.h"
#include "../../../../../Component/Mesh/Core/MeshComponent.h"
#include "../../../../../Manage/LightManage.h"
#include "../../../../../Component/Light/Core/LightComponent.h"
#include "../../../RenderingTextureResourcesUpdate.h"
#include "../RenderLayer/RenderLayerManage.h"
#include "../RenderingPipeline.h"
#include "Core/AssetPackage.h"
#include "Core/ImportedAsset.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include "../../../../../Component/Sky/SkyConstantBuffer.h"
#include "../../../../../Component/Mesh/SkinnedMeshComponent.h"
#include "../../../../../Mesh/Core/SkinnedTransformation.h"
#include "../../../../../Actor/Sky/Sky.h"
#include "../../../../../Actor/Sky/Fog.h"
#include "../../../../../Core/World.h"
#include "../../../../../Config/EngineRenderConfig.h"
#include "../../../../../Component/Light/RectLightComponent.h"
#include "../../../../../Core/IndoorBakeRecipe.h"

namespace
{
	struct FEnvironmentLightingAsset
	{
		const wchar_t* Filename;
		DXGI_FORMAT Format;
		bool bCube;
		bool bMipChain;
	};

	constexpr const wchar_t* EnvironmentLightingDirectory = L"Lighting";
	constexpr const char* DefaultEnvironmentCube = "x1_CubeMap";
	constexpr FEnvironmentLightingAsset EnvironmentLightingAssets[] = {
		{ L"SkyIrradiance_CubeMap.dds", DXGI_FORMAT_R16G16B16A16_FLOAT, true, false },
		{ L"SkySpecular_CubeMap.dds", DXGI_FORMAT_R16G16B16A16_FLOAT, true, true },
		{ L"EnvironmentBRDF.dds", DXGI_FORMAT_R16G16_FLOAT, false, false },
	};
}

FGeometryMap::FGeometryMap(FRenderLayerManage& InRenderLayer)
	: RenderLayer(InRenderLayer)
{
	for (int i = 0; i < ERenderingMeshType::MAX_TYPE; i++)
	{
		Geometrys.try_emplace(i, *this);
	}

	RenderingTexture2DResources = std::make_shared<FRenderingTextureResourcesUpdate>();
	RenderingTexture2DResources->SetViewDimension(D3D12_SRV_DIMENSION_TEXTURE2D);

	RenderingCubeMapResources = std::make_shared<FRenderingTextureResourcesUpdate>();
	RenderingCubeMapResources->SetViewDimension(D3D12_SRV_DIMENSION_TEXTURECUBE);

	Fog = NULL;
}

void FGeometryMap::PreDraw(float DeltaTime)
{
	RejectedIndoorBounceTexture = {};
	const auto* Config = FEngineRenderConfig::GetRenderConfig();
	if (LoadedIndoorBakeRevision != Config->IndoorBakeRevision)
	{
		LoadedIndoorBakeRevision = Config->IndoorBakeRevision;
		if (!Config->IndoorBouncePath.empty() && LoadIndoorBounce(Config->IndoorBouncePath, true))
		{
			// The previous frame has completed. Replace SRVs before recording draws that use them.
			BuildEnvironmentLightingDescriptors();
		}
	}
	DescriptorHeap.PreDraw(DeltaTime);
}

void FGeometryMap::Draw(float DeltaTime)
{
	//渲染视口

	//绘制灯光
	DrawLight(DeltaTime);

	//绘制贴图
	Draw2DTexture(DeltaTime);

	//绘制立方体贴图
	DrawCubeMapTexture(DeltaTime);

	//绘制材质
	DrawMaterial(DeltaTime);

	//绘制雾气
	DrawFog(DeltaTime);
}

void FGeometryMap::PostDraw(float DeltaTime)
{

}

void FGeometryMap::OnResize(int InWidth, int InHeight)
{
}

void FGeometryMap::UpdateCalculations(float DeltaTime, const FViewportInfo& ViewportInfo)
{
	UpdateMaterialShaderResourceView(DeltaTime, ViewportInfo);

	//更新灯
	UpdateLight(DeltaTime, ViewportInfo);

	//更新视口
	UpdateViewportConstants(DeltaTime, ViewportInfo, 0);

	UpdateFog(DeltaTime, ViewportInfo);

	UpdateSkinned(DeltaTime);

}

void FGeometryMap::UpdateViewportConstants(float DeltaTime, const FViewportInfo& ViewportInfo, UINT InConstantBufferOffset)
{
	XMMATRIX ViewMatrix = XMLoadFloat4x4(&ViewportInfo.ViewMatrix);
	XMMATRIX ProjectMatrix = XMLoadFloat4x4(&ViewportInfo.ProjectMatrix);
	XMMATRIX ViewProject = XMMatrixMultiply(ViewMatrix, ProjectMatrix);

	XMMATRIX HalfLambert(
		0.5f, 0.0f, 0.0f, 0.0f,
		0.0f, -0.5f, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f, 0.0f,
		0.5f, 0.5f, 0.0f, 1.0f);

	XMMATRIX TexViewProjectionMatrix = XMMatrixMultiply(ViewProject, HalfLambert);

	FViewportTransformation ViewportTransformation;
	XMStoreFloat4x4(&ViewportTransformation.ViewProjectionMatrix, XMMatrixTranspose(ViewProject));
	XMStoreFloat4x4(&ViewportTransformation.TexViewProjectionMatrix, XMMatrixTranspose(TexViewProjectionMatrix));

	//拿到视口位置
	ViewportTransformation.ViewportPosition = ViewportInfo.ViewPosition;

	ViewportConstantBufferViews.Update(InConstantBufferOffset, &ViewportTransformation);
}

void FGeometryMap::UpdateMaterialShaderResourceView(float DeltaTime, const FViewportInfo& ViewportInfo)
{
	FMaterialConstantBuffer MaterialConstantBuffer;
	for (size_t i = 0; i < Materials.size(); i++)
	{
		//变换材质
		if (CMaterial* InMaterial = Materials[i])
		{
			if (InMaterial->IsDirty())
			{
				//BaseColor
				MaterialConstantBuffer.BaseColor = EngineMath::ToFloat4(InMaterial->GetBaseColor());

				//高光颜色
				MaterialConstantBuffer.SpecularColor = EngineMath::ToFloat3(InMaterial->GetSpecularColor());

				//粗糙度
				MaterialConstantBuffer.Roughness = InMaterial->GetRoughness();

				//折射率
				MaterialConstantBuffer.Refraction = InMaterial->GetRefractiveValue();

				//类型输入
				MaterialConstantBuffer.MaterialType = InMaterial->GetMaterialType();

				//F0输入
				fvector_3d F0 = InMaterial->GetFresnelF0();
				MaterialConstantBuffer.FresnelF0 = XMFLOAT3(F0.x, F0.y, F0.z);

				//透明度
				MaterialConstantBuffer.Transparency = InMaterial->GetTransparency();

				//金属度
				MaterialConstantBuffer.Metallicity = EngineMath::ToFloat3(InMaterial->GetMetallicity());

				//外部资源导入
				{
					MaterialConstantBuffer.BaseColorNeedsSrgbDecode = 0;
					if (auto BaseColorTextureResourcesPtr = FindRenderingTexture(InMaterial->GetBaseColorIndexKey()))
					{
						MaterialConstantBuffer.BaseColorIndex = (*BaseColorTextureResourcesPtr)->RenderingTextureID;
						MaterialConstantBuffer.BaseColorNeedsSrgbDecode = FMaterialConstantBuffer::NeedsSrgbDecode(
							(*BaseColorTextureResourcesPtr)->Data->GetDesc().Format);
					}
					else
					{
						MaterialConstantBuffer.BaseColorIndex = -1;
					}

					//法线
					if (auto NormalTextureResourcesPtr = FindRenderingTexture(InMaterial->GetNormalIndexKey()))
					{
						MaterialConstantBuffer.NormalIndex = (*NormalTextureResourcesPtr)->RenderingTextureID;
					}
					else
					{
						MaterialConstantBuffer.NormalIndex = -1;
					}


					//高光
					if (auto SpecularTextureResourcesPtr = FindRenderingTexture(InMaterial->GetSpecularKey()))
					{
						MaterialConstantBuffer.SpecularIndex = (*SpecularTextureResourcesPtr)->RenderingTextureID;
					}
					else
					{
						MaterialConstantBuffer.SpecularIndex = -1;
					}
				}

				//材质矩阵
				XMMATRIX MaterialTransform = XMLoadFloat4x4(&InMaterial->GetMaterialTransform());
				XMStoreFloat4x4(&MaterialConstantBuffer.TransformInformation,
					XMMatrixTranspose(MaterialTransform));

				InMaterial->SetDirty(false);

				//自定义项
				//float
				MaterialConstantBuffer.Param0 = InMaterial->GetFloatParam(0);
				MaterialConstantBuffer.Param1 = InMaterial->GetFloatParam(1);
				MaterialConstantBuffer.Param2 = InMaterial->GetFloatParam(2);

				MaterialConstantBufferViews.Update(InMaterial->GetMaterialIndex(), &MaterialConstantBuffer);
			}
		}
	}
}

void FGeometryMap::UpdateLight(float DeltaTime, const FViewportInfo& ViewportInfo)
{
	FLightConstantBuffer LightConstantBuffer;
	VolumetricLightIndices.fill(static_cast<UINT>(std::size(LightConstantBuffer.SceneLights)));
	std::array<float, 2> VolumetricLightStrength{};
	DynamicShadowMap.BeginFrame();
	DynamicShadowCubeMap.BeginFrame();

	const auto& Lights = GetLightManage()->GetLights();
	const size_t Count = (std::min)(Lights.size(), std::size(LightConstantBuffer.SceneLights));
	for (size_t Index = 0; Index < Count; ++Index)
	{
		auto* Component = Lights[Index];
		if (!Component)
		{
			continue;
		}

		FLight& Light = LightConstantBuffer.SceneLights[Index];
		const auto Intensity = Component->GetLightIntensity();
		Light.LightIntensity = XMFLOAT3(Intensity.x, Intensity.y, Intensity.z);
		Light.LightDirection = Component->GetForwardVector();
		Light.Position = Component->GetPosition();
		Light.LightType = Component->GetLightType();

		if (Light.LightType == ELightType::PointLight || Light.LightType == ELightType::SpotLight)
		{
			if (auto* Range = dynamic_cast<CRangeLightComponent*>(Component))
			{
				const float End = Range->GetEndAttenuation();
				const float Start = Range->GetStartAttenuation();
				Light.EndAttenuation = std::isfinite(End) ? (std::max)(0.f, End) : 0.f;
				Light.StartAttenuation = std::isfinite(Start) ? std::clamp(Start, 0.f, Light.EndAttenuation) : 0.f;
			}
		}

		if (auto* Spot = dynamic_cast<CSpotLightComponent*>(Component))
		{
			const float Outer = Spot->GetConicalOuterCorner();
			const float Inner = Spot->GetConicalInnerCorner();
			Light.ConicalOuterCorner = std::isfinite(Outer) ? XMConvertToRadians(std::clamp(Outer, 0.f, 89.f)) : 0.f;
			Light.ConicalInnerCorner = std::isfinite(Inner)
				? std::clamp(XMConvertToRadians(Inner), 0.f, Light.ConicalOuterCorner) : 0.f;
		}
		if (auto* Rect = dynamic_cast<CRectLightComponent*>(Component))
		{
			Light.ConicalInnerCorner = Rect->GetHalfWidth();
			Light.ConicalOuterCorner = Rect->GetHalfHeight();
			Light.EndAttenuation = Rect->GetEndAttenuation();
			Light.Padding = Rect->GetRollRadians();
		}

		// guoyu:先登记实际占用的阴影切片，再把同一索引交给该灯的像素着色器。
		if (Intensity.x > 0.f || Intensity.y > 0.f || Intensity.z > 0.f)
		{
			if (Light.LightType == ELightType::DirectionalLight || Light.LightType == ELightType::PointLight)
			{
				const size_t Slot = Light.LightType == ELightType::DirectionalLight ? 0 : 1;
				const float Strength = (std::max)({Light.LightIntensity.x, Light.LightIntensity.y, Light.LightIntensity.z});
				if (Strength > VolumetricLightStrength[Slot])
				{
					VolumetricLightIndices[Slot] = static_cast<UINT>(Index);
					VolumetricLightStrength[Slot] = Strength;
				}
			}
			if (Light.LightType == ELightType::PointLight)
			{
				DynamicShadowCubeMap.RegisterLight(DeltaTime, Light);
			}
			else if (Light.LightType == ELightType::DirectionalLight || Light.LightType == ELightType::SpotLight)
			{
				DynamicShadowMap.RegisterLight(DeltaTime, Light, ViewportInfo);
			}
		}
	}

	LightConstantBufferViews.Update(0, &LightConstantBuffer);
}

void FGeometryMap::UpdateFog(float DeltaTime, const FViewportInfo& ViewportInfo)
{
	//更新雾
	if (Fog)
	{
		if (Fog->IsDirty())
		{
			FFogConstantBuffer FogConstantBuffer;
			{
				fvector_color FogColor = Fog->GetFogColor();
				FogConstantBuffer.FogColor = XMFLOAT3(FogColor.r, FogColor.g, FogColor.b);

				FogConstantBuffer.FogStart = Fog->GetFogStart();
				FogConstantBuffer.FogRange = Fog->GetFogRange();
				FogConstantBuffer.FogHeight = Fog->GetFogHeight();
				FogConstantBuffer.FogTransparentCoefficient = Fog->GetFogTransparentCoefficient();
			}

			FogConstantBufferViews.Update(0, &FogConstantBuffer);

			Fog->SetDirty(false);
		}
	}
}

void FGeometryMap::UpdateSkinned(float DeltaTime)
{
	// guoyu:每帧在任何绘制通道之前采样一次，同一对象的所有绘制共享这份姿态。
	for (const auto& RenderingData : RenderingDatas)
	{
		if (RenderingData->SkinnedMeshObjectIndex < 0)
		{
			continue;
		}

		auto* SkinnedMeshComponent = static_cast<CSkinnedMeshComponent*>(RenderingData->Mesh);
		FSkinnedTransformation SkinnedTransformation;
		SkinnedMeshComponent->TickAnimation(DeltaTime, SkinnedTransformation);

		// guoyu:DirectXMath 使用行布局，写入着色器常量缓冲区前按列布局转置。
		for (XMFLOAT4X4& BoneTransform : SkinnedTransformation.BoneTransforms)
		{
			XMStoreFloat4x4(&BoneTransform, XMMatrixTranspose(XMLoadFloat4x4(&BoneTransform)));
		}

		SkinnedConstantBufferViews.Update(RenderingData->SkinnedMeshObjectIndex, &SkinnedTransformation);
	}
}

void FGeometryMap::BuildFog()
{
	const auto* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (auto* Actor : World->GetActors())
	{
		if (const auto* InFog = dynamic_cast<const GFog*>(Actor))
		{
			Fog = const_cast<CFogComponent*>(InFog->GetFogComponent());
			break;
		}
	}
}

void FGeometryMap::BuildShadow()
{
	DynamicShadowMap.Initialize(2048, 2048);
	DynamicShadowMap.BuildRenderTargetDescriptor();

	DynamicShadowCubeMap.BuildRenderTargetDescriptor();
	DynamicShadowCubeMap.BuildDepthStencil();
}

void FGeometryMap::BuildMesh(const size_t InMeshHash, CMeshComponent* InMesh, const FSkinnedMeshRenderingData& MeshData)
{
	int MeshIndex = (int)InMesh->GetMeshType();
	Geometrys.at(MeshIndex).BuildMesh(InMeshHash, InMesh, MeshData, MeshIndex);
}

void FGeometryMap::BuildDynamicReflectionMesh()
{
	for (const auto& Data : RenderingDatas)
	{
		auto* Mesh = Data->Mesh;
		if (Mesh && Mesh->IsDynamicReflection() &&
			std::find(DynamicReflectionMeshComponents.begin(), DynamicReflectionMeshComponents.end(), Mesh) ==
				DynamicReflectionMeshComponents.end())
		{
			DynamicReflectionMeshComponents.push_back(Mesh);
		}
	}
}

void FGeometryMap::BuildMesh(const size_t InMeshHash, CMeshComponent* InMesh, const FMeshRenderingData& MeshData)
{
	int MeshIndex = (int)InMesh->GetMeshType();
	Geometrys.at(MeshIndex).BuildMesh(InMeshHash, InMesh, MeshData, MeshIndex);
}

void FGeometryMap::DuplicateMesh(CMeshComponent* InMesh, std::shared_ptr<FRenderingData>& MeshData)
{
	int MeshIndex = (int)InMesh->GetMeshType();
	Geometrys.at(MeshIndex).DuplicateMesh(InMesh, MeshData, MeshIndex);
}

bool FGeometryMap::FindMeshRenderingDataByHash(const size_t& InHash, std::shared_ptr<FRenderingData>& MeshData, int InRenderLayerIndex)
{
	for (auto& Tmp : Geometrys)
	{
		if (Tmp.second.FindMeshRenderingDataByHash(InHash, MeshData, InRenderLayerIndex))
		{
			return true;
		}
	}

	return false;
}

void FGeometryMap::LoadTexture()
{
	namespace fs = std::filesystem;
	const fs::path ContentPath(FEnginePathHelper::GetEngineContentPath());
	std::error_code Error;
	for (fs::recursive_directory_iterator File(ContentPath, fs::directory_options::skip_permission_denied, Error), End;
		!Error && File != End; File.increment(Error))
	{
		const fs::path& Path = File->path();
		const DWORD Attributes = GetFileAttributesW(Path.c_str());
		if (Attributes == INVALID_FILE_ATTRIBUTES || (Attributes & FILE_ATTRIBUTE_REPARSE_POINT))
		{
			File.disable_recursion_pending();
			continue;
		}
		if (Attributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			// 引擎预计算光照使用独立描述符，不占用用户材质和天空贴图资源表。
			if (Path.parent_path() == ContentPath && _wcsicmp(Path.filename().c_str(), EnvironmentLightingDirectory) == 0)
			{
				File.disable_recursion_pending();
			}
			continue;
		}

		const auto Extension = Path.extension();
		if (_wcsicmp(Extension.c_str(), L".dds") == 0)
		{
			const std::wstring Name = Path.stem().native();
			const std::wstring Suffix = L"_cubemap";
			const bool bIsCube = Name.size() >= Suffix.size() &&
				_wcsicmp(Name.c_str() + Name.size() - Suffix.size(), Suffix.c_str()) == 0;
			auto& Registry = bIsCube ? RenderingCubeMapResources : RenderingTexture2DResources;
			Registry->LoadTextureResources(Path.generic_wstring());
		}
		else if (_wcsicmp(Extension.c_str(), CAssetPackage::FileExtension) == 0 &&
			ImportedAsset::GetType(Path) == ImportedAsset::EType::Dds)
		{
			std::vector<uint8_t> Payload;
			bool bIsCube = false;
			if (!ImportedAsset::Read(Path, ImportedAsset::EType::Dds, Payload) ||
				!DirectX::ValidateDDSTextureData(Payload.data(), Payload.size(), bIsCube))
			{
				Engine_Log_Warning("Invalid DDS asset: %ls", Path.c_str());
				continue;
			}
			auto& Registry = bIsCube ? RenderingCubeMapResources : RenderingTexture2DResources;
			const auto RelativePath = Path.lexically_relative(ContentPath).generic_wstring();
			if (!Registry->LoadImportedTexture(Path.generic_wstring(), RelativePath, Payload))
			{
				Engine_Log_Warning("Could not load DDS asset: %ls", Path.c_str());
			}
		}
	}
	if (Error)
	{
		Engine_Log_Warning("Could not scan textures under: %ls", ContentPath.c_str());
	}
	if (!RenderingCubeMapResources->FindRenderingTexture(DefaultEnvironmentCube))
	{
		const auto DefaultCubePath = fs::path(FEnginePathHelper::GetEngineBuiltinContentPath()) / L"Texture/x1_CubeMap.dds";
		RenderingCubeMapResources->LoadTextureResources(DefaultCubePath.generic_wstring());
	}
	const auto LightingPath = ContentPath / EnvironmentLightingDirectory;
	LoadEnvironmentLighting(LightingPath, DefaultEnvironmentCube);
	std::error_code ProfileError;
	for (fs::directory_iterator Entry(LightingPath / L"Skies", ProfileError), End;
		!ProfileError && Entry != End && EnvironmentLightingSets.size() < 16; Entry.increment(ProfileError))
	{
		if (!Entry->is_directory(ProfileError))
		{
			continue;
		}
		std::ifstream Manifest(Entry->path() / L"sky-key.txt");
		std::string SkyKey;
		if (std::getline(Manifest, SkyKey) && !SkyKey.empty() && SkyKey.size() < 512 &&
			RenderingCubeMapResources->FindRenderingTexture(SkyKey) &&
			std::none_of(EnvironmentLightingSets.begin(), EnvironmentLightingSets.end(),
				[&](const auto& Set) { return Set.SkyKey == SkyKey; }))
		{
			LoadEnvironmentLighting(Entry->path(), SkyKey);
		}
	}
	LoadLocalReflectionProbes(LightingPath / L"Probes");
	const auto* Config = FEngineRenderConfig::GetRenderConfig();
	LoadedIndoorBakeRevision = Config->IndoorBakeRevision;
	if (Config->bIndoorLightingScene && (!Config->IndoorBouncePath.empty() || Config->bUseBuiltInIndoorBounce))
	{
		const bool bAuthored = !Config->IndoorBouncePath.empty();
		const auto BuiltInName = Config->bUseAlternateIndoorLayout
			? L"IndoorAlternateBounce.dds" : L"IndoorCornerBounce.dds";
		LoadIndoorBounce(bAuthored ? Config->IndoorBouncePath : LightingPath / BuiltInName, bAuthored);
	}
}

void FGeometryMap::LoadEnvironmentLighting(const std::filesystem::path& Directory, const std::string& SkyKey)
{
	FEnvironmentLightingSet Set;
	Set.SkyKey = SkyKey;
	static_assert(std::tuple_size_v<decltype(Set.Textures)> == std::size(EnvironmentLightingAssets));
	auto Device = GetD3D12Device();
	auto CommandList = GetGraphicsCommandList();
	for (size_t Index = 0; Index < Set.Textures.size(); ++Index)
	{
		const auto& Asset = EnvironmentLightingAssets[Index];
		auto& Resource = Set.Textures[Index];
		const auto Filename = Directory / Asset.Filename;
		const HRESULT Result = CreateDDSTextureFromFile12(Device.Get(), CommandList.Get(),
			Filename.c_str(), Resource.Texture, Resource.UploadBuffer);
		if (SUCCEEDED(Result) && Resource.Texture)
		{
			const auto Desc = Resource.Texture->GetDesc();
			Resource.bValid = Desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D &&
				Desc.Format == Asset.Format && Desc.Width > 1 && Desc.Width == Desc.Height &&
				Desc.DepthOrArraySize == (Asset.bCube ? 6 : 1) &&
				(Asset.bMipChain ? Desc.MipLevels > 1 : Desc.MipLevels == 1);
		}
		if (!Resource.bValid)
		{
			Engine_Log_Warning("Precomputed environment lighting texture is unavailable: %ls", Filename.c_str());
		}
	}
	Set.bReady = std::all_of(Set.Textures.begin(), Set.Textures.end(),
		[](const auto& Resource) { return Resource.bValid; });
	EnvironmentLightingSets.push_back(std::move(Set));
}

void FGeometryMap::LoadLocalReflectionProbes(const std::filesystem::path& Directory)
{
	for (size_t Index = 0; Index < LocalReflectionTextures.size(); ++Index)
	{
		const auto ProbePath = Directory / std::to_wstring(Index);
		std::ifstream Manifest(ProbePath / L"probe.txt");
		XMFLOAT4 Bounds{};
		if (!(Manifest >> Bounds.x >> Bounds.y >> Bounds.z >> Bounds.w) ||
			!std::isfinite(Bounds.x) || !std::isfinite(Bounds.y) || !std::isfinite(Bounds.z) ||
			!std::isfinite(Bounds.w) || Bounds.w <= 0.f)
		{
			continue;
		}
		auto& Probe = LocalReflectionTextures[Index];
		const auto Filename = ProbePath / L"SkySpecular_CubeMap.dds";
		const HRESULT Result = CreateDDSTextureFromFile12(GetD3D12Device().Get(), GetGraphicsCommandList().Get(),
			Filename.c_str(), Probe.Texture, Probe.UploadBuffer);
		if (SUCCEEDED(Result) && Probe.Texture)
		{
			const auto Desc = Probe.Texture->GetDesc();
			Probe.bValid = Desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D &&
				Desc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT && Desc.Width == Desc.Height &&
				Desc.DepthOrArraySize == 6 && Desc.MipLevels > 1;
		}
		if (Probe.bValid)
		{
			LocalReflectionBounds[Index] = Bounds;
		}
		else
		{
			Engine_Log_Warning("Local reflection probe texture is unavailable: %ls", Filename.c_str());
		}
	}
}

bool FGeometryMap::LoadIndoorBounce(const std::filesystem::path& Filename, bool bValidateScene)
{
	FIndoorBakeBounds Bounds;
	const bool bReadBounds = bValidateScene || Filename.filename() == L"IndoorAlternateBounce.dds";
	if (bValidateScene)
	{
		std::string Error;
		const auto* World = GetWorld();
		if (!World || !FIndoorBakeRecipe::ValidateBundle(*World, Filename, Bounds, Error))
		{
			Engine_Log_Warning("Indoor bounce does not match the current scene: %s", Error.c_str());
			return false;
		}
	}
	else if (bReadBounds)
	{
		std::string Error;
		if (!FIndoorBakeRecipe::ReadBundleBounds(Filename, Bounds, Error))
		{
			Engine_Log_Warning("Indoor bounce bounds are unavailable: %s", Error.c_str());
			return false;
		}
	}

	FEnvironmentLightingTexture Candidate;
	auto Device = GetD3D12Device();
	auto CommandList = GetGraphicsCommandList();
	const HRESULT Result = CreateDDSTextureFromFile12(Device.Get(), CommandList.Get(), Filename.c_str(),
		Candidate.Texture, Candidate.UploadBuffer, 0, nullptr, /*bAllowVolume=*/true);
	if (SUCCEEDED(Result) && Candidate.Texture)
	{
		const auto Desc = Candidate.Texture->GetDesc();
		// Each of the six normal directions occupies 28 adjacent depth slices.
		Candidate.bValid = Desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D &&
			Desc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT && Desc.Width == 28 && Desc.Height == 16 &&
			Desc.DepthOrArraySize == 6 * 28 && Desc.MipLevels == 1;
	}
	if (!Candidate.bValid)
	{
		// An upload may already be recorded. Keep a validly created allocation until the next fence.
		RejectedIndoorBounceTexture = std::move(Candidate);
		Engine_Log_Warning("Indoor bounce lighting texture is unavailable: %ls", Filename.c_str());
		return false;
	}
	IndoorBounceTexture = std::move(Candidate);
	if (bReadBounds)
	{
		IndoorBounceMin = Bounds.Min;
		IndoorBounceMax = Bounds.Max;
	}
	return true;
}

void FGeometryMap::Build()
{
	//构建模型
	for (auto& Tmp : Geometrys)
	{
		Tmp.second.Build(Tmp.first);
	}
}

void FGeometryMap::BuildDescriptorHeap(UINT DeferredDescriptorCount)
{
	DeferredDescriptors = DeferredDescriptorCount;
	//+1摄像机
	DescriptorHeap.Build(
		GetDrawTexture2DResourcesNumber() + //Texture2D
		GetDrawCubeMapResourcesNumber() + //静态Cube贴图 背景 天空球
		1 + //动态Cube贴图 反射
		1 + //Shadow 直射灯 聚光灯 Shadow
		1 + //ShadowCubeMap 点光源的 Shadow
		1 + //法线
		1 + //深度
		1 + //Noise图
		1 + //SSAO
		static_cast<UINT>(EnvironmentLightingSets.size()) * EnvironmentDescriptorStride +
		1 + DeferredDescriptors); //双边模糊和延迟渲染纹理
}

void FGeometryMap::BuildMeshConstantBuffer()
{
	//创建常量缓冲区
	// A Level can have no meshes. D3D12 buffer resources still require a nonzero size.
	MeshConstantBufferViews.CreateConstant(sizeof(FObjectTransformation), (std::max)(1u, GetDrawMeshObjectNumber()));

}

void FGeometryMap::BuildFogConstantBuffer()
{
	//创建常量缓冲区
	FogConstantBufferViews.CreateConstant(sizeof(FFogConstantBuffer), 1);
}

void FGeometryMap::BuildMaterialShaderResourceView()
{
	//收集材质
	//正真更新Shader-Index
	for (auto& InData : RenderingDatas)
	{
		if (auto InMaterials = InData->Mesh->GetMaterials())
		{
			for (size_t j = 0; j < InMaterials->size(); j++)
			{
				//做ShaderIndex所有
				(*InMaterials)[j]->SetMaterialIndex(Materials.size());

				Materials.push_back((*InMaterials)[j]);
			}
		}
	}

	//创建常量缓冲区
	MaterialConstantBufferViews.CreateConstant(
		sizeof(FMaterialConstantBuffer),
		(std::max)(1u, GetDrawMaterialObjectNumber()),
		false);
}

void FGeometryMap::BuildLightConstantBuffer()
{
	//创建常量缓冲区
	LightConstantBufferViews.CreateConstant(sizeof(FLightConstantBuffer), GetDrawLightObjectNumber());

}

void FGeometryMap::BuildSkinnedMeshConstantBuffer()
{
	int SkinnedMeshCount = 0;
	for (const auto& RenderingData : RenderingDatas)
	{
		if (dynamic_cast<CSkinnedMeshComponent*>(RenderingData->Mesh))
		{
			RenderingData->SkinnedMeshObjectIndex = SkinnedMeshCount++;
		}
	}

	if (SkinnedMeshCount > 0)
	{
		SkinnedConstantBufferViews.CreateConstant(sizeof(FSkinnedTransformation), SkinnedMeshCount);
	}
}

UINT FGeometryMap::GetDrawMeshObjectNumber()
{
	return MeshObjectCount;
}

UINT FGeometryMap::GetDrawMaterialObjectNumber()
{
	return Materials.size();
}

UINT FGeometryMap::GetDrawLightObjectNumber()
{
	return 1;
}

UINT FGeometryMap::GetDrawTexture2DResourcesNumber()
{
	return (std::max)(1u, RenderingTexture2DResources->Size());
}

UINT FGeometryMap::GetDrawCubeMapResourcesNumber()
{
	return (std::max)(1u, RenderingCubeMapResources->Size());
}

UINT FGeometryMap::GetDynamicReflectionViewportNum()
{
	return DynamicReflectionMeshComponents.size() * 6;
}

void FGeometryMap::BuildTextureConstantBuffer()
{
	//构建Texture2D
	RenderingTexture2DResources->BuildTextureConstantBuffer(
		DescriptorHeap.GetHeap(), 0);//视口

	//构建CubeMap
	RenderingCubeMapResources->BuildTextureConstantBuffer(
		DescriptorHeap.GetHeap(),
		GetDrawTexture2DResourcesNumber());//视口
	if (const auto* DefaultCube = RenderingCubeMapResources->FindRenderingTexture(DefaultEnvironmentCube))
	{
		DefaultEnvironmentCubeIndex = (*DefaultCube)->RenderingTextureID;
	}
	for (auto& Set : EnvironmentLightingSets)
	{
		if (const auto* Cube = RenderingCubeMapResources->FindRenderingTexture(Set.SkyKey))
		{
			Set.CubeIndex = (*Cube)->RenderingTextureID;
		}
	}
	BuildEnvironmentLightingDescriptors();
}

UINT FGeometryMap::GetEnvironmentLightingDescriptorIndex() const
{
	return GetDeferredDescriptorIndex() - static_cast<UINT>(EnvironmentLightingSets.size()) * EnvironmentDescriptorStride;
}

UINT FGeometryMap::GetDeferredDescriptorIndex() const
{
	return GetHeap()->GetDesc().NumDescriptors - DeferredDescriptors;
}

void FGeometryMap::BuildEnvironmentLightingDescriptors()
{
	auto Device = GetD3D12Device();
	const UINT Increment = GetDescriptorHandleIncrementSizeByCBV_SRV_UAV();
	CD3DX12_CPU_DESCRIPTOR_HANDLE Handle(GetHeap()->GetCPUDescriptorHandleForHeapStart(),
		GetEnvironmentLightingDescriptorIndex(), Increment);
	const auto CreateCube = [&](const FEnvironmentLightingTexture& Resource)
	{
		D3D12_SHADER_RESOURCE_VIEW_DESC Desc{};
		Desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
		Desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		Desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
		Desc.TextureCube.MipLevels = Resource.bValid ? Resource.Texture->GetDesc().MipLevels : 1;
		Device->CreateShaderResourceView(Resource.bValid ? Resource.Texture.Get() : nullptr, &Desc, Handle);
		Handle.Offset(1, Increment);
	};

	D3D12_SHADER_RESOURCE_VIEW_DESC IndoorDesc{};
	IndoorDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	IndoorDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	IndoorDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE3D;
	IndoorDesc.Texture3D.MipLevels = 1;
	for (const auto& Set : EnvironmentLightingSets)
	{
		CreateCube(Set.Textures[0]);
		CreateCube(Set.Textures[1]);
		D3D12_SHADER_RESOURCE_VIEW_DESC BrdfDesc{};
		BrdfDesc.Format = DXGI_FORMAT_R16G16_FLOAT;
		BrdfDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		BrdfDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
		BrdfDesc.Texture2D.MipLevels = 1;
		const auto& Brdf = Set.Textures[2];
		Device->CreateShaderResourceView(Brdf.bValid ? Brdf.Texture.Get() : nullptr, &BrdfDesc, Handle);
		Handle.Offset(1, Increment);
		Device->CreateShaderResourceView(
			IndoorBounceTexture.bValid ? IndoorBounceTexture.Texture.Get() : nullptr, &IndoorDesc, Handle);
		Handle.Offset(1, Increment);
		for (const auto& Probe : LocalReflectionTextures)
		{
			CreateCube(Probe);
		}
	}
}

void FGeometryMap::BuildViewportConstantBufferView(UINT InViewportOffset)
{
	//创建常量缓冲区
	ViewportConstantBufferViews.CreateConstant(sizeof(FViewportTransformation),
		1 + //主视口 摄像机
		GetDynamicReflectionViewportNum() + //这个是动态反射的视口
		FDynamicShadowMap::MaxViews +
		FDynamicShadowCubeMap::MaxLights * FDynamicShadowCubeMap::FaceCount +
		InViewportOffset);

}

UINT FGeometryMap::GetDynamicReflectionMeshComponentsSize()
{
	return DynamicReflectionMeshComponents.size();
}

CMeshComponent* FGeometryMap::GetDynamicReflectionMeshComponents(int Index)
{
	return DynamicReflectionMeshComponents[Index];
}

UINT FGeometryMap::GetViewportConstantBufferByteSize()
{
	return ViewportConstantBufferViews.GetConstantBufferByteSize();
}

D3D12_GPU_VIRTUAL_ADDRESS FGeometryMap::GetViewportGPUVirtualAddress()
{
	return ViewportConstantBufferViews.GetBuffer()->GetGPUVirtualAddress();
}

bool FGeometryMap::IsStartUPFog()
{
	return Fog != NULL;
}

std::unique_ptr<FRenderingTexture>* FGeometryMap::FindRenderingTexture(const std::string& InKey)
{
	return RenderingTexture2DResources->FindRenderingTexture(InKey);
}

void FGeometryMap::DrawShadow(float DeltaTime)
{
	DynamicShadowMap.Draw(DeltaTime);
}

void FGeometryMap::DrawLight(float DeltaTime)
{

	GetGraphicsCommandList()->SetGraphicsRootConstantBufferView(
		Signature_Light,
		LightConstantBufferViews.GetBuffer()->GetGPUVirtualAddress());
}

void FGeometryMap::DrawViewport(float DeltaTime)
{

	GetGraphicsCommandList()->SetGraphicsRootConstantBufferView(
		Signature_Viewport,
		ViewportConstantBufferViews.GetBuffer()->GetGPUVirtualAddress());
}

void FGeometryMap::DrawMesh(float DeltaTime)
{

}

void FGeometryMap::DrawMaterial(float DeltaTime)
{
	GetGraphicsCommandList()->SetGraphicsRootShaderResourceView(
		Signature_Material,
		MaterialConstantBufferViews.GetBuffer()->GetGPUVirtualAddress());
}

void FGeometryMap::Draw2DTexture(float DeltaTime)
{
	UINT DescriptorOffset = GetDescriptorHandleIncrementSizeByCBV_SRV_UAV();

	auto DesHandle = CD3DX12_GPU_DESCRIPTOR_HANDLE(GetHeap()->GetGPUDescriptorHandleForHeapStart());
	DesHandle.Offset(0, DescriptorOffset);

	GetGraphicsCommandList()->SetGraphicsRootDescriptorTable(Signature_Texture2D, DesHandle);
}

void FGeometryMap::DrawCubeMapTexture(float DeltaTime)
{
	const auto* RenderConfig = FEngineRenderConfig::GetRenderConfig();
	UINT DescriptorOffset = GetDescriptorHandleIncrementSizeByCBV_SRV_UAV();

	auto DesHandle = CD3DX12_GPU_DESCRIPTOR_HANDLE(GetHeap()->GetGPUDescriptorHandleForHeapStart());
	UINT CubeIndex = DefaultEnvironmentCubeIndex == InvalidCubeIndex ? 0 : DefaultEnvironmentCubeIndex;
	if (RenderingCubeMapResources->Size() > 1)
	{
		// The sky material chooses the background cube and its original lighting fallback.
		if (auto* World = GetWorld())
		{
			for (auto* Actor : World->GetActors())
			{
				auto* Sky = dynamic_cast<GSky*>(Actor);
				auto* Materials = Sky ? Sky->GetMaterials() : nullptr;
				if (Materials && !Materials->empty() && Materials->front())
				{
					if (auto* Cube = RenderingCubeMapResources->FindRenderingTexture(Materials->front()->GetBaseColorIndexKey()))
					{
						CubeIndex = (*Cube)->RenderingTextureID;
						break;
					}
				}
			}
		}
	}
	if (!RenderConfig->SkyTextureKey.empty())
	{
		if (const auto* Selected = RenderingCubeMapResources->FindRenderingTexture(RenderConfig->SkyTextureKey))
		{
			CubeIndex = (*Selected)->RenderingTextureID;
		}
	}
	DesHandle.Offset(GetDrawTexture2DResourcesNumber() + CubeIndex, DescriptorOffset);

	auto CommandList = GetGraphicsCommandList();
	CommandList->SetGraphicsRootDescriptorTable(Signature_CubeMapTexture, DesHandle);
	const auto Set = std::find_if(EnvironmentLightingSets.begin(), EnvironmentLightingSets.end(),
		[CubeIndex](const auto& Entry) { return Entry.CubeIndex == CubeIndex && Entry.bReady; });
	const UINT UsePrecomputedEnvironment = Set != EnvironmentLightingSets.end();
	const UINT SetOffset = UsePrecomputedEnvironment
		? static_cast<UINT>(Set - EnvironmentLightingSets.begin()) * EnvironmentDescriptorStride : 0;
	const CD3DX12_GPU_DESCRIPTOR_HANDLE EnvironmentHandle(GetHeap()->GetGPUDescriptorHandleForHeapStart(),
		GetEnvironmentLightingDescriptorIndex() + SetOffset, DescriptorOffset);
	CommandList->SetGraphicsRootDescriptorTable(Signature_EnvironmentLighting, EnvironmentHandle);
	const struct
	{
		UINT UsePrecomputed;
		float SkyLightIntensity;
	} EnvironmentConstants = { UsePrecomputedEnvironment, RenderConfig->SkyLightIntensity };
	static_assert(sizeof(EnvironmentConstants) == 2 * sizeof(UINT));
	CommandList->SetGraphicsRoot32BitConstants(Signature_UsePrecomputedEnvironment, 2, &EnvironmentConstants, 0);
	const struct
	{
		UINT Enabled;
		XMFLOAT3 Min;
		XMFLOAT3 Max;
	} IndoorConstants = {
		IndoorBounceTexture.bValid && RenderConfig->bIndoorLightingScene && RenderConfig->bEnableIndoorBounce,
		IndoorBounceMin, IndoorBounceMax
	};
	static_assert(sizeof(IndoorConstants) == 7 * sizeof(UINT));
	CommandList->SetGraphicsRoot32BitConstants(Signature_UseIndoorBounce, 7, &IndoorConstants, 0);
	const UINT VolumetricSettings[] = {
		RenderConfig->bEnableVolumetricLighting, VolumetricLightIndices[0], VolumetricLightIndices[1]
	};
	CommandList->SetGraphicsRoot32BitConstants(Signature_UseVolumetricLighting, _countof(VolumetricSettings),
		VolumetricSettings, 0);
	const std::array<XMFLOAT4, 2> EmptyProbes{};
	CommandList->SetGraphicsRoot32BitConstants(Signature_LocalReflectionProbes, 8,
		RenderConfig->bEnableLocalReflectionProbes ? LocalReflectionBounds.data() : EmptyProbes.data(), 0);
}

void FGeometryMap::DrawFog(float DeltaTime)
{
	GetGraphicsCommandList()->SetGraphicsRootConstantBufferView(
		Signature_Fog,
		FogConstantBufferViews.GetBuffer()->GetGPUVirtualAddress());
}

void FGeometryMap::DrawSkinned(int InSkinnedIndex)
{
	int ConstantBufferByteSize = SkinnedConstantBufferViews.GetConstantBufferByteSize();
	
	D3D12_GPU_VIRTUAL_ADDRESS SkinnedAddress = 
		SkinnedConstantBufferViews.GetBuffer()->GetGPUVirtualAddress() +
		ConstantBufferByteSize * InSkinnedIndex;

	GetGraphicsCommandList()->SetGraphicsRootConstantBufferView(Signature_ObjectSkinned, SkinnedAddress);
}

void FGeometryMap::DrawEmptySkinned(float DeltaTime)
{
	GetGraphicsCommandList()->SetGraphicsRootConstantBufferView(Signature_ObjectSkinned,NULL);
}

bool FGeometry::HasRenderingDataForMesh(CMeshComponent* InKey)
{
	if (std::shared_ptr<FRenderLayer> InRenderLayer = Owner.RenderLayer.FindByRenderLayer((int)InKey->GetRenderLayerType()))
	{
		for (auto& Tmp : InRenderLayer->RenderDatas)
		{
			if (!Tmp.expired())
			{
				if (Tmp.lock()->Mesh == InKey)
				{
					return true;
				}
			}

		}
	}

	return false;
}

template<class T>
void FGeometry::DuplicateMesh_Interior(
	CMeshComponent* InMesh,
	std::shared_ptr<FRenderingData>& MeshData,
	FMeshData<T>& InMyRenderingData, 
	int InKey)
{
	if (std::shared_ptr<FRenderLayer> InRenderLayer = Owner.RenderLayer.FindByRenderLayer((int)InMesh->GetRenderLayerType()))
	{
		std::shared_ptr<FRenderingData> InRenderingData = std::make_shared<FRenderingData>();
		Owner.RenderingDatas.push_back(InRenderingData);

		InRenderLayer->RenderDatas.push_back(InRenderingData);

		//基础注册
		InRenderingData->VertexTotalxSize = MeshData->VertexTotalxSize;
		InRenderingData->IndexTotalSize = MeshData->IndexTotalSize;
		InRenderingData->Mesh = InMesh;
		InRenderingData->GeometryKey = InKey;
		InRenderingData->MeshHash = MeshData->MeshHash;
		InRenderingData->VertexOffsetPosition = MeshData->VertexOffsetPosition;
		InRenderingData->MeshRenderingData = &InMyRenderingData;
		InRenderingData->Bounds = MeshData->Bounds;
		InRenderingData->VertexTypeSize = MeshData->VertexTypeSize;

		DuplicateMeshRenderingSection(MeshData, InRenderingData);
	}
}

template<class T>
void FGeometry::BuildMesh_Interior(
	const size_t InMeshHash,
	CMeshComponent* InMesh,
	const FRenderContent<T>& MeshData,
	int InKey,
	FMeshData<T>& InMeshRenderingData, 
	std::function<void(std::shared_ptr<FRenderingData>)> InFun)
{
	//找到对应层级
	if (std::shared_ptr<FRenderLayer> InRenderLayer = Owner.RenderLayer.FindByRenderLayer((int)InMesh->GetRenderLayerType()))
	{
		auto& UniqueRenderingDatas = Owner.UniqueRenderingDatas;
		UniqueRenderingDatas.insert(std::make_pair(InMeshHash, std::make_shared<FRenderingData>()));
		std::shared_ptr<FRenderingData> InRenderingData = std::make_shared<FRenderingData>();
		Owner.RenderingDatas.push_back(InRenderingData);

		InRenderLayer->RenderDatas.push_back(InRenderingData);

		//计算AABB
		BuildBoundingBox(MeshData, InRenderingData->Bounds);
		
		//基础渲染数据注册
		InRenderingData->Mesh = InMesh;
		InRenderingData->MeshHash = InMeshHash;
		InRenderingData->GeometryKey = InKey;
		InRenderingData->MeshRenderingData = &InMeshRenderingData;
		InRenderingData->VertexOffsetPosition = InMeshRenderingData.VertexData.size();
		InRenderingData->VertexTypeSize = sizeof(T);//顶点的类型大小

		//构建Section
		BuildRenderingSection(MeshData, InRenderingData, InMeshRenderingData);

		//唯一数据的注册
		UniqueRenderingDatas[InMeshHash]->Mesh = InRenderingData->Mesh;
		UniqueRenderingDatas[InMeshHash]->MeshHash = InRenderingData->MeshHash;
		UniqueRenderingDatas[InMeshHash]->GeometryKey = InRenderingData->GeometryKey;
		UniqueRenderingDatas[InMeshHash]->Bounds = InRenderingData->Bounds;
		UniqueRenderingDatas[InMeshHash]->VertexOffsetPosition = InRenderingData->VertexOffsetPosition;
		UniqueRenderingDatas[InMeshHash]->VertexTypeSize = InRenderingData->VertexTypeSize;
		
		BuildUniqueRenderingSection(InRenderingData, UniqueRenderingDatas[InMeshHash]);

		//执行扩展的内容
		InFun(InRenderingData);
	}
}

template<class T>
void FGeometry::BuildBoundingBox(
	const FRenderContent<T>& MeshData,
	BoundingBox& OutBounds)
{
	//求AABB
	{
		fvector_3d MaxPoint = fvector_3d(-FLT_MAX);
		fvector_3d MinPoint = fvector_3d(+FLT_MAX);
		for (auto& Tmp : MeshData.Data.VertexData)
		{
			MinPoint.x = math_libray::Min(Tmp.Position.x, MinPoint.x);
			MinPoint.y = math_libray::Min(Tmp.Position.y, MinPoint.y);
			MinPoint.z = math_libray::Min(Tmp.Position.z, MinPoint.z);

			MaxPoint.x = math_libray::Max(Tmp.Position.x, MaxPoint.x);
			MaxPoint.y = math_libray::Max(Tmp.Position.y, MaxPoint.y);
			MaxPoint.z = math_libray::Max(Tmp.Position.z, MaxPoint.z);
		}

		XMFLOAT3 XMFMaxPoint = EngineMath::ToFloat3(MaxPoint);
		XMFLOAT3 XMFMinPoint = EngineMath::ToFloat3(MinPoint);

		XMVECTOR XMFMaxPointTOR = XMLoadFloat3(&XMFMaxPoint);
		XMVECTOR XMFMinPointTOR = XMLoadFloat3(&XMFMinPoint);

		XMStoreFloat3(&OutBounds.Center, (XMFMaxPointTOR + XMFMinPointTOR) * 0.5f);
		XMStoreFloat3(&OutBounds.Extents, (XMFMaxPointTOR - XMFMinPointTOR) * 0.5f);
	}
}

template<class T>
void FGeometry::BuildRenderingSection(
	const FRenderContent<T>& MeshData,
	std::shared_ptr<FRenderingData> InRenderingData,
	FMeshData<T>& InMeshRenderingData)
{
	if (InRenderingData)
	{
		UINT VertexOffsetPosition = InMeshRenderingData.VertexData.size();
		UINT IndexOffsetPosition = InMeshRenderingData.IndexData.size();
		for (auto& Tmp : MeshData.SectionDescribe)
		{
			InRenderingData->Sections.push_back(FRenderingDataSection());
			FRenderingDataSection& InSection = InRenderingData->Sections[
				InRenderingData->Sections.size() - 1];

			InSection.MeshObjectIndex = Owner.MeshObjectCount++;

			//每个Section的大小
			InSection.IndexSize = Tmp.IndexSize;
			InSection.VertexSize = Tmp.VertexSize;

			//材质ID
			InSection.MatrealIndex = Tmp.MatrealIndex;

			//记录index偏移位置
			InSection.IndexOffsetPosition = IndexOffsetPosition;
			IndexOffsetPosition += Tmp.IndexSize;

			//记录Vertex
			InSection.VertexOffsetPosition = VertexOffsetPosition;
			VertexOffsetPosition += Tmp.VertexSize;

			//收集总数
			InRenderingData->IndexTotalSize += Tmp.IndexSize;
			InRenderingData->VertexTotalxSize += Tmp.VertexSize;
		}

		//高效的插入
		//索引的合并
		InMeshRenderingData.IndexData.insert(
			InMeshRenderingData.IndexData.end(),
			MeshData.Data.IndexData.begin(),
			MeshData.Data.IndexData.end());

		//顶点的合并
		InMeshRenderingData.VertexData.insert(
			InMeshRenderingData.VertexData.end(),
			MeshData.Data.VertexData.begin(),
			MeshData.Data.VertexData.end());
	}
}

void FGeometry::BuildMesh(
	const size_t InMeshHash,
	CMeshComponent* InMesh,
	const FMeshRenderingData& MeshData,
	int InKey)
{
	BuildMesh_Interior(
	InMeshHash, 
	InMesh,
	MeshData,
	InKey,
	MeshRenderingData,
	[&](std::shared_ptr<FRenderingData> InRenderingData)
	{

	});
}

void FGeometry::BuildMesh(
	const size_t InMeshHash,
	CMeshComponent* InMesh, 
	const FSkinnedMeshRenderingData& SkinnedMeshData,
	int InKey)
{
	BuildMesh_Interior(
	InMeshHash,
	InMesh,
	SkinnedMeshData,
	InKey,
	SkinnedMeshRenderingData,
	[&](std::shared_ptr<FRenderingData> InRenderingData)
	{

	});
}

void FGeometry::DuplicateMesh(CMeshComponent* InMesh,std::shared_ptr<FRenderingData>& MeshData, int InKey)
{
	ERenderingMeshType MeshType = InMesh->GetMeshType();
	switch (MeshType)
	{
	case MESH_TYPE:
		DuplicateMesh_Interior(InMesh, MeshData, MeshRenderingData, InKey);
		break;
	case SKINNED_MESH_TYPE:
		DuplicateMesh_Interior(InMesh, MeshData, SkinnedMeshRenderingData, InKey);
		break;
	}
}

bool FGeometry::FindMeshRenderingDataByHash(const size_t& InHash, std::shared_ptr<FRenderingData>& MeshData, int InRenderLayerIndex)
{
	auto FindElement = Owner.UniqueRenderingDatas.find(InHash);
	if (FindElement != Owner.UniqueRenderingDatas.end())
	{
		MeshData = FindElement->second;

		return true;
	}

	return false;
}

void FGeometry::Build(int InType)
{
	UINT VertexSizeInBytes = 0;
	UINT IndexSizeInBytes = 0;

	void* VertexDataPtr = nullptr;
	void* IndexDataPtr = nullptr;

	if (GetRenderingDataInfo(
		(ERenderingMeshType)InType,
		VertexSizeInBytes,
		IndexSizeInBytes,
		VertexDataPtr,
		IndexDataPtr))
	{
		ANALYSIS_HRESULT(D3DCreateBlob(
			VertexSizeInBytes,
			&CPUVertexBufferPtr));

		memcpy(CPUVertexBufferPtr->GetBufferPointer(),
			VertexDataPtr, VertexSizeInBytes);

		ANALYSIS_HRESULT(D3DCreateBlob(
			IndexSizeInBytes,
			&CPUIndexBufferPtr));

		memcpy(CPUIndexBufferPtr->GetBufferPointer(),
			IndexDataPtr, IndexSizeInBytes);

		ConstructBuffer::FConstructBuffer ConstructBuffer;
		GPUVertexBufferPtr = ConstructBuffer.ConstructDefaultBuffer(
			VertexBufferTmpPtr,
			VertexDataPtr, VertexSizeInBytes);

		GPUIndexBufferPtr = ConstructBuffer.ConstructDefaultBuffer(
			IndexBufferTmpPtr,
			IndexDataPtr, IndexSizeInBytes);
	}
}

bool FGeometry::GetRenderingDataInfo(
	ERenderingMeshType InMeshType,
	UINT& VertexSizeInBytes, 
	UINT& IndexSizeInBytes, 
	void*& VertexDataPtr,
	void*& IndexDataPtr)
{
	VertexSizeInBytes = 0;
	IndexSizeInBytes = 0;

	switch (InMeshType)
	{
		case MESH_TYPE:
		{
			VertexSizeInBytes = MeshRenderingData.GetVertexSizeInBytes();
			IndexSizeInBytes = MeshRenderingData.GetIndexSizeInBytes();

			VertexDataPtr = MeshRenderingData.VertexData.data();
			IndexDataPtr = MeshRenderingData.IndexData.data();

			break;
		}
		case SKINNED_MESH_TYPE:
		{
			VertexSizeInBytes = SkinnedMeshRenderingData.GetVertexSizeInBytes();
			IndexSizeInBytes = SkinnedMeshRenderingData.GetIndexSizeInBytes();

			VertexDataPtr = SkinnedMeshRenderingData.VertexData.data();
			IndexDataPtr = SkinnedMeshRenderingData.IndexData.data();

			break;
		}
	}

	return VertexSizeInBytes != 0 && IndexSizeInBytes != 0;
}

D3D12_VERTEX_BUFFER_VIEW FGeometry::GetVertexBufferView(int InType)
{
	D3D12_VERTEX_BUFFER_VIEW VBV;
	VBV.BufferLocation = GPUVertexBufferPtr->GetGPUVirtualAddress();

	switch ((ERenderingMeshType)InType)
	{
		case MESH_TYPE:
		{
			VBV.SizeInBytes = MeshRenderingData.GetVertexSizeInBytes();
			VBV.StrideInBytes = sizeof(FVertex);
			break;
		}
		case SKINNED_MESH_TYPE:
		{
			VBV.SizeInBytes = SkinnedMeshRenderingData.GetVertexSizeInBytes();
			VBV.StrideInBytes = sizeof(FSkinnedVertex);
			break;
		}
	}

	return VBV;
}

D3D12_INDEX_BUFFER_VIEW FGeometry::GetIndexBufferView(int InType)
{
	D3D12_INDEX_BUFFER_VIEW IBV;
	IBV.BufferLocation = GPUIndexBufferPtr->GetGPUVirtualAddress();
	IBV.Format = DXGI_FORMAT_R16_UINT;

	switch ((ERenderingMeshType)InType)
	{
		case MESH_TYPE:
		{
			IBV.SizeInBytes = MeshRenderingData.GetIndexSizeInBytes();
			break;
		}
		case SKINNED_MESH_TYPE:
		{
			IBV.SizeInBytes = SkinnedMeshRenderingData.GetIndexSizeInBytes();
			break;
		}
	}

	return IBV;
}

void FGeometry::FindRenderingDatas(std::function<EFindValueType(std::shared_ptr<FRenderingData>&)> InFun)
{
	const auto* MeshManage = IDirectXDeviceInterfece{}.GetMeshManage();
	if (!MeshManage)
	{
		return;
	}
	for (auto& Data : MeshManage->GetRenderingPipeline()->GetGeometryMap().RenderingDatas)
	{
		if (InFun(Data) == EFindValueType::TYPE_COMPLETE)
		{
			break;
		}
	}
}

const std::vector<std::shared_ptr<FRenderingData>>& FGeometry::GetActiveRenderingDatas()
{
	static const std::vector<std::shared_ptr<FRenderingData>> Empty;
	const auto* MeshManage = IDirectXDeviceInterfece{}.GetMeshManage();
	return MeshManage ? MeshManage->GetRenderingPipeline()->GetGeometryMap().RenderingDatas : Empty;
}

void FGeometry::DuplicateMeshRenderingSection(
	const std::shared_ptr<FRenderingData>& MeshData,
	std::shared_ptr<FRenderingData>& InMeshRenderingData)
{
	for (auto& Tmp : MeshData->Sections)
	{
		InMeshRenderingData->Sections.push_back(FRenderingDataSection());
		FRenderingDataSection& MeshRendering = InMeshRenderingData->Sections[
			InMeshRenderingData->Sections.size() - 1];

		MeshRendering.MeshObjectIndex = Owner.MeshObjectCount++;

		MeshRendering.IndexSize = Tmp.IndexSize;
		MeshRendering.VertexSize = Tmp.VertexSize;

		MeshRendering.MatrealIndex = Tmp.MatrealIndex;

		MeshRendering.IndexOffsetPosition = Tmp.IndexOffsetPosition;
		MeshRendering.VertexOffsetPosition = Tmp.VertexOffsetPosition;
	}
}

void FGeometry::BuildUniqueRenderingSection(
	const std::shared_ptr<FRenderingData>& MeshData,
	std::shared_ptr<FRenderingData>& InMeshRenderingData)
{
	for (auto& Tmp : MeshData->Sections)
	{
		InMeshRenderingData->Sections.push_back(FRenderingDataSection());
		FRenderingDataSection& InUniqueSection = InMeshRenderingData->Sections[
			InMeshRenderingData->Sections.size() - 1];

		InUniqueSection.MeshObjectIndex = Tmp.MeshObjectIndex;

		InUniqueSection.IndexSize = Tmp.IndexSize;
		InUniqueSection.VertexSize = Tmp.VertexSize;

		InUniqueSection.MatrealIndex = Tmp.MatrealIndex;

		InUniqueSection.IndexOffsetPosition = Tmp.IndexOffsetPosition;
		InUniqueSection.VertexOffsetPosition = Tmp.VertexOffsetPosition;
	}
}

