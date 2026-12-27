#include "MeshAssetPreviewRenderer.h"
#include "../../../Engine/Shader/Core/Shader.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>

namespace
{
	constexpr DXGI_FORMAT ColorFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
	constexpr DXGI_FORMAT DepthFormat = DXGI_FORMAT_D32_FLOAT;
	constexpr float ClearColor[] = { 0.075f, 0.089f, 0.111f, 1.f };
	constexpr UINT MatrixConstantCount = sizeof(XMFLOAT4X4) / sizeof(uint32_t);
	struct FMaterialPreviewConstants
	{
		XMFLOAT3 CameraPosition;
		float Roughness;
		XMFLOAT3 BaseColor;
		float Metallic;
		uint32_t HasBaseColorTexture;
		uint32_t HasNormalTexture;
		uint32_t BaseColorNeedsSrgbDecode;
		uint32_t Padding = 0;
	};
	constexpr UINT MaterialConstantCount = sizeof(FMaterialPreviewConstants) / sizeof(uint32_t);
	static_assert(MaterialConstantCount == 12);

	const FVertexMeshData& GetMaterialSphere()
	{
		static const FVertexMeshData Sphere = []
		{
			constexpr unsigned LatitudeSegments = 40;
			constexpr unsigned LongitudeSegments = 64;
			constexpr unsigned RingSize = LongitudeSegments + 1;
			FVertexMeshData Mesh;
			Mesh.VertexData.reserve((LatitudeSegments + 1) * RingSize);
			Mesh.IndexData.reserve(6 * (LatitudeSegments - 1) * LongitudeSegments);
			for (unsigned Latitude = 0; Latitude <= LatitudeSegments; ++Latitude)
			{
				const float V = static_cast<float>(Latitude) / LatitudeSegments;
				const float Radius = (Latitude == 0 || Latitude == LatitudeSegments) ? 0.f : std::sin(XM_PI * V);
				const float Y = std::cos(XM_PI * V);
				for (unsigned Longitude = 0; Longitude <= LongitudeSegments; ++Longitude)
				{
					const float U = static_cast<float>(Longitude) / LongitudeSegments;
					const float Angle = Longitude == LongitudeSegments ? 0.f : XM_2PI * U;
					const float Cos = std::cos(Angle);
					const float Sin = std::sin(Angle);
					const XMFLOAT3 Position{ Radius * Cos, Y, Radius * Sin };
					auto& Vertex = Mesh.VertexData.emplace_back(Position, XMFLOAT4{ 1.f, 1.f, 1.f, 1.f },
						Position, XMFLOAT2{ U, V });
					Vertex.UTangent = { -Sin, 0.f, Cos };
				}
			}
			for (unsigned Latitude = 0; Latitude < LatitudeSegments; ++Latitude)
			{
				for (unsigned Longitude = 0; Longitude < LongitudeSegments; ++Longitude)
				{
					const auto Top = static_cast<uint16_t>(Latitude * RingSize + Longitude);
					const auto TopRight = static_cast<uint16_t>(Top + 1);
					const auto Bottom = static_cast<uint16_t>(Top + RingSize);
					const auto BottomRight = static_cast<uint16_t>(Bottom + 1);
					if (Latitude != 0)
					{
						Mesh.IndexData.insert(Mesh.IndexData.end(), { Top, TopRight, Bottom });
					}
					if (Latitude != LatitudeSegments - 1)
					{
						Mesh.IndexData.insert(Mesh.IndexData.end(), { TopRight, BottomRight, Bottom });
					}
				}
			}
			return Mesh;
		}();
		return Sphere;
	}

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

static bool CreatePreviewPipeline(ID3D12Device* Device, const wchar_t* ShaderName,
	const D3D12_ROOT_SIGNATURE_DESC& RootDesc, const D3D12_INPUT_ELEMENT_DESC* InputElements, UINT InputCount,
	ComPtr<ID3D12RootSignature>& RootSignature, ComPtr<ID3D12PipelineState>& Pipeline, std::string& Error)
{
	const std::wstring ShaderPath = FEnginePathHelper::GetEngineShadersPath() + ShaderName;
	FShader VertexShader;
	FShader PixelShader;
	if (!CheckPreviewResult(VertexShader.CompileShaders(ShaderPath, "VertexShaderMain", "vs_5_1"),
		"Could not compile the preview vertex shader", Error) ||
		!CheckPreviewResult(PixelShader.CompileShaders(ShaderPath, "PixelShaderMain", "ps_5_1"),
			"Could not compile the preview pixel shader", Error))
	{
		return false;
	}

	ComPtr<ID3DBlob> SerializedRoot;
	ComPtr<ID3D12RootSignature> NewRoot;
	if (!CheckPreviewResult(D3D12SerializeRootSignature(&RootDesc, D3D_ROOT_SIGNATURE_VERSION_1,
		&SerializedRoot, nullptr), "Could not serialize the preview root signature", Error) ||
		!CheckPreviewResult(Device->CreateRootSignature(0, SerializedRoot->GetBufferPointer(),
			SerializedRoot->GetBufferSize(), IID_PPV_ARGS(&NewRoot)),
			"Could not create the preview root signature", Error))
	{
		return false;
	}

	D3D12_GRAPHICS_PIPELINE_STATE_DESC Desc{};
	Desc.pRootSignature = NewRoot.Get();
	Desc.VS = { VertexShader.GetBufferPointer(), VertexShader.GetBufferSize() };
	Desc.PS = { PixelShader.GetBufferPointer(), PixelShader.GetBufferSize() };
	Desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	Desc.SampleMask = UINT_MAX;
	Desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	Desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	Desc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	Desc.InputLayout = { InputElements, InputCount };
	Desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	Desc.NumRenderTargets = 1;
	Desc.RTVFormats[0] = ColorFormat;
	Desc.DSVFormat = DepthFormat;
	Desc.SampleDesc.Count = 1;
	ComPtr<ID3D12PipelineState> NewPipeline;
	if (!CheckPreviewResult(Device->CreateGraphicsPipelineState(&Desc, IID_PPV_ARGS(&NewPipeline)),
		"Could not create the preview pipeline", Error))
	{
		return false;
	}
	RootSignature = std::move(NewRoot);
	Pipeline = std::move(NewPipeline);
	return true;
}

bool FMeshAssetPreviewRenderer::EnsurePipeline(ID3D12Device* Device, std::string& Error)
{
	if (Pipeline)
	{
		return true;
	}
	CD3DX12_ROOT_PARAMETER MatrixParameter;
	MatrixParameter.InitAsConstants(MatrixConstantCount, 0, 0, D3D12_SHADER_VISIBILITY_VERTEX);
	const CD3DX12_ROOT_SIGNATURE_DESC RootDesc(1, &MatrixParameter, 0, nullptr,
		D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);
	const D3D12_INPUT_ELEMENT_DESC InputElements[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FVertex, Position), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FVertex, Normal), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};
	return CreatePreviewPipeline(Device, L"/AssetPreview.hlsl", RootDesc, InputElements, _countof(InputElements),
		RootSignature, Pipeline, Error);
}

