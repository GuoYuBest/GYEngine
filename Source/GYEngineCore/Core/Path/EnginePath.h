#pragma once

#include "GYEngineCoreMacro.h"
#include "GYEngineCore.h"

struct GYENGINECORE_API FEnginePathHelper
{
	static bool IsGameExecutable();

	static std::string GetEngineRootPath();

	static std::string GetEngineBinariesPath();

	static std::string GetEngineLogsPath();

	static std::string GetEngineSourcePath();

	static std::string GetEngineIntermediatePath();

	static std::string GetEngineCodeReflectionPath();

	static std::string GetEngineContentPath();

	static std::wstring GetEngineShadersPath();

	static std::string ResolveAbsolutePath(const std::string &InPath);
};
