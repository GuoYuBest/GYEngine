#include "AssetAssistLibrary.h"
#include "AssetPackage.h"
#include "AssetPackageManage.h"
#include "ImportedAsset.h"
#include "CodeReflection/ClassManage.h"
#include "CoreObject/ClassObject.h"

#include <filesystem>
#include <memory>
#include <mutex>

namespace
{
	namespace fs = std::filesystem;
	std::mutex BlueprintFileMutex;

	bool IsValidBlueprintName(const std::string& Name)
	{
		if (Name.empty() || Name.size() > 64)
		{
			return false;
		}

		for (const char Ch : Name)
		{
			if (!(Ch >= 'a' && Ch <= 'z') && !(Ch >= 'A' && Ch <= 'Z') &&
				!(Ch >= '0' && Ch <= '9') && Ch != '-' && Ch != '_')
			{
				return false;
			}
		}

		for (const char* Reserved : { "CON", "PRN", "AUX", "NUL" })
		{
			if (_stricmp(Name.c_str(), Reserved) == 0)
			{
				return false;
			}
		}

		return !(Name.size() == 4 && Name[3] >= '0' && Name[3] <= '9' &&
			(_strnicmp(Name.c_str(), "COM", 3) == 0 || _strnicmp(Name.c_str(), "LPT", 3) == 0));
	}

	bool FindBlueprintFile(const fs::path& ContentPath, const fs::path& Name, std::error_code& Error)
	{
		for (fs::recursive_directory_iterator Entry(ContentPath, fs::directory_options::skip_permission_denied, Error), End;
			!Error && Entry != End; Entry.increment(Error))
		{
			const fs::path& Path = Entry->path();
			const DWORD Attributes = GetFileAttributesW(Path.c_str());
			if (Attributes == INVALID_FILE_ATTRIBUTES || (Attributes & FILE_ATTRIBUTE_REPARSE_POINT))
			{
				Entry.disable_recursion_pending();
				continue;
			}
			if (!(Attributes & FILE_ATTRIBUTE_DIRECTORY) &&
				_wcsicmp(Path.extension().c_str(), CAssetPackage::FileExtension) == 0 &&
				_wcsicmp(Path.stem().c_str(), Name.c_str()) == 0 &&
				ImportedAsset::GetType(Path) == ImportedAsset::EType::NotImported)
			{
				return true;
			}
		}

		return false;
	}

