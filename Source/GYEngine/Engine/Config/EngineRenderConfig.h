#pragma once

struct FEngineRenderConfig
{
	FEngineRenderConfig();

	int ClientWidth;
	int ClientHeight;
	int RefreshRate;
	int SwapChainCount;
	bool bEnableSSAO;

	static FEngineRenderConfig* GetRenderConfig();
	static void Destroy();
private:
	static FEngineRenderConfig* RenderConfig;
};