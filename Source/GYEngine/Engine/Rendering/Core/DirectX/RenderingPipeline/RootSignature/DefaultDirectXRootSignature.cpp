#include "DefaultDirectXRootSignature.h"
#include "../RenderingPipelineType.h"

FDefaultDirectXRootSignature::FDefaultDirectXRootSignature()
{

}

void FDefaultDirectXRootSignature::BuildRootSignature(UINT InTextureNum)
{
    //构建根签名
    CD3DX12_ROOT_PARAMETER RootParam[Signature_DefaultCount];
   
    //texture描述表
    CD3DX12_DESCRIPTOR_RANGE DescriptorRangeTextureSRV;
    DescriptorRangeTextureSRV.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 
        InTextureNum, 4);

    //SSAO
    CD3DX12_DESCRIPTOR_RANGE DescriptorSSAOMapSRV;
    DescriptorSSAOMapSRV.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 3);

    //静态CubeMap
    CD3DX12_DESCRIPTOR_RANGE DescriptorRangeCubeMapSRV;
    DescriptorRangeCubeMapSRV.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

    //ShadowMap
    CD3DX12_DESCRIPTOR_RANGE DescriptorShadowMapSRV;
    DescriptorShadowMapSRV.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 2);

    //ShadowCubeMap
    CD3DX12_DESCRIPTOR_RANGE DescriptorShadowCubeMapSRV;
    DescriptorShadowCubeMapSRV.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);

    CD3DX12_DESCRIPTOR_RANGE EnvironmentLightingSRV;
    EnvironmentLightingSRV.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 6, 0, 2);

    CD3DX12_DESCRIPTOR_RANGE DeferredTextures;
    DeferredTextures.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, DeferredRenderTargetCount, 0, 4);

    RootParam[Signature_Object].InitAsConstantBufferView(0);//对象
    RootParam[Signature_ObjectSkinned].InitAsConstantBufferView(1);//蒙皮
    RootParam[Signature_Viewport].InitAsConstantBufferView(2);//视口
    RootParam[Signature_Light].InitAsConstantBufferView(3);//灯光
    RootParam[Signature_Fog].InitAsConstantBufferView(4);//雾

    //t
    RootParam[Signature_Material].InitAsShaderResourceView(0,1);//材质

    //2D贴图
    RootParam[Signature_Texture2D].InitAsDescriptorTable(1, &DescriptorRangeTextureSRV, D3D12_SHADER_VISIBILITY_PIXEL);
   
    //CubeMap贴图
    RootParam[Signature_CubeMapTexture].InitAsDescriptorTable(1, &DescriptorRangeCubeMapSRV, D3D12_SHADER_VISIBILITY_PIXEL);
   
    //ShadowMap
    RootParam[Signature_ShadowMap].InitAsDescriptorTable(1, &DescriptorShadowMapSRV, D3D12_SHADER_VISIBILITY_PIXEL);
    
    //ShadowCubeMap
    RootParam[Signature_ShadowCubeMap].InitAsDescriptorTable(1, &DescriptorShadowCubeMapSRV, D3D12_SHADER_VISIBILITY_PIXEL);

    //SSAO
    RootParam[Signature_SSAO].InitAsDescriptorTable(1, &DescriptorSSAOMapSRV, D3D12_SHADER_VISIBILITY_PIXEL);
    RootParam[Signature_EnvironmentLighting].InitAsDescriptorTable(1, &EnvironmentLightingSRV, D3D12_SHADER_VISIBILITY_PIXEL);
    RootParam[Signature_UsePrecomputedEnvironment].InitAsConstants(2, 0, 2, D3D12_SHADER_VISIBILITY_PIXEL);
    RootParam[Signature_UseIndoorBounce].InitAsConstants(7, 0, 3, D3D12_SHADER_VISIBILITY_PIXEL);
    RootParam[Signature_AdvancedShadows].InitAsConstantBufferView(1, 3, D3D12_SHADER_VISIBILITY_PIXEL);
    RootParam[Signature_UseVolumetricLighting].InitAsConstants(3, 2, 3, D3D12_SHADER_VISIBILITY_PIXEL);
    RootParam[Signature_LocalReflectionProbes].InitAsConstants(8, 3, 3, D3D12_SHADER_VISIBILITY_PIXEL);
    RootParam[Signature_DeferredTextures].InitAsDescriptorTable(1, &DeferredTextures, D3D12_SHADER_VISIBILITY_PIXEL);
    
    //构建静态采样
    StaticSamplerObject.BuildStaticSampler();

    CD3DX12_ROOT_SIGNATURE_DESC RootSignatureDesc(
        Signature_DefaultCount,
        RootParam,
        StaticSamplerObject.GetSize(),//采样数量
        StaticSamplerObject.GetData(),//采样PTR
        D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

    //创建
    ComPtr<ID3DBlob> SerializeRootSignature;
    ComPtr<ID3DBlob> ErrorBlob;
    D3D12SerializeRootSignature(
        &RootSignatureDesc,
        D3D_ROOT_SIGNATURE_VERSION_1,
        SerializeRootSignature.GetAddressOf(),
        ErrorBlob.GetAddressOf());

    if (ErrorBlob)
    {
       char *p = (char*)ErrorBlob->GetBufferPointer();
       Engine_Log_Error("%s", p);
    }

    //创建
    GetD3D12Device()->CreateRootSignature(
        0,
        SerializeRootSignature->GetBufferPointer(),
        SerializeRootSignature->GetBufferSize(),
        IID_PPV_ARGS(&RootSignature));
}

void FDefaultDirectXRootSignature::PreDraw(float DeltaTime)
{
    Super::PreDraw(DeltaTime);
}

void FDefaultDirectXRootSignature::Draw(float DeltaTime)
{
}

void FDefaultDirectXRootSignature::PostDraw(float DeltaTime)
{
}
