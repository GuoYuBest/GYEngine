#pragma once
#include "../../../Engine/Interface/DirectXDeviceInterfece.h"
#include "../../../Engine/Mesh/Core/MeshType.h"

struct FMaterialPreviewShading
{
	XMFLOAT3 CameraPosition{};
	XMFLOAT3 BaseColor{ 1.f, 1.f, 1.f };
	float Roughness = 0.5f;
	float Metallic = 0.f;
	D3D12_GPU_DESCRIPTOR_HANDLE BaseColorSrv{};
	D3D12_GPU_DESCRIPTOR_HANDLE NormalSrv{};
	bool bHasBaseColorTexture = false;
	bool bHasNormalTexture = false;
	bool bBaseColorNeedsSrgbDecode = false;
};

class FMeshAssetPreviewRenderer : private IDirectXDeviceInterfece_Struct
{
public:
	// The active preview records one draw per frame. The editor restores its back-buffer RTV.
	bool Draw(const std::vector<FVertex>& Vertices, const std::vector<uint16_t>& Indices,
		const XMFLOAT4X4& ViewProjection, unsigned Width, unsigned Height,
		D3D12_CPU_DESCRIPTOR_HANDLE Srv, std::string& Error);
	// Texture SRVs must belong to the editor's bound heap. Use valid null SRVs for missing textures.
	bool DrawMaterialSphere(const XMFLOAT4X4& ViewProjection, const FMaterialPreviewShading& Shading,
		unsigned Width, unsigned Height, D3D12_CPU_DESCRIPTOR_HANDLE OutputSrv, std::string& Error);

private:
	bool EnsurePipeline(ID3D12Device* Device, std::string& Error);
	bool EnsureMaterialPipeline(ID3D12Device* Device, std::string& Error);
	bool EnsureRenderTargets(ID3D12Device* Device, unsigned Width, unsigned Height, std::string& Error);
	bool DrawPreview(const std::vector<FVertex>& Vertices, const std::vector<uint16_t>& Indices,
		const XMFLOAT4X4& ViewProjection, unsigned Width, unsigned Height,
		D3D12_CPU_DESCRIPTOR_HANDLE Srv, const FMaterialPreviewShading* Shading, std::string& Error);

	ComPtr<ID3D12RootSignature> RootSignature;
	ComPtr<ID3D12PipelineState> Pipeline;
	ComPtr<ID3D12RootSignature> MaterialRootSignature;
	ComPtr<ID3D12PipelineState> MaterialPipeline;
	ComPtr<ID3D12DescriptorHeap> ColorViewHeap;
	ComPtr<ID3D12DescriptorHeap> DepthViewHeap;
	ComPtr<ID3D12Resource> Color;
	ComPtr<ID3D12Resource> Depth;
	ComPtr<ID3D12Resource> VertexUpload;
	ComPtr<ID3D12Resource> IndexUpload;
	unsigned TargetWidth = 0;
	unsigned TargetHeight = 0;
};
