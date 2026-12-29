#include "AssetFileDirectory.h"
#include "../../../Engine/Core/Level.h"
#include "Core/AssetPackage.h"

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

namespace
{
	bool TryGetNativePath(const fs::path& InPath, std::string& OutPath)
	{
		try
		{
			OutPath = InPath.generic_string();
			return fs::path(OutPath).generic_wstring() == InPath.generic_wstring();
		}
		catch (const std::system_error&)
		{
			return false;
		}
	}

	std::shared_ptr<FFileDirectory> ScanDirectory(const fs::path& InPath)
	{
		auto Directory = std::make_shared<FFileDirectory>();
		if (!TryGetNativePath(InPath, Directory->FileDirectory))
		{
			return nullptr;
		}

		Directory->FileDirectory += '/';
		Directory->PathHead = InPath.filename().u8string();

		std::error_code ScanError;
		const auto Options = fs::directory_options::skip_permission_denied;
		// guoyu:构建新的目录快照，跳过重解析点，避免目录树走到 Content 外部。
		for (fs::directory_iterator Iter(InPath, Options, ScanError), End;
			!ScanError && Iter != End; Iter.increment(ScanError))
		{
			const fs::path& Path = Iter->path();
			const DWORD Attributes = GetFileAttributesW(Path.c_str());
			if (Attributes == INVALID_FILE_ATTRIBUTES || (Attributes & FILE_ATTRIBUTE_REPARSE_POINT))
			{
				continue;
			}

			if (Attributes & FILE_ATTRIBUTE_DIRECTORY)
			{
				if (auto Child = ScanDirectory(Path))
				{
					Directory->Directorys.push_back(std::move(Child));
				}
			}
			else if (_wcsicmp(Path.extension().c_str(), CAssetPackage::FileExtension) == 0)
			{
				std::string AssetPath;
				if (TryGetNativePath(Path, AssetPath))
				{
					Directory->Assets.push_back({ std::move(AssetPath), ImportedAsset::GetType(Path) });
				}
			}
			else if (_wcsicmp(Path.extension().c_str(), CLevel::FileExtension) == 0)
			{
				Directory->Assets.push_back({ Path.generic_u8string(), ImportedAsset::EType::NotImported, EBrowserAssetKind::Level });
			}
			else if (_wcsicmp(Path.extension().c_str(), L".wav") == 0)
			{
				Directory->Assets.push_back({ Path.generic_u8string(), ImportedAsset::EType::NotImported, EBrowserAssetKind::Wave });
			}
			else if (_wcsicmp(Path.extension().c_str(), CLevel::PrefabExtension) == 0)
			{
				Directory->Assets.push_back({ Path.generic_u8string(), ImportedAsset::EType::NotImported, EBrowserAssetKind::Prefab });
			}
		}

		std::sort(Directory->Assets.begin(), Directory->Assets.end(),
			[](const auto& Left, const auto& Right) { return Left.Path < Right.Path; });
		std::sort(Directory->Directorys.begin(), Directory->Directorys.end(),
			[](const auto& Left, const auto& Right)
			{
				return Left->PathHead < Right->PathHead;
			});
		return Directory;
	}
}

std::shared_ptr<FFileDirectory> FFileDirectory::Scan(const std::string& InRootPath)
{
	fs::path RootPath = fs::path(InRootPath).lexically_normal();
	if (!RootPath.has_filename() && RootPath != RootPath.root_path())
	{
		RootPath = RootPath.parent_path();
	}

	const DWORD Attributes = GetFileAttributesW(RootPath.c_str());
	if (Attributes == INVALID_FILE_ATTRIBUTES || !(Attributes & FILE_ATTRIBUTE_DIRECTORY)
		|| (Attributes & FILE_ATTRIBUTE_REPARSE_POINT))
	{
		return nullptr;
	}

	return ScanDirectory(RootPath);
}

std::shared_ptr<FFileDirectory> FFileDirectory::FindDirectory(const std::string& InPath)
{
	if (FileDirectory == InPath)
	{
		return shared_from_this();
	}

	for (const auto& Child : Directorys)
	{
		if (auto Match = Child->FindDirectory(InPath))
		{
			return Match;
		}
	}
	return nullptr;
}
