#include "MeshAssetPreviewRenderer.h"
#include "../../../Engine/Shader/Core/Shader.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>

namespace
{
	constexpr DXGI_FORMAT ColorFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
	constexpr DXGI_FORMAT DepthFormat = DXGI_FORMAT_D32_FLOAT;
	constexpr float ClearColor[] = { 0.075f, 0.089f, 0.111f, 1.f };
	constexpr UINT MatrixConstantCount = sizeof(XMFLOAT4X4) / sizeof(uint32_t);

	bool CheckPreviewResult(HRESULT Result, const char* Operation, std::string& Error)
	{
		if (SUCCEEDED(Result))
		{
			return true;
		}
		char Message[160]{};
		sprintf_s(Message, "%s (0x%08X).", Operation, static_cast<unsigned>(Result));
		Error = Message;
		return false;
	}

	bool UploadMeshBuffer(ID3D12Device* Device, ComPtr<ID3D12Resource>& Buffer,
		const void* Data, size_t ByteCount, std::string& Error)
	{
		if (!Buffer || Buffer->GetDesc().Width < ByteCount)
		{
			const CD3DX12_HEAP_PROPERTIES Heap(D3D12_HEAP_TYPE_UPLOAD);
			const auto Desc = CD3DX12_RESOURCE_DESC::Buffer(ByteCount);
			ComPtr<ID3D12Resource> NewBuffer;
			if (!CheckPreviewResult(Device->CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &Desc,
				D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&NewBuffer)),
				"Could not allocate a mesh preview buffer", Error))
			{
				return false;
			}
			Buffer = std::move(NewBuffer);
		}

		void* WritePointer = nullptr;
		const D3D12_RANGE NoRead{ 0, 0 };
		if (!CheckPreviewResult(Buffer->Map(0, &NoRead, &WritePointer), "Could not map a mesh preview buffer", Error))
		{
			return false;
		}
		std::memcpy(WritePointer, Data, ByteCount);
		const D3D12_RANGE Updated{ 0, ByteCount };
		Buffer->Unmap(0, &Updated);
		return true;
	}
}

bool FMeshAssetPreviewRenderer::EnsurePipeline(ID3D12Device* Device, std::string& Error)
{
	if (Pipeline)
	{
		return true;
	}

	const std::wstring ShaderPath = FEnginePathHelper::GetEngineShadersPath() + L"/AssetPreview.hlsl";
	FShader VertexShader;
	FShader PixelShader;
	if (!CheckPreviewResult(VertexShader.CompileShaders(ShaderPath, "VertexShaderMain", "vs_5_1"),
		"Could not compile the mesh preview vertex shader", Error) ||
		!CheckPreviewResult(PixelShader.CompileShaders(ShaderPath, "PixelShaderMain", "ps_5_1"),
			"Could not compile the mesh preview pixel shader", Error))
	{
		return false;
	}

	CD3DX12_ROOT_PARAMETER MatrixParameter;
	MatrixParameter.InitAsConstants(MatrixConstantCount, 0, 0, D3D12_SHADER_VISIBILITY_VERTEX);
	const CD3DX12_ROOT_SIGNATURE_DESC RootDesc(1, &MatrixParameter, 0, nullptr,
		D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);
	ComPtr<ID3DBlob> SerializedRoot;
	ComPtr<ID3D12RootSignature> NewRoot;
	if (!CheckPreviewResult(D3D12SerializeRootSignature(&RootDesc, D3D_ROOT_SIGNATURE_VERSION_1,
		&SerializedRoot, nullptr), "Could not serialize the mesh preview root signature", Error) ||
		!CheckPreviewResult(Device->CreateRootSignature(0, SerializedRoot->GetBufferPointer(),
			SerializedRoot->GetBufferSize(), IID_PPV_ARGS(&NewRoot)),
			"Could not create the mesh preview root signature", Error))
	{
		return false;
	}

	const D3D12_INPUT_ELEMENT_DESC InputElements[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FVertex, Position), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FVertex, Normal), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};
	D3D12_GRAPHICS_PIPELINE_STATE_DESC Desc{};
	Desc.pRootSignature = NewRoot.Get();
	Desc.VS = { VertexShader.GetBufferPointer(), VertexShader.GetBufferSize() };
	Desc.PS = { PixelShader.GetBufferPointer(), PixelShader.GetBufferSize() };
	Desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	Desc.SampleMask = UINT_MAX;
	Desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	Desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	Desc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	Desc.InputLayout = { InputElements, _countof(InputElements) };
	Desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	Desc.NumRenderTargets = 1;
	Desc.RTVFormats[0] = ColorFormat;
	Desc.DSVFormat = DepthFormat;
	Desc.SampleDesc.Count = 1;
	ComPtr<ID3D12PipelineState> NewPipeline;
	if (!CheckPreviewResult(Device->CreateGraphicsPipelineState(&Desc, IID_PPV_ARGS(&NewPipeline)),
		"Could not create the mesh preview pipeline", Error))
	{
		return false;
	}
	RootSignature = std::move(NewRoot);
	Pipeline = std::move(NewPipeline);
	return true;
}

