#pragma once

class CWorld;

void PopulateDefaultScene(CWorld& World);
void PopulateNewLevelScene(CWorld& World);

namespace DirectX
{
	struct XMFLOAT3;
}

enum class ELightingBaselineScene
{
	Material,
	Outdoor,
	Indoor,
	IndoorAlternate,
	Advanced
};

void PopulateLightingBaselineScene(CWorld& World, ELightingBaselineScene Scene,
	DirectX::XMFLOAT3& Eye, DirectX::XMFLOAT3& Target);
