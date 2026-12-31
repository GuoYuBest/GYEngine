#pragma once

#include <filesystem>
#include <string>
#include <string_view>

enum class ERenderPipeline { Forward, Deferred };

const char* GetRenderPipelineName(ERenderPipeline Pipeline);
bool ParseRenderPipeline(std::string_view Name, ERenderPipeline& Pipeline);

struct FEngineRenderConfig
{
	FEngineRenderConfig();

	static constexpr float MaximumSkyLightIntensity = 8.f;

	int ClientWidth;
	int ClientHeight;
	int RefreshRate;
	int SwapChainCount;
	ERenderPipeline RenderPipeline = ERenderPipeline::Forward;
	bool bEnableSSAO;
	bool bIndoorLightingScene = false;
	bool bEnableIndoorBounce = false;
	bool bUseBuiltInIndoorBounce = true;
	bool bEnableCascadedShadows = false;
	bool bEnableSoftShadows = false;
	bool bEnablePointShadowFiltering = false;
	bool bEnableVolumetricLighting = false;
	bool bEnableScreenSpaceReflections = false;
	bool bEnableScreenSpaceIndirectLighting = false;
	bool bEnableLocalReflectionProbes = false;
	bool bUseAlternateIndoorLayout = false;
	bool bEnableTestAreaLight = true;
	float SkyLightIntensity = 1.f;
	std::string SkyTextureKey;
	std::filesystem::path IndoorBouncePath;
	unsigned int IndoorBakeRevision = 0;

	static FEngineRenderConfig* GetRenderConfig();
	static void Destroy();
private:
	static FEngineRenderConfig* RenderConfig;
};