bool FMeshAssetPreviewRenderer::EnsureRenderTargets(ID3D12Device* Device, unsigned Width, unsigned Height, std::string& Error)
{
	if (Color && Depth && Width == TargetWidth && Height == TargetHeight)
	{
		return true;
	}

	if (!ColorViewHeap || !DepthViewHeap)
	{
		D3D12_DESCRIPTOR_HEAP_DESC Desc{};
		Desc.NumDescriptors = 1;
		Desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
		ComPtr<ID3D12DescriptorHeap> NewColorHeap;
		ComPtr<ID3D12DescriptorHeap> NewDepthHeap;
		if (!CheckPreviewResult(Device->CreateDescriptorHeap(&Desc, IID_PPV_ARGS(&NewColorHeap)),
			"Could not allocate the mesh preview color view", Error))
		{
			return false;
		}
		Desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
		if (!CheckPreviewResult(Device->CreateDescriptorHeap(&Desc, IID_PPV_ARGS(&NewDepthHeap)),
			"Could not allocate the mesh preview depth view", Error))
		{
			return false;
		}
		ColorViewHeap = std::move(NewColorHeap);
		DepthViewHeap = std::move(NewDepthHeap);
	}

	const CD3DX12_HEAP_PROPERTIES Heap(D3D12_HEAP_TYPE_DEFAULT);
	const auto ColorDesc = CD3DX12_RESOURCE_DESC::Tex2D(ColorFormat, Width, Height, 1, 1, 1, 0,
		D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
	const auto DepthDesc = CD3DX12_RESOURCE_DESC::Tex2D(DepthFormat, Width, Height, 1, 1, 1, 0,
		D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL | D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE);
	const CD3DX12_CLEAR_VALUE ClearColorValue(ColorFormat, ClearColor);
	const CD3DX12_CLEAR_VALUE ClearDepthValue(DepthFormat, 1.f, 0);
	ComPtr<ID3D12Resource> NewColor;
	ComPtr<ID3D12Resource> NewDepth;
	if (!CheckPreviewResult(Device->CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &ColorDesc,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &ClearColorValue, IID_PPV_ARGS(&NewColor)),
		"Could not allocate the mesh preview color target", Error) ||
		!CheckPreviewResult(Device->CreateCommittedResource(&Heap, D3D12_HEAP_FLAG_NONE, &DepthDesc,
			D3D12_RESOURCE_STATE_DEPTH_WRITE, &ClearDepthValue, IID_PPV_ARGS(&NewDepth)),
			"Could not allocate the mesh preview depth target", Error))
	{
		return false;
	}

	Device->CreateRenderTargetView(NewColor.Get(), nullptr, ColorViewHeap->GetCPUDescriptorHandleForHeapStart());
	Device->CreateDepthStencilView(NewDepth.Get(), nullptr, DepthViewHeap->GetCPUDescriptorHandleForHeapStart());
	Color = std::move(NewColor);
	Depth = std::move(NewDepth);
	TargetWidth = Width;
	TargetHeight = Height;
	return true;
}

