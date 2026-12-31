#pragma once
#include "../../../../../Interface/DirectXDeviceInterfece.h"
#include "../../../../../Mesh/Core/MeshType.h"
#include "RenderingData.h"
#include "../DescriptorHeap/DirectXDescriptorHeap.h"
#include "../ConstantBuffer/ConstantBufferViews.h"
#include "../../../../../Core/Viewport/ViewportInfo.h"
#include "../DynamicMap/ShadowMap/DynamicShadowMap.h"
#include "../DynamicMap/ShadowMap/DynamicShadowCubeMap.h"
#include <array>
#include <filesystem>

enum ERenderingMeshType;
class CMaterial;
struct FRenderingTexture;
class CFogComponent;
class FRenderLayerManage;
struct FGeometryMap;

enum EFindValueType
{
	TYPE_IN_PROGRAM,
	TYPE_COMPLETE,
};

struct FGeometry :public IDirectXDeviceInterfece_Struct
{
	friend struct FGeometryMap;
	explicit FGeometry(FGeometryMap& InOwner) : Owner(InOwner) {}

	bool HasRenderingDataForMesh(CMeshComponent* InKey);

	void BuildMesh(const size_t InMeshHash,CMeshComponent* InMesh, const FMeshRenderingData& MeshData,int InKey);
	void BuildMesh(const size_t InMeshHash, CMeshComponent* InMesh, const FSkinnedMeshRenderingData& SkinnedMeshData, int InKey);
	
	void DuplicateMesh(CMeshComponent* InMesh,std::shared_ptr<FRenderingData>& MeshData, int InKey);
	bool FindMeshRenderingDataByHash(const size_t& InHash, std::shared_ptr<FRenderingData>& MeshData,int InRenderLayerIndex = -1);

	//构建模型
	void Build(int InType);

	//获取基础构建数据
	bool GetRenderingDataInfo(
		ERenderingMeshType InMeshType,
		UINT& VertexSizeInBytes,
		UINT& IndexSizeInBytes,
		void*& VertexDataPtr,
		void*& IndexDataPtr);

	D3D12_VERTEX_BUFFER_VIEW GetVertexBufferView(int InType);
	D3D12_INDEX_BUFFER_VIEW GetIndexBufferView(int InType);

public:
	static void FindRenderingDatas(std::function<EFindValueType(std::shared_ptr<FRenderingData>&)> InFun);
	static const std::vector<std::shared_ptr<FRenderingData>>& GetActiveRenderingDatas();

	//复制
private:
	template<class T>
	void DuplicateMesh_Interior(
		CMeshComponent* InMesh,
		std::shared_ptr<FRenderingData>& MeshData,
		FMeshData<T>& InMyRenderingData,
		int InKey);

	void DuplicateMeshRenderingSection(
		const std::shared_ptr<FRenderingData>& MeshData,
		std::shared_ptr<FRenderingData>& InMeshRenderingData);
	//构建
private:
	template<class T>
	void BuildMesh_Interior(
		const size_t InMeshHash,
		CMeshComponent* InMesh,
		const FRenderContent<T>& MeshData,
		int InKey,
		FMeshData<T>& InMeshRenderingData,
		std::function<void(std::shared_ptr<FRenderingData>)> InFun);

	template<class T>
	void BuildBoundingBox(const FRenderContent<T>& MeshData, BoundingBox& OutBounds);

	template<class T>
	void BuildRenderingSection(
		const FRenderContent<T>& MeshData,
		std::shared_ptr<FRenderingData> InRenderingData,
		FMeshData<T>& InMeshRenderingData);

	void BuildUniqueRenderingSection(
		const std::shared_ptr<FRenderingData>& MeshData,
		std::shared_ptr<FRenderingData>& InMeshRenderingData);

protected:
	ComPtr<ID3DBlob> CPUVertexBufferPtr;
	ComPtr<ID3DBlob> CPUIndexBufferPtr;

