#include "EngineRenderConfig.h"

FEngineRenderConfig* FEngineRenderConfig::RenderConfig = nullptr;

const char* GetRenderPipelineName(ERenderPipeline Pipeline)
{
	switch (Pipeline)
	{
	case ERenderPipeline::Forward: return "forward";
	case ERenderPipeline::Deferred: return "deferred";
	}
	return "";
}

bool ParseRenderPipeline(std::string_view Name, ERenderPipeline& Pipeline)
{
	if (Name == GetRenderPipelineName(ERenderPipeline::Forward))
	{
		Pipeline = ERenderPipeline::Forward;
		return true;
	}
	if (Name == GetRenderPipelineName(ERenderPipeline::Deferred))
	{
		Pipeline = ERenderPipeline::Deferred;
		return true;
	}
	return false;
}

FEngineRenderConfig::FEngineRenderConfig()
	:ClientWidth(1920)
	,ClientHeight(1080)
	,RefreshRate(60)
	,SwapChainCount(2)
	,bEnableSSAO(false)
{
}

FEngineRenderConfig* FEngineRenderConfig::GetRenderConfig()
{
	if (!RenderConfig)
	{
		RenderConfig = new FEngineRenderConfig();
	}

	return RenderConfig;
}

void FEngineRenderConfig::Destroy()
{
	if (RenderConfig)
	{
		delete RenderConfig;
		RenderConfig = nullptr;
	}
}