bool FMeshAssetPreviewRenderer::Draw(const std::vector<FVertex>& Vertices, const std::vector<uint16_t>& Indices,
	const XMFLOAT4X4& ViewProjection, unsigned Width, unsigned Height, D3D12_CPU_DESCRIPTOR_HANDLE Srv, std::string& Error)
{
	Error.clear();
	constexpr size_t MaxBufferBytes = (std::numeric_limits<UINT>::max)();
	if (Vertices.empty() || Indices.empty() || Indices.size() % 3 != 0 ||
		Vertices.size() > MaxBufferBytes / sizeof(FVertex) || Indices.size() > MaxBufferBytes / sizeof(uint16_t) ||
		*std::max_element(Indices.begin(), Indices.end()) >= Vertices.size())
	{
		Error = "The mesh preview has invalid geometry.";
		return false;
	}
	if (!Width || !Height || Width > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION || Height > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
		!Srv.ptr)
	{
		Error = "The mesh preview surface is unavailable.";
		return false;
	}

	const auto Device = GetD3D12Device();
	const auto Commands = GetGraphicsCommandList();
	if (!Device || !Commands)
	{
		Error = "The graphics device is unavailable.";
		return false;
	}

	const UINT VertexBytes = static_cast<UINT>(Vertices.size() * sizeof(FVertex));
	const UINT IndexBytes = static_cast<UINT>(Indices.size() * sizeof(uint16_t));
	if (!EnsurePipeline(Device.Get(), Error) || !EnsureRenderTargets(Device.Get(), Width, Height, Error) ||
		!UploadMeshBuffer(Device.Get(), VertexUpload, Vertices.data(), VertexBytes, Error) ||
		!UploadMeshBuffer(Device.Get(), IndexUpload, Indices.data(), IndexBytes, Error))
	{
		return false;
	}

	D3D12_SHADER_RESOURCE_VIEW_DESC SampleView{};
	SampleView.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	SampleView.Format = ColorFormat;
	SampleView.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	SampleView.Texture2D.MipLevels = 1;
	Device->CreateShaderResourceView(Color.Get(), &SampleView, Srv);

	const auto ToRenderTarget = CD3DX12_RESOURCE_BARRIER::Transition(Color.Get(),
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
	Commands->ResourceBarrier(1, &ToRenderTarget);
	const auto ColorView = ColorViewHeap->GetCPUDescriptorHandleForHeapStart();
	const auto DepthView = DepthViewHeap->GetCPUDescriptorHandleForHeapStart();
	Commands->OMSetRenderTargets(1, &ColorView, FALSE, &DepthView);
	Commands->ClearRenderTargetView(ColorView, ClearColor, 0, nullptr);
	Commands->ClearDepthStencilView(DepthView, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);

	const D3D12_VIEWPORT Viewport{ 0.f, 0.f, static_cast<float>(Width), static_cast<float>(Height), 0.f, 1.f };
	const D3D12_RECT Scissor{ 0, 0, static_cast<LONG>(Width), static_cast<LONG>(Height) };
	Commands->RSSetViewports(1, &Viewport);
	Commands->RSSetScissorRects(1, &Scissor);
	Commands->SetGraphicsRootSignature(RootSignature.Get());
	Commands->SetGraphicsRoot32BitConstants(0, MatrixConstantCount, &ViewProjection, 0);
	Commands->SetPipelineState(Pipeline.Get());
	const D3D12_VERTEX_BUFFER_VIEW VerticesView{ VertexUpload->GetGPUVirtualAddress(), VertexBytes, sizeof(FVertex) };
	const D3D12_INDEX_BUFFER_VIEW IndicesView{ IndexUpload->GetGPUVirtualAddress(), IndexBytes, DXGI_FORMAT_R16_UINT };
	Commands->IASetVertexBuffers(0, 1, &VerticesView);
	Commands->IASetIndexBuffer(&IndicesView);
	Commands->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	Commands->DrawIndexedInstanced(static_cast<UINT>(Indices.size()), 1, 0, 0, 0);

	const auto ToShaderResource = CD3DX12_RESOURCE_BARRIER::Transition(Color.Get(),
		D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
	Commands->ResourceBarrier(1, &ToShaderResource);
	return true;
}