	ComPtr<ID3D12Resource> GPUVertexBufferPtr;
	ComPtr<ID3D12Resource> GPUIndexBufferPtr;

	ComPtr<ID3D12Resource> VertexBufferTmpPtr;
	ComPtr<ID3D12Resource> IndexBufferTmpPtr;

	//真实的数据
	FVertexMeshData MeshRenderingData;
	FSkinnedVertexMeshData SkinnedMeshRenderingData;
private:
	FGeometryMap& Owner;
};

//提供渲染内容的接口
struct FGeometryMap :public IDirectXDeviceInterfece_Struct
{
	friend class FRenderLayer;
	friend class FDynamicCubeMap;
	friend class FDynamicShadowMap;
	friend class FRenderingPipeline;
	friend struct FGeometry;

	explicit FGeometryMap(FRenderLayerManage& InRenderLayer);

	void PreDraw(float DeltaTime);
	void Draw(float DeltaTime);
	void PostDraw(float DeltaTime);

	virtual void OnResize(int InWidth, int InHeight);

	void UpdateCalculations(float DeltaTime, const FViewportInfo& ViewportInfo);
	void UpdateViewportConstants(
		float DeltaTime, 
		const FViewportInfo& ViewportInfo,
		UINT InConstantBufferOffset);

	void UpdateMaterialShaderResourceView(float DeltaTime, const FViewportInfo& ViewportInfo);
	void UpdateLight(float DeltaTime, const FViewportInfo& ViewportInfo);
	void UpdateFog(float DeltaTime, const FViewportInfo& ViewportInfo);
	void UpdateSkinned(float DeltaTime);

	//收集动态反射模型
	void BuildDynamicReflectionMesh();
	void BuildFog();
	void BuildShadow();
	void BuildMesh(const size_t InMeshHash, CMeshComponent* InMesh, const FSkinnedMeshRenderingData& MeshData);
	void BuildMesh(const size_t InMeshHash, CMeshComponent* InMesh, const FMeshRenderingData& MeshData);
	void DuplicateMesh(CMeshComponent* InMesh, std::shared_ptr<FRenderingData>& MeshData);
	bool FindMeshRenderingDataByHash(const size_t& InHash, std::shared_ptr<FRenderingData>& MeshData, int InRenderLayerIndex = -1);

	void LoadTexture();

	//构建模型
	void Build();

	//描述堆
	void BuildDescriptorHeap(UINT DeferredDescriptorCount);
	UINT GetDeferredDescriptorIndex() const;

	//构建Mesh常量缓冲区
	void BuildMeshConstantBuffer();

	//构建雾气常量缓冲区
	void BuildFogConstantBuffer();

	//构建Material常量缓冲区
	void BuildMaterialShaderResourceView();

	//构建Material常量缓冲区
	void BuildLightConstantBuffer();

	//构建蒙皮网格
	void BuildSkinnedMeshConstantBuffer();

	//该接口会有变化
	UINT GetDrawMeshObjectNumber();

	//该接口会有变化
	UINT GetDrawMaterialObjectNumber();

	//该接口会有变化
	UINT GetDrawLightObjectNumber();
	
	//2D贴图数量
	UINT GetDrawTexture2DResourcesNumber();

	//CubeMap贴图数量
	UINT GetDrawCubeMapResourcesNumber();

	//动态摄像机
	UINT GetDynamicReflectionViewportNum();

	//构建我们的贴图SRV视图
	void BuildTextureConstantBuffer();

