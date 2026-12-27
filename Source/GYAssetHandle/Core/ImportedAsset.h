#pragma once

#include "../GYAssetHandleMacro.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace ImportedAsset
{
	enum class EType : uint8_t
	{
		NotImported = 0,
		Invalid = 1,
		Obj = 2,
		Dds = 3,
		Fbx = 4,
		Material = 5,
	};

	using FValidatePayload = std::function<bool(EType, const std::vector<uint8_t>&, std::string&)>;

	GYASSETHANDLE_API EType GetType(const std::filesystem::path& Path);
	GYASSETHANDLE_API bool Read(const std::filesystem::path& Path, EType ExpectedType, std::vector<uint8_t>& OutPayload);
	GYASSETHANDLE_API bool Import(const std::filesystem::path& Source, const std::filesystem::path& Directory,
		const FValidatePayload& Validate, std::filesystem::path& OutPath, std::string& OutError);

	// Shared package writer for authored material assets.
	bool WriteMaterialPackage(const std::filesystem::path& Path, const std::vector<uint8_t>& Payload,
		bool bReplace, std::filesystem::path& OutPath, std::string& OutError);
}