	bool ResolveExistingBlueprintPath(const std::string& InAssetPath, fs::path& OutPath, std::string& OutError)
	{
		const fs::path RequestedPath(InAssetPath);
		if (_wcsicmp(RequestedPath.extension().c_str(), CAssetPackage::FileExtension) != 0)
		{
			OutError = "Select a blueprint file with a " + fs::path(CAssetPackage::FileExtension).string() + " extension.";
			return false;
		}

		const DWORD Attributes = GetFileAttributesW(RequestedPath.c_str());
		if (Attributes == INVALID_FILE_ATTRIBUTES || (Attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
		{
			OutError = "The selected blueprint is missing, inaccessible, or not a regular file.";
			return false;
		}

		std::error_code Error;
		const fs::path ContentPath = fs::canonical(FEnginePathHelper::GetEngineContentPath(), Error);
		if (Error)
		{
			OutError = "The project's Content directory is unavailable.";
			return false;
		}

		OutPath = fs::canonical(RequestedPath, Error);
		if (Error || !fs::is_regular_file(OutPath, Error))
		{
			OutError = "The selected blueprint could not be resolved.";
			return false;
		}

		const fs::path RelativePath = OutPath.lexically_relative(ContentPath);
		if (RelativePath.empty() || RelativePath.is_absolute() || *RelativePath.begin() == L"..")
		{
			OutError = "Blueprint files must be inside Content.";
			return false;
		}

		if (ImportedAsset::GetType(OutPath) != ImportedAsset::EType::NotImported)
		{
			OutError = "The selected file is not a blueprint package.";
			return false;
		}

		return true;
	}

	std::string RelativeDirectoryName(const fs::path& Directory)
	{
		return Directory.empty() || Directory == L"." ? std::string() : Directory.generic_string() + '/';
	}
}

namespace AssetAssistLibrary
{
	CAssetPackage* CreateAssetPackage()
	{
		FCreateObjectParam ClassParam;
		return CreateObject<CAssetPackage>(ClassParam, new CAssetPackage(0));
	}

	CAssetPackage* CreateAssetPackage(
		const std::string& InLocalPath, 
		const std::string& InAssetName,
		int ClassSelectedIndex)
	{
		CAssetPackage *AssetPackage = CreateAssetPackage();
		AnalysisPackageString(AssetPackage, InLocalPath, InAssetName);
		
		auto Tmp = FAssetClassManage::AddClass(FClassManage::Get(ClassSelectedIndex));

		AssetPackage->SetClassObject(Tmp.second);

		return FAssetPackageManage::Get()->AddPackage(InAssetName, AssetPackage);
	}

	CAssetPackage* CreateAndSaveBlueprint(
		const std::string& InLocalPath,
		const std::string& InAssetName,
		int ClassSelectedIndex,
		std::string& OutError)
	{
		const std::lock_guard<std::mutex> Lock(BlueprintFileMutex);
		OutError.clear();

		if (!IsValidBlueprintName(InAssetName))
		{
			OutError = "Use 1-64 letters, digits, underscores or hyphens. Windows device names are reserved.";
			return nullptr;
		}

		FClassID* ClassID = FClassManage::Get(ClassSelectedIndex);
		if (!ClassID || !ClassID->ClassObject || !ClassID->ClassObject->RegisterClassObjectDelegate.IsBound())
		{
			OutError = "Select a valid parent class.";
			return nullptr;
		}

		std::error_code Error;
		const fs::path ContentPath = fs::canonical(FEnginePathHelper::GetEngineContentPath(), Error);
		if (Error || !fs::is_directory(ContentPath, Error) || Error)
		{
			OutError = "The project's Content directory is unavailable.";
			return nullptr;
		}

		const fs::path TargetDirectory = fs::canonical(InLocalPath, Error);
		if (Error || !fs::is_directory(TargetDirectory, Error) || Error)
		{
			OutError = "Select an existing directory in Content.";
			return nullptr;
		}

		const fs::path RelativeDirectory = TargetDirectory.lexically_relative(ContentPath);
		if (RelativeDirectory.empty() || RelativeDirectory.is_absolute() || *RelativeDirectory.begin() == L"..")
		{
			OutError = "Blueprints must be created inside Content.";
			return nullptr;
		}

		FAssetPackageManage* PackageManager = FAssetPackageManage::Get();
		if (PackageManager->ContainsPackageIgnoringCase(InAssetName) || FindBlueprintFile(ContentPath, fs::path(InAssetName), Error))
		{
			OutError = "A blueprint with that name already exists in Content.";
			return nullptr;
		}
		if (Error)
		{
			OutError = "Failed to check existing files in Content.";
			return nullptr;
		}

		CCoreMinimalObject* ParentDefaultObject = ClassID->ClassObject->GetDefaultObject();
		if (!ParentDefaultObject || ParentDefaultObject->GetName().empty())
		{
			OutError = "The selected parent class is unavailable.";
			return nullptr;
		}

		const fs::path AssetPath = TargetDirectory / (fs::path(InAssetName).native() + CAssetPackage::FileExtension);
		std::unique_ptr<CAssetPackage> NewPackage(CreateAssetPackage());
		NewPackage->SetAssetName(InAssetName);
		NewPackage->SetAssetRelativePath(RelativeDirectoryName(RelativeDirectory));

		std::unique_ptr<CClassObject, decltype(&FAssetClassManage::DiscardUnpublishedClass)> NewClass(
			FAssetClassManage::AddClass(ClassID).second, &FAssetClassManage::DiscardUnpublishedClass);
		NewPackage->SetClassObject(NewClass.get());

		CAssetPackage* PublishedPackage = PackageManager->AddNewBlueprint(
			InAssetName, NewPackage.get(), AssetPath.native(), ParentDefaultObject->GetName());
		if (!PublishedPackage)
		{
			OutError = PackageManager->ContainsPackageIgnoringCase(InAssetName) || fs::exists(AssetPath, Error)
				? "A file or blueprint with that name already exists."
				: "Could not save the blueprint. Check that the folder is writable.";
			return nullptr;
		}

		NewClass.release();
		NewPackage.release();
		return PublishedPackage;
	}

	CAssetPackage* LoadAssetPackage(const std::string& InLocalPath, const std::string& InAssetName)
	{
		FAssetPackageManage* PackageManager = FAssetPackageManage::Get();
		std::unique_ptr<CAssetPackage> AssetPackage(CreateAssetPackage());
		AnalysisPackageString(AssetPackage.get(), InLocalPath, InAssetName);

		const std::wstring PackagePath = AssetPackage->GetPackagePath();
		if (PackagePath.empty())
		{
			return nullptr;
		}
		if (CAssetPackage* ExistingPackage = PackageManager->FindPackageByPath(PackagePath))
		{
			return ExistingPackage;
		}
		if (PackageManager->ContainsPackageIgnoringCase(InAssetName))
		{
			return nullptr;
		}

		if (!AssetPackage->Load() || !PackageManager->AddPackage(InAssetName, AssetPackage.get()))
		{
			return nullptr;
		}

		return AssetPackage.release();
	}

	CAssetPackage* FindBlueprintByPath(const std::string& InAssetPath)
	{
		fs::path AssetPath;
		std::string Error;
		if (!ResolveExistingBlueprintPath(InAssetPath, AssetPath, Error))
		{
			return nullptr;
		}
		return FAssetPackageManage::Get()->FindPackageByPath(AssetPath.native());
	}

	bool DeleteBlueprint(const std::string& InAssetPath, std::string& OutClosedAssetName, std::string& OutError)
	{
		const std::lock_guard<std::mutex> Lock(BlueprintFileMutex);
		OutClosedAssetName.clear();
		OutError.clear();

		fs::path AssetPath;
		if (!ResolveExistingBlueprintPath(InAssetPath, AssetPath, OutError))
		{
			return false;
		}

		FAssetPackageManage* PackageManager = FAssetPackageManage::Get();
		CAssetPackage* Package = PackageManager->FindPackageByPath(AssetPath.native());
		std::string LoadedName = Package ? Package->GetAssetName() : std::string();
		if (!DeleteFileW(AssetPath.c_str()))
		{
			OutError = "Could not delete the blueprint file. Check its permissions and whether it is in use.";
			return false;
		}

		if (PackageManager->RemovePackage(LoadedName, Package))
		{
			OutClosedAssetName = std::move(LoadedName);
		}
		return true;
	}

	void AnalysisPackageString(CAssetPackage* InPackage, const std::string& InLocalPath, const std::string& InAssetName)
	{
		if (InPackage)
		{
			const fs::path ContentDirectory = fs::path(FEnginePathHelper::GetEngineContentPath()).lexically_normal();
			fs::path LocalDirectory = fs::path(InLocalPath).lexically_normal();
			if (!LocalDirectory.has_filename())
			{
				LocalDirectory = LocalDirectory.parent_path();
			}

			const fs::path RelativeDirectory = LocalDirectory.lexically_relative(ContentDirectory);
			InPackage->SetAssetName(InAssetName);
			InPackage->SetAssetRelativePath(RelativeDirectoryName(RelativeDirectory));
		}
	}

	CClassObject* FindClass(const std::string& InAssetClassName)
	{
		if (CAssetPackage* AssetPackage = FAssetPackageManage::Get()->FindPackageSafe(InAssetClassName))
		{
			return AssetPackage->GetClassObject();
		}

		return nullptr;
	}

	CCoreMinimalObject* FindObject(const std::string& InAssetClassName)
	{
		if (CClassObject* InClass = FindClass(InAssetClassName))
		{
			return InClass->GetDefaultObject();
		}

		return nullptr;
	}
}
