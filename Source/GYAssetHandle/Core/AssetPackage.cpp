#include "AssetPackage.h"
#include "ImportedAsset.h"
#include "CodeReflection/ClassManage.h"
#include "CoreObject/ClassObject.h"
#include "Archive/Archive.h"

#include <filesystem>
#include <fstream>
#include <limits>

namespace
{
	namespace fs = std::filesystem;

	bool WriteBlueprintFile(const fs::path& TargetPath, const vector<unsigned char>& Buffer, DWORD MoveFlags)
	{
		wchar_t TemporaryPath[MAX_PATH] = {};
		if (GetTempFileNameW(TargetPath.parent_path().c_str(), L"GYB", 0, TemporaryPath) == 0)
		{
			return false;
		}

		std::ofstream Output(fs::path{ TemporaryPath }, std::ios::binary | std::ios::trunc);
		Output.write(reinterpret_cast<const char*>(Buffer.data()), static_cast<std::streamsize>(Buffer.size()));
		Output.close();

		// guoyu:写完同一目录的临时文件后才提交，失败时保留原文件。
		if (Output && MoveFileExW(TemporaryPath, TargetPath.c_str(), MoveFlags | MOVEFILE_WRITE_THROUGH))
		{
			return true;
		}

		DeleteFileW(TemporaryPath);
		return false;
	}
}

CAssetPackage::CAssetPackage()
{
}

CAssetPackage::CAssetPackage(int)
{
}

std::wstring CAssetPackage::GetPackagePath() const
{
	const fs::path Name(AssetName);
	if (Name.empty() || Name != Name.filename() || Name == L"." || Name == L".." ||
		AssetName.find(':') != std::string::npos)
	{
		return {};
	}

	std::error_code Error;
	const fs::path ContentPath = fs::canonical(FEnginePathHelper::GetEngineContentPath(), Error);
	if (Error)
	{
		return {};
	}

	const fs::path Directory = fs::canonical(ContentPath / AssetRelativePath, Error);
	if (Error || !fs::is_directory(Directory, Error))
	{
		return {};
	}

	const fs::path Relative = Directory.lexically_relative(ContentPath);
	if (Relative.empty() || Relative.is_absolute() || *Relative.begin() == L"..")
	{
		return {};
	}
	return (Directory / (Name.native() + FileExtension)).native();
}

bool CAssetPackage::Save()
{
	const fs::path TargetPath(GetPackagePath());
	CCoreMinimalObject* DefaultObject = ClassObject ? ClassObject->GetDefaultObject() : nullptr;
	if (TargetPath.empty() || !DefaultObject)
	{
		return false;
	}

	const DWORD Attributes = GetFileAttributesW(TargetPath.c_str());
	if (Attributes != INVALID_FILE_ATTRIBUTES &&
		((Attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
			ImportedAsset::GetType(TargetPath) != ImportedAsset::EType::NotImported))
	{
		return false;
	}

	vector<unsigned char> Buffer;
	FArchive Archive(Buffer);
	SerializeContents(Archive, DefaultObject->GetName(), DefaultObject->GetNativeClass());
	return WriteBlueprintFile(TargetPath, Buffer, MOVEFILE_REPLACE_EXISTING);
}

bool CAssetPackage::SaveNewBlueprint(const std::wstring& InPath, const std::string& InParentObjectName)
{
	const std::wstring PackagePath = GetPackagePath();
	if (!ClassObject || InParentObjectName.empty() || PackagePath.empty() || _wcsicmp(PackagePath.c_str(), InPath.c_str()) != 0)
	{
		return false;
	}

	vector<unsigned char> Buffer;
	FArchive Archive(Buffer);
	FNativeClass EmptyBytecode;
	SerializeContents(Archive, InParentObjectName, EmptyBytecode);

	// guoyu:新资产只有在完整写入后才放到正式路径，已有的同名文件保留。
	return WriteBlueprintFile(fs::path(PackagePath), Buffer, 0);
}

void CAssetPackage::SerializeContents(FArchive& Archive, const std::string& DefaultObjectName, FNativeClass& Bytecode)
{
	// guoyu:资产头、蓝图图数据、函数字节码按固定顺序写入，读取端须保持同样的顺序。
	Archive << AssetName;
	Archive << AssetRelativePath;
	Archive << DefaultObjectName;
	Archive << ClassObject->GetName();
	Archive << BlueprintDatas;
	Bytecode.Serialize(Archive);
}

bool CAssetPackage::Load()
{
	const fs::path LoadPath(GetPackagePath());
	if (LoadPath.empty())
	{
		return false;
	}

	const DWORD Attributes = GetFileAttributesW(LoadPath.c_str());
	if (Attributes == INVALID_FILE_ATTRIBUTES || (Attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
	{
		return false;
	}

	std::ifstream Input(LoadPath, std::ios::binary | std::ios::ate);
	const std::streamoff Size = Input.tellg();
	if (Size <= 0 || Size > (std::numeric_limits<int>::max)())
	{
		return false;
	}

	vector<unsigned char> Buffer(static_cast<size_t>(Size));
	Input.seekg(0);
	if (!Input.read(reinterpret_cast<char*>(Buffer.data()), static_cast<std::streamsize>(Size)))
	{
		return false;
	}

	string DefaultObjectName;
	string ClassObjectName;
	vector<string> Graph;
	FNativeClass::FFunctionBytecode Bytecode;
	try
	{
		FArchive Archive(Buffer);
		string LegacyName;
		string LegacyRelativePath;
		// guoyu:旧文件头中的名称和目录仍参与格式读取，保存位置以实际载入路径为准。
		Archive >> LegacyName >> LegacyRelativePath >> DefaultObjectName >> ClassObjectName >> Graph;
		Bytecode = FNativeClass::ReadBytecode(Archive);
	}
	catch (const std::runtime_error&)
	{
		return false;
	}

	// guoyu:先用存档中的类名和默认对象名重建资产类，让后续字节码读取能找到已注册的函数。
	// guoyu:类名登记使用 1024 字节缓冲区拆分名称，长度须为终止符留出空间。
	if (DefaultObjectName.empty() || ClassObjectName.empty() || ClassObjectName.size() >= 1024)
	{
		return false;
	}
	ClassObject = FAssetClassManage::SetClass(DefaultObjectName, ClassObjectName).second;
	CCoreMinimalObject* DefaultObject = ClassObject ? ClassObject->GetDefaultObject() : nullptr;
	if (!DefaultObject)
	{
		FAssetClassManage::DiscardUnpublishedClass(ClassObject);
		ClassObject = nullptr;
		return false;
	}

	BlueprintDatas = std::move(Graph);
	DefaultObject->GetNativeClass().RestoreBytecode(std::move(Bytecode));
	return true;
}