	//构建我们的视口常量缓冲区视图
	void BuildViewportConstantBufferView(UINT InViewportOffset = 0);

public:
	UINT GetDynamicReflectionMeshComponentsSize();
	CMeshComponent* GetDynamicReflectionMeshComponents(int Index);
public:
	UINT GetViewportConstantBufferByteSize();
public:
	D3D12_GPU_VIRTUAL_ADDRESS GetViewportGPUVirtualAddress();
public:
	bool IsStartUPFog();

public:
	std::unique_ptr<FRenderingTexture>* FindRenderingTexture(const std::string& InKey);
public:
	void DrawShadow(float DeltaTime);
	void DrawLight(float DeltaTime);
	void DrawViewport(float DeltaTime);
	void DrawMesh(float DeltaTime);
	void DrawMaterial(float DeltaTime);
	void Draw2DTexture(float DeltaTime);
	void DrawCubeMapTexture(float DeltaTime);
	void DrawFog(float DeltaTime);
	void DrawSkinned(int InSkinnedIndex);
	void DrawEmptySkinned(float DeltaTime);
public:
	ID3D12DescriptorHeap* GetHeap()const {return DescriptorHeap.GetHeap();}

protected:
	FRenderLayerManage& RenderLayer;
	std::map<size_t, std::shared_ptr<FRenderingData>> UniqueRenderingDatas;
	std::vector<std::shared_ptr<FRenderingData>> RenderingDatas;
	UINT MeshObjectCount = 0;
	map<int, FGeometry> Geometrys;
	FDirectXDescriptorHeap DescriptorHeap;
	UINT DeferredDescriptors = 0;

	FConstantBufferViews MeshConstantBufferViews;
	FConstantBufferViews MaterialConstantBufferViews;
	FConstantBufferViews ViewportConstantBufferViews;
	FConstantBufferViews FogConstantBufferViews;
	FConstantBufferViews LightConstantBufferViews;
	FConstantBufferViews SkinnedConstantBufferViews;

	std::shared_ptr<class FRenderingTextureResourcesUpdate> RenderingTexture2DResources;
	std::shared_ptr<class FRenderingTextureResourcesUpdate> RenderingCubeMapResources;
	std::vector<CMaterial*> Materials;
	std::vector<CMeshComponent*> DynamicReflectionMeshComponents;
	CFogComponent* Fog;

	FDynamicShadowMap DynamicShadowMap;
	FDynamicShadowCubeMap DynamicShadowCubeMap;

private:
	struct FEnvironmentLightingTexture
	{
		ComPtr<ID3D12Resource> Texture;
		ComPtr<ID3D12Resource> UploadBuffer;
		bool bValid = false;
	};

	struct FEnvironmentLightingSet
	{
		std::string SkyKey;
		std::array<FEnvironmentLightingTexture, 3> Textures;
		UINT CubeIndex = static_cast<UINT>(-1);
		bool bReady = false;
	};

	void LoadEnvironmentLighting(const std::filesystem::path& Directory, const std::string& SkyKey);
	bool LoadIndoorBounce(const std::filesystem::path& Filename, bool bValidateScene);
	void LoadLocalReflectionProbes(const std::filesystem::path& Directory);
	void BuildEnvironmentLightingDescriptors();
	UINT GetEnvironmentLightingDescriptorIndex() const;

	static constexpr UINT EnvironmentDescriptorStride = 6;
	std::vector<FEnvironmentLightingSet> EnvironmentLightingSets;
	std::array<FEnvironmentLightingTexture, 2> LocalReflectionTextures;
	std::array<XMFLOAT4, 2> LocalReflectionBounds{};
	std::array<UINT, 2> VolumetricLightIndices{16, 16};
	FEnvironmentLightingTexture IndoorBounceTexture;
	FEnvironmentLightingTexture RejectedIndoorBounceTexture;
	XMFLOAT3 IndoorBounceMin{-6.1f, 0.f, -3.6f};
	XMFLOAT3 IndoorBounceMax{6.5f, 6.5f, 8.4f};
	unsigned int LoadedIndoorBakeRevision = 0;
	static constexpr UINT InvalidCubeIndex = static_cast<UINT>(-1);
	UINT DefaultEnvironmentCubeIndex = InvalidCubeIndex;
};
