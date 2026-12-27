#pragma once

class CWorld;

namespace DirectX
{
	struct XMFLOAT3;
}

void PopulateAdvancedLightingScene(CWorld& World, DirectX::XMFLOAT3& Eye, DirectX::XMFLOAT3& Target,
	bool bEnableAreaLight = true);
