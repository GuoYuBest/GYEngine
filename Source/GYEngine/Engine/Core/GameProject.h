#pragma once

#include "CoreMacro.h"
#include <filesystem>
#include <string>

#if EDITOR_ENGINE
#include "../Config/EngineRenderConfig.h"

struct FGameProject
{
	static constexpr wchar_t FileExtension[] = L".gyproject";

	static bool Create(const std::filesystem::path& ProjectFile, std::string& Error);
	static bool Read(const std::filesystem::path& ProjectFile, FGameProject& Out, std::string& Error);
	static bool Open(const std::filesystem::path& ProjectFile, std::string& Error);
	static const FGameProject* GetActive();
	static bool SetStartupLevel(const std::filesystem::path& Level, std::string& Error);
	static bool SetRenderPipeline(ERenderPipeline Pipeline, std::string& Error);
	static bool IsProjectLevel(const std::filesystem::path& Level, bool bExisting);
	static bool EnableTypeScript(const std::filesystem::path& ProjectFile, std::string& Error);
	static bool HasTypeScript();
	static bool CompileTypeScript(std::filesystem::path& CompiledScript, std::string& Error, bool bPlaySnapshot = false);
	static bool GenerateSolution(const std::filesystem::path& ProjectFile, std::string& Error);

	std::filesystem::path FilePath;
	std::filesystem::path StartupLevel;
	std::filesystem::path EngineExecutable;
	std::string Name;
	ERenderPipeline RenderPipeline = ERenderPipeline::Forward;

private:
	static bool ReadDescriptor(const std::filesystem::path& ProjectFile, FGameProject& Out,
		std::string& Error, bool bRequireStartupLevel);
};
#endif
