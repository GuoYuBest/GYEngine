#pragma once
#include "../../../Engine/Interface/DirectXDeviceInterfece.h"
#include "../../../Engine/Mesh/Core/MeshType.h"

class FMeshAssetPreviewRenderer : private IDirectXDeviceInterfece_Struct
{
public:
	// The active preview records one draw per frame. The editor restores its back-buffer RTV.
	bool Draw(const std::vector<FVertex>& Vertices, const std::vector<uint16_t>& Indices,
		const XMFLOAT4X4& ViewProjection, unsigned Width, unsigned Height,
		D3D12_CPU_DESCRIPTOR_HANDLE Srv, std::string& Error);

private:
	bool EnsurePipeline(ID3D12Device* Device, std::string& Error);
	bool EnsureRenderTargets(ID3D12Device* Device, unsigned Width, unsigned Height, std::string& Error);

	ComPtr<ID3D12RootSignature> RootSignature;
	ComPtr<ID3D12PipelineState> Pipeline;
	ComPtr<ID3D12DescriptorHeap> ColorViewHeap;
	ComPtr<ID3D12DescriptorHeap> DepthViewHeap;
	ComPtr<ID3D12Resource> Color;
	ComPtr<ID3D12Resource> Depth;
	ComPtr<ID3D12Resource> VertexUpload;
	ComPtr<ID3D12Resource> IndexUpload;
	unsigned TargetWidth = 0;
	unsigned TargetHeight = 0;
};
