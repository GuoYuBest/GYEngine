#include "SelectRenderLayer.h"
#include "../../PipelineState/DirectXPipelineState.h"
#include "../../../../../../Component/Mesh/Core/MeshComponent.h"

FSelectRenderLayer::FSelectRenderLayer()
{
	RenderPriority = 3170;
}

void FSelectRenderLayer::BuildMaskPSO(EPipelineState State)
{
	const bool bSkinned = State == SelectSkinned;
	std::vector<ShaderType::FShaderMacro> ShaderMacros;
	BuildShaderMacro(ShaderMacros);
	if (bSkinned)
	{
		ShaderMacros.push_back({"SKINNED", "1"});
	}
	std::vector<D3D_SHADER_MACRO> Macros;
	ShaderType::ToD3DShaderMacro(ShaderMacros, Macros);

	// Use the scene pass vertex shader so the visible surface and the selection mask share depth.
	VertexShader.BuildShaders(BuildShadersPaths(L"MeshSurface"), "VertexShaderMain", "vs_5_1", Macros.data());
	DirectXPipelineState->BuildParam();
	DirectXPipelineState->BindShader(VertexShader, PixelShader);

	static constexpr D3D12_INPUT_ELEMENT_DESC Elements[] = {
		{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
		{"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
		{"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
		{"TANGENT", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
		{"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 52, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
		{"WEIGHTS", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 60, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
		{"BONEINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT, 0, 72, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
	};
	const UINT ElementCount = static_cast<UINT>(_countof(Elements));
	DirectXPipelineState->BindInputLayout(Elements, bSkinned ? ElementCount : ElementCount - 2);
	DirectXPipelineState->GetGPSDesc().BlendState.RenderTarget[0].RenderTargetWriteMask = 0;

	CD3DX12_DEPTH_STENCIL_DESC DepthStencilDesc(D3D12_DEFAULT);
	DepthStencilDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	DepthStencilDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
	DepthStencilDesc.StencilEnable = TRUE;
	DepthStencilDesc.StencilWriteMask = 1;
	DepthStencilDesc.FrontFace.StencilPassOp = D3D12_STENCIL_OP_REPLACE;
	DepthStencilDesc.BackFace = DepthStencilDesc.FrontFace;
	DirectXPipelineState->SetDepthStencilState(DepthStencilDesc);
	DirectXPipelineState->Build(State);
}

void FSelectRenderLayer::BuildPSO()
{
	const D3D_SHADER_MACRO Macros[] = {{"SELECTION_STENCIL_MASK", "1"}, {nullptr, nullptr}};
	PixelShader.BuildShaders(BuildShadersPaths(L"SelectShadow"), "PixelShaderSelectionMask", "ps_5_1", Macros);
	BuildMaskPSO(Select);
	BuildMaskPSO(SelectSkinned);
}

void FSelectRenderLayer::Draw(float DeltaTime)
{
	if (RenderDatas.empty())
	{
		return;
	}
	GetGraphicsCommandList()->OMSetStencilRef(1);
	Super::Draw(DeltaTime);
	GetGraphicsCommandList()->OMSetStencilRef(0);
}

void FSelectRenderLayer::DrawObject(float DeltaTime, std::weak_ptr<FRenderingData>& RenderingData, ERenderingConditions Conditions)
{
	if (const auto Data = RenderingData.lock())
	{
		const bool bSkinned = Data->GetMeshType() == ERenderingMeshType::SKINNED_MESH_TYPE;
		DirectXPipelineState->ResetPSO(bSkinned ? SelectSkinned : Select);
		Super::DrawObject(DeltaTime, RenderingData, Conditions);
	}
}