bool FMeshAssetPreviewRenderer::EnsureMaterialPipeline(ID3D12Device* Device, std::string& Error)
{
	if (MaterialPipeline)
	{
		return true;
	}
	CD3DX12_DESCRIPTOR_RANGE TextureRanges[2];
	TextureRanges[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
	TextureRanges[1].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);
	CD3DX12_ROOT_PARAMETER Parameters[4];
	Parameters[0].InitAsConstants(MatrixConstantCount, 0, 0, D3D12_SHADER_VISIBILITY_VERTEX);
	Parameters[1].InitAsConstants(MaterialConstantCount, 1, 0, D3D12_SHADER_VISIBILITY_PIXEL);
	Parameters[2].InitAsDescriptorTable(1, &TextureRanges[0], D3D12_SHADER_VISIBILITY_PIXEL);
	Parameters[3].InitAsDescriptorTable(1, &TextureRanges[1], D3D12_SHADER_VISIBILITY_PIXEL);
	const CD3DX12_STATIC_SAMPLER_DESC Sampler(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_WRAP,
		D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
	const CD3DX12_ROOT_SIGNATURE_DESC RootDesc(_countof(Parameters), Parameters, 1, &Sampler,
		D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);
	const D3D12_INPUT_ELEMENT_DESC InputElements[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FVertex, Position), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FVertex, Normal), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TANGENT", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FVertex, UTangent), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(FVertex, TexCoord), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};
	return CreatePreviewPipeline(Device, L"/MaterialPreview.hlsl", RootDesc, InputElements, _countof(InputElements),
		MaterialRootSignature, MaterialPipeline, Error);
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
	return DrawPreview(Vertices, Indices, ViewProjection, Width, Height, Srv, nullptr, Error);
}

bool FMeshAssetPreviewRenderer::DrawMaterialSphere(const XMFLOAT4X4& ViewProjection,
	const FMaterialPreviewShading& Shading, unsigned Width, unsigned Height, D3D12_CPU_DESCRIPTOR_HANDLE OutputSrv,
	std::string& Error)
{
	Error.clear();
	if (!Shading.BaseColorSrv.ptr || !Shading.NormalSrv.ptr)
	{
		Error = "The material preview texture descriptors are unavailable.";
		return false;
	}
	const auto& Sphere = GetMaterialSphere();
	return DrawPreview(Sphere.VertexData, Sphere.IndexData, ViewProjection, Width, Height, OutputSrv, &Shading, Error);
}

bool FMeshAssetPreviewRenderer::DrawPreview(const std::vector<FVertex>& Vertices, const std::vector<uint16_t>& Indices,
	const XMFLOAT4X4& ViewProjection, unsigned Width, unsigned Height, D3D12_CPU_DESCRIPTOR_HANDLE Srv,
	const FMaterialPreviewShading* Shading, std::string& Error)
{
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
	const bool bPipelineReady = Shading ? EnsureMaterialPipeline(Device.Get(), Error) : EnsurePipeline(Device.Get(), Error);
	if (!bPipelineReady || !EnsureRenderTargets(Device.Get(), Width, Height, Error) ||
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
	Commands->SetGraphicsRootSignature(Shading ? MaterialRootSignature.Get() : RootSignature.Get());
	Commands->SetGraphicsRoot32BitConstants(0, MatrixConstantCount, &ViewProjection, 0);
	if (Shading)
	{
		const FMaterialPreviewConstants Constants{ Shading->CameraPosition, Shading->Roughness,
			Shading->BaseColor, Shading->Metallic, Shading->bHasBaseColorTexture, Shading->bHasNormalTexture,
			Shading->bBaseColorNeedsSrgbDecode };
		Commands->SetGraphicsRoot32BitConstants(1, MaterialConstantCount, &Constants, 0);
		Commands->SetGraphicsRootDescriptorTable(2, Shading->BaseColorSrv);
		Commands->SetGraphicsRootDescriptorTable(3, Shading->NormalSrv);
	}
	Commands->SetPipelineState(Shading ? MaterialPipeline.Get() : Pipeline.Get());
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
