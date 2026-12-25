#include "OpaqueShadowRenderLayer.h"
#include "../RenderLayerManage.h"
#include "../../PipelineState/DirectXPipelineState.h"
#include "../../../../../../Component/Mesh/Core/MeshComponentType.h"

FOpaqueShadowRenderLayer::FOpaqueShadowRenderLayer()
{
	RenderPriority = 1280;
}

void FOpaqueShadowRenderLayer::Draw(float DeltaTime)
{
	DirectXPipelineState->ResetPSO();
	Super::Draw(DeltaTime);
}

void FOpaqueShadowRenderLayer::BuildPSO()
{
	BuildVariants(L"Shadow", false);
	BuildVariants(L"PointLightShadow", true);
}

void FOpaqueShadowRenderLayer::BuildVariants(const wchar_t* ShaderName, bool bPoint)
{
	std::vector<ShaderType::FShaderMacro> ShaderMacro;
	BuildShaderMacro(ShaderMacro);

	std::vector<D3D_SHADER_MACRO> NativeMacro;
	ShaderType::ToD3DShaderMacro(ShaderMacro, NativeMacro);
	const std::wstring ShaderPath = BuildShadersPaths(ShaderName);
	VertexShader.BuildShaders(ShaderPath, "VertexShaderMain", "vs_5_1", NativeMacro.data());
	PixelShader.BuildShaders(ShaderPath, "PixelShaderMain", "ps_5_1", NativeMacro.data());
	BuildStates(bPoint, false);

	ShaderMacro.push_back({"SKINNED", "1"});
	NativeMacro.clear();
	ShaderType::ToD3DShaderMacro(ShaderMacro, NativeMacro);
	VertexShader.BuildShaders(ShaderPath, "VertexShaderMain", "vs_5_1", NativeMacro.data());
	BuildStates(bPoint, true);
}

void FOpaqueShadowRenderLayer::BuildStates(bool bPoint, bool bSkinned)
{
	DirectXPipelineState->BuildParam();
	DirectXPipelineState->BindShader(VertexShader, PixelShader);
	InputElementDesc = {
		{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}
	};
	if (bSkinned)
	{
		InputElementDesc.push_back({"WEIGHTS", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 60, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0});
		InputElementDesc.push_back({"BONEINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT, 0, 72, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0});
	}
	DirectXPipelineState->BindInputLayout(InputElementDesc.data(), static_cast<UINT>(InputElementDesc.size()));

	auto& Desc = DirectXPipelineState->GetGPSDesc();
	Desc.RTVFormats[0] = bPoint ? DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_UNKNOWN;
	Desc.NumRenderTargets = bPoint ? 1 : 0;
	Desc.SampleDesc = {1, 0};
	if (bPoint)
	{
		DirectXPipelineState->Build(bSkinned ? PointLightShadowSkinned : PointLightShadow);
		return;
	}

	// guoyu:平面阴影在深度写入时加小幅偏移，兼顾斜面自阴影与接触阴影。
	Desc.RasterizerState.DepthBias = 1000;
	Desc.RasterizerState.SlopeScaledDepthBias = 1.f;
	DirectXPipelineState->Build(bSkinned ? OrthogonalShadowSkinned : OrthogonalShadow);
	Desc.RasterizerState.DepthBias = 250;
	DirectXPipelineState->Build(bSkinned ? PerspectiveShadowSkinned : PerspectiveShadow);
}

void FOpaqueShadowRenderLayer::DrawCasters(FRenderLayerManage& Layers, float DeltaTime,
	EPipelineState StaticState, EPipelineState SkinnedState)
{
	Layers.ResetPSO(RENDERLAYER_SHADOW_RENDER, StaticState);
	Layers.DrawMesh(DeltaTime, RENDERLAYER_OPAQUE, RC_Shadow);
	Layers.DrawMesh(DeltaTime, RENDERLAYER_TRANSPARENT, RC_Shadow);
	Layers.DrawMesh(DeltaTime, RENDERLAYER_OPAQUE_REFLECTOR, RC_Shadow);

	// guoyu:蒙皮阴影的顶点格式独立，切换 PSO 后继续使用本帧骨骼常量。
	Layers.ResetPSO(RENDERLAYER_SHADOW_RENDER, SkinnedState);
	Layers.DrawMesh(DeltaTime, RENDERLAYER_SKINNED_OPAQUE, RC_Shadow);
}

void FOpaqueShadowRenderLayer::ResetPSO()
{
	DirectXPipelineState->ResetPSO(OrthogonalShadow);
}

void FOpaqueShadowRenderLayer::ResetPSO(EPipelineState InPipelineState)
{
	DirectXPipelineState->ResetPSO(InPipelineState);
}
