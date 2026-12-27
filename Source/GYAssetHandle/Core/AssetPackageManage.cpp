#include "AssetPackageManage.h"
#include "AssetAssistLibrary.h"
#include "ImportedAsset.h"

#include <filesystem>

FAssetPackageManage* FAssetPackageManage::Instance = nullptr;

FAssetPackageManage* FAssetPackageManage::Get()
{
	if (!Instance)
	{
		Instance = new FAssetPackageManage();
	}

	return Instance;
}

void FAssetPackageManage::Tick(float DeltaTime)
{
	bool bExit = false;
	std::map<string, CAssetPackage*> TmpPackags;
	for (auto& Tmp : Instance->Packages)
	{
		if (!Tmp.second || Tmp.second->IsPeriodOfDestruction())
		{
			bExit = true;
		}
		else
		{
			TmpPackags.insert(Tmp);
		}
	}

	//通过赋值的方式来删除
	if (bExit)
	{
		Instance->Packages = TmpPackags;
	}
}

void FAssetPackageManage::Destroy()
{
	if (Instance)
	{
		delete Instance;
	}

	Instance = nullptr;
}

void FAssetPackageManage::Initialize()
{
	namespace fs = std::filesystem;
	const fs::path ContentPath(FEnginePathHelper::GetEngineContentPath());
	std::error_code Error;
	for (fs::recursive_directory_iterator File(ContentPath, fs::directory_options::skip_permission_denied, Error), End;
		!Error && File != End; File.increment(Error))
	{
		const fs::path& Path = File->path();
		const DWORD Attributes = GetFileAttributesW(Path.c_str());
		if (Attributes == INVALID_FILE_ATTRIBUTES || (Attributes & FILE_ATTRIBUTE_REPARSE_POINT))
		{
			File.disable_recursion_pending();
			continue;
		}
		if ((Attributes & FILE_ATTRIBUTE_DIRECTORY) ||
			_wcsicmp(Path.extension().c_str(), CAssetPackage::FileExtension) != 0)
		{
			continue;
		}
		if (ImportedAsset::GetType(Path) != ImportedAsset::EType::NotImported)
		{
			continue;
		}

		try
		{
			const std::string Directory = Path.parent_path().generic_string();
			const std::string Name = Path.stem().string();
			if (fs::path(Directory) == fs::path(Path.parent_path().generic_wstring()) &&
				fs::path(Name) == Path.stem())
			{
				if (!AssetAssistLibrary::LoadAssetPackage(Directory, Name))
				{
					log_warning("Could not load blueprint package: %s", Path.string().c_str());
				}
			}
		}
		catch (const fs::filesystem_error&)
		{
			// guoyu:窄字符路径须能往返转换，无法表示的文件名跳过登记。
		}
	}
}

CAssetPackage* FAssetPackageManage::AddPackage(const string& InName, CAssetPackage* InPackage)
{
	if (InPackage && InName.length() > 0)
	{
		if (!ContainsPackage(InName))
		{
			Packages.insert({ InName,InPackage });

			return InPackage;
		}
	}

	return nullptr;
}

CAssetPackage* FAssetPackageManage::AddNewBlueprint(const string& InName, CAssetPackage* InPackage,
	const std::wstring& InPath, const string& InParentObjectName)
{
	// guoyu:先预留登记位置，文件提交成功后才让查询拿到蓝图包。
	auto Insertion = Packages.emplace(InName, nullptr);
	if (!Insertion.second)
	{
		return nullptr;
	}

	if (!InPackage->SaveNewBlueprint(InPath, InParentObjectName))
	{
		Packages.erase(Insertion.first);
		return nullptr;
	}

	Insertion.first->second = InPackage;
	return InPackage;
}

CAssetPackage* FAssetPackageManage::FindPackage(const string& InPackageName)
{
	return FindPackageSafe(InPackageName);
}

CAssetPackage* FAssetPackageManage::FindPackageSafe(const string& InPackageName)
{
	auto Iter = Instance->Packages.find(InPackageName);
	if (Iter != Instance->Packages.end())
	{
		return Iter->second;
	}

	return nullptr;
}

CAssetPackage* FAssetPackageManage::FindPackageByPath(const std::wstring& InPath) const
{
	for (const auto& Entry : Packages)
	{
		if (Entry.second)
		{
			const std::wstring PackagePath = Entry.second->GetPackagePath();
			if (!PackagePath.empty() && _wcsicmp(PackagePath.c_str(), InPath.c_str()) == 0)
			{
				return Entry.second;
			}
		}
	}
	return nullptr;
}

bool FAssetPackageManage::RemovePackage(const string& InPackageName, CAssetPackage* InPackage)
{
	const auto Iter = Packages.find(InPackageName);
	if (!InPackage || Iter == Packages.end() || Iter->second != InPackage)
	{
		return false;
	}
	Packages.erase(Iter);

	// guoyu:资源包可注销，已生成 Actor 使用的 ClassObject 继续保留。
	delete InPackage;
	return true;
}

bool FAssetPackageManage::ContainsPackage(const string& InPackageName)
{
	return FindPackageSafe(InPackageName) != nullptr;
}

bool FAssetPackageManage::ContainsPackageIgnoringCase(const string& InPackageName) const
{
	for (const auto& Package : Packages)
	{
		if (Package.second && _stricmp(Package.first.c_str(), InPackageName.c_str()) == 0)
		{
			return true;
		}
	}
	return false;
}
