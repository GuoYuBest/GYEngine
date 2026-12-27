#pragma once

struct FEngineRenderConfig
{
	FEngineRenderConfig();

	int ClientWidth;
	int ClientHeight;
	int RefreshRate;
	int SwapChainCount;
	bool bEnableSSAO;
	bool bIndoorLightingScene = false;
	bool bEnableIndoorBounce = false;

	static FEngineRenderConfig* GetRenderConfig();
	static void Destroy();
private:
	static FEngineRenderConfig* RenderConfig;
};
