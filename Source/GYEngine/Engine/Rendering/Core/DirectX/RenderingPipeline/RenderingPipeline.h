#pragma once
#include "../../../../Interface/DirectXDeviceInterfece.h"
#include "Geometry/GeometryMap.h"
#include "../../../../Shader/Core/Shader.h"
#include "PipelineState/DirectXPipelineState.h"
#include "RootSignature/DefaultDirectXRootSignature.h"
#include "../../../../Core/Viewport/ViewportInfo.h"
#include "DynamicMap/CubeMap/DynamicReflectionCubeMap.h"
#include "RenderLayer/RenderLayerManage.h"
#include "AmbientOcclusion/ScreenSpace/ScreenSpaceAmbientOcclusion.h"
#include <array>

class CMeshComponent;

enum class EFrameGpuMarker : UINT
{
	SceneStart,
	ShadowsStart,
	ReflectionsStart,
	MainSceneStart,
	ToneMapStart,
	SceneEnd,
	EditorEnd,
	Count
};

//提供渲染内容的接口
class FRenderingPipeline :public IDirectXDeviceInterfece
{
public:
	FRenderingPipeline();

	void BuildMesh(const size_t InMeshHash, CMeshComponent* InMesh, const FSkinnedMeshRenderingData& MeshData);
	void BuildMesh(const size_t InMeshHash, CMeshComponent *InMesh,const FMeshRenderingData& MeshData);
	void DuplicateMesh(CMeshComponent* InMesh,std::shared_ptr<FRenderingData>& MeshData);
	bool FindMeshRenderingDataByHash(const size_t& InHash, std::shared_ptr<FRenderingData>& MeshData, int InRenderLayerIndex = -1);

	virtual void UpdateCalculations(float DeltaTime, const FViewportInfo& ViewportInfo);
	virtual void OnResize(int InWidth, int InHeight);

	void BuildPipeline();

	virtual void PreDraw(float DeltaTime);
	HRESULT PreDraw(float DeltaTime, ID3D12QueryHeap* TimestampHeap, UINT StartQuery,
		bool bRecordFrameDetails = false);
	virtual void Draw(float DeltaTime);
	void DrawScene(float DeltaTime, bool bDrawEditorLayers);
	virtual void PostDraw(float DeltaTime);

public:
	FRenderLayerManage* GetRenderLayer() const { return const_cast<FRenderLayerManage*>(&RenderLayer); }
	FGeometryMap& GetGeometryMap() { return GeometryMap; }
	const FGeometryMap& GetGeometryMap() const { return GeometryMap; }
	const FSceneDrawStatistics& GetSceneDrawStatistics() const { return RenderLayer.GetSceneDrawStatistics(); }
	ID3D12Resource* GetNormalTexture() const { return SSAO.GetNormalTexture(); }
	bool HasDrawnDeferredLighting() const { return bDrewDeferredLighting; }
	HRESULT GetDeferredBuildResult() const { return DeferredBuildResult; }
protected:

	//渲染层级
	FRenderLayerManage RenderLayer;

	FDirectXPipelineState DirectXPipelineState;
	FDefaultDirectXRootSignature RootSignature;
	FGeometryMap GeometryMap;

	FDynamicReflectionCubeMap DynamicCubeMap;
	FScreenSpaceAmbientOcclusion SSAO;

private:
	HRESULT BuildDeferredPipeline();
	HRESULT PrepareDeferredTargets();
	void DrawDeferredOpaque(float DeltaTime);

	std::array<ComPtr<ID3D12Resource>, DeferredRenderTargetCount> DeferredTargets;
	ComPtr<ID3D12DescriptorHeap> DeferredRTVHeap;
	ComPtr<ID3D12PipelineState> DeferredStaticGeometry;
	ComPtr<ID3D12PipelineState> DeferredSkinnedGeometry;
	ComPtr<ID3D12PipelineState> DeferredLighting;
	HRESULT DeferredBuildResult = S_OK;
	bool bDrewDeferredLighting = false;
};
