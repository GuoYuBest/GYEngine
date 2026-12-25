#include "MaterialConstantBuffer.h"
#include "../../../Math/EngineMath.h"

FMaterialConstantBuffer::FMaterialConstantBuffer()
	:MaterialType(0)
	,BaseColor(1.f, 1.f, 1.f,1.f)
	,Roughness(0.2f)
	,BaseColorIndex(-1)
	,NormalIndex(-1)
	,SpecularIndex(-1)
	,FresnelF0(0.04f, 0.04f, 0.04f)
	,Transparency(1.f)
	,TransformInformation(EngineMath::IdentityMatrix4x4())
	,Refraction(1.1f)
	,Metallicity(0.2f, 0.2f, 0.2f)
	,BaseColorNeedsSrgbDecode(0)
{
}

static_assert(sizeof(FMaterialConstantBuffer) == 160, "Material constant buffer must match the shader layout");

bool FMaterialConstantBuffer::NeedsSrgbDecode(DXGI_FORMAT Format)
{
	// guoyu:旧式颜色 DDS 多为未标注的 UNORM，已标注 sRGB 的贴图由 GPU 解码。
	switch (Format)
	{
	case DXGI_FORMAT_R8G8B8A8_UNORM:
	case DXGI_FORMAT_B8G8R8A8_UNORM:
	case DXGI_FORMAT_B8G8R8X8_UNORM:
	case DXGI_FORMAT_BC1_UNORM:
	case DXGI_FORMAT_BC2_UNORM:
	case DXGI_FORMAT_BC3_UNORM:
	case DXGI_FORMAT_BC7_UNORM:
		return true;
	default:
		return false;
	}
}
