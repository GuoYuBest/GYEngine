#include "ImportedAsset.h"
#include "AssetPackage.h"
#include "Core/Path/EnginePath.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <mutex>
#include <new>

namespace
{
	namespace fs = std::filesystem;
	using ImportedAsset::EType;

	// 导入包签名以 NUL 开头，与现有非空蓝图资产名区分。
	constexpr std::array<uint8_t, 8> Signature{ 0, 'G', 'Y', 'A', 'S', 'S', 'E', 'T' };
	constexpr uint8_t Version = 1;
	constexpr size_t TypeOffset = 9;
	constexpr size_t LengthOffset = 12;
	constexpr uint64_t MaxPayloadBytes = 512ull * 1024 * 1024;
	constexpr uint64_t MaxMaterialPayloadBytes = 4096;
	using FHeader = std::array<uint8_t, LengthOffset + sizeof(uint64_t)>;

	bool IsResourceType(EType Type)
	{
		return Type == EType::Obj || Type == EType::Dds || Type == EType::Fbx || Type == EType::Material;
	}

	FHeader MakeHeader(EType Type, uint64_t PayloadSize)
	{
		FHeader Header{};
		std::copy(Signature.begin(), Signature.end(), Header.begin());
		Header[Signature.size()] = Version;
		Header[TypeOffset] = static_cast<uint8_t>(Type);
		for (size_t Index = 0; Index < sizeof(PayloadSize); ++Index)
		{
			Header[LengthOffset + Index] = static_cast<uint8_t>(PayloadSize >> (8 * Index));
		}
		return Header;
	}

	EType ReadHeader(std::ifstream& File, uint64_t& OutPayloadSize)
	{
		const std::streamoff FileSize = File.tellg();
		if (FileSize <= 0 || !File.seekg(0))
		{
			return EType::Invalid;
		}

		FHeader Header{};
		File.read(reinterpret_cast<char*>(Header.data()), static_cast<std::streamsize>(Header.size()));
		const size_t HeaderBytes = static_cast<size_t>(File.gcount());
		const size_t SignatureBytes = (std::min)(HeaderBytes, Signature.size());
		if (SignatureBytes == 0)
		{
			return EType::Invalid;
		}
		if (!std::equal(Signature.begin(), Signature.begin() + SignatureBytes, Header.begin()))
		{
			return EType::NotImported;
		}
		if (HeaderBytes != Header.size() || Header[Signature.size()] != Version ||
			Header[TypeOffset + 1] != 0 || Header[TypeOffset + 2] != 0)
		{
			return EType::Invalid;
		}

		const EType Type = static_cast<EType>(Header[TypeOffset]);
		uint64_t PayloadSize = 0;
		for (size_t Index = 0; Index < sizeof(PayloadSize); ++Index)
		{
			PayloadSize |= uint64_t{ Header[LengthOffset + Index] } << (8 * Index);
		}
		if (!IsResourceType(Type) || PayloadSize == 0 || PayloadSize > MaxPayloadBytes ||
			(Type == EType::Material && PayloadSize > MaxMaterialPayloadBytes) ||
			FileSize < static_cast<std::streamoff>(Header.size()) ||
			PayloadSize != static_cast<uint64_t>(FileSize) - Header.size())
		{
			return EType::Invalid;
		}

		OutPayloadSize = PayloadSize;
		return Type;
	}

	bool ReadBytes(std::ifstream& File, uint64_t Size, std::vector<uint8_t>& OutPayload)
	{
		if (Size == 0 || Size > MaxPayloadBytes || Size > OutPayload.max_size() ||
			Size > static_cast<uint64_t>((std::numeric_limits<std::streamsize>::max)()))
		{
			return false;
		}

		std::vector<uint8_t> Payload;
		try
		{
			Payload.resize(static_cast<size_t>(Size));
		}
		catch (const std::bad_alloc&)
		{
			return false;
		}
		if (!File.read(reinterpret_cast<char*>(Payload.data()), static_cast<std::streamsize>(Size)))
		{
			return false;
		}

		OutPayload = std::move(Payload);
		return true;
	}

	fs::path ResolveImportDirectory(const fs::path& Directory, bool bCheckContentAncestors = false)
	{
		if (Directory.empty())
		{
			return {};
		}
		std::error_code Error;
		const fs::path Root = fs::path(FEnginePathHelper::GetEngineContentPath()).lexically_normal();
		const fs::path Selected = fs::absolute(Directory, Error).lexically_normal();
		const fs::path Relative = Selected.lexically_relative(Root);
		if (Error || Relative.empty() || Relative.is_absolute() || *Relative.begin() == L"..")
		{
			return {};
		}

		auto IsOrdinaryDirectory = [](const fs::path& Path)
		{
			const DWORD Attributes = GetFileAttributesW(Path.c_str());
			return Attributes != INVALID_FILE_ATTRIBUTES && (Attributes & FILE_ATTRIBUTE_DIRECTORY) &&
				!(Attributes & FILE_ATTRIBUTE_REPARSE_POINT);
		};
		if (!IsOrdinaryDirectory(Root))
		{
			return {};
		}
		if (bCheckContentAncestors)
		{
			for (fs::path Ancestor = Root.parent_path(); !Ancestor.empty(); Ancestor = Ancestor.parent_path())
			{
				if (!IsOrdinaryDirectory(Ancestor))
				{
					return {};
				}
				if (Ancestor == Ancestor.root_path())
				{
					break;
				}
			}
		}
		fs::path CheckedDirectory = Root;
		for (const fs::path& Part : Relative)
		{
			if (Part.empty() || Part == L".")
			{
				continue;
			}
			CheckedDirectory /= Part;
			if (!IsOrdinaryDirectory(CheckedDirectory))
			{
				return {};
			}
		}

		const fs::path ContentPath = fs::canonical(Root, Error);
		if (Error)
		{
			return {};
		}
		const fs::path TargetDirectory = fs::canonical(CheckedDirectory, Error);
		if (Error)
		{
			return {};
		}
		const fs::path ResolvedRelative = TargetDirectory.lexically_relative(ContentPath);
		if (ResolvedRelative.empty() || ResolvedRelative.is_absolute() || *ResolvedRelative.begin() == L"..")
		{
			return {};
		}
		return TargetDirectory;
	}

	bool IsExistingMaterialFile(const fs::path& Path)
	{
		const DWORD Attributes = GetFileAttributesW(Path.c_str());
		return Attributes != INVALID_FILE_ATTRIBUTES &&
			!(Attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)) &&
			ImportedAsset::GetType(Path) == EType::Material;
	}

	bool WritePackage(const fs::path& TargetPath, EType Type, const std::vector<uint8_t>& Payload,
		bool bReplaceMaterial = false)
	{
		wchar_t TemporaryPath[MAX_PATH]{};
		if (GetTempFileNameW(TargetPath.parent_path().c_str(), L"GYI", 0, TemporaryPath) == 0)
		{
			return false;
		}

		const FHeader Header = MakeHeader(Type, Payload.size());
		std::ofstream Output(fs::path{ TemporaryPath }, std::ios::binary | std::ios::trunc);
		Output.write(reinterpret_cast<const char*>(Header.data()), static_cast<std::streamsize>(Header.size()));
		Output.write(reinterpret_cast<const char*>(Payload.data()), static_cast<std::streamsize>(Payload.size()));
		Output.close();
		const DWORD Flags = bReplaceMaterial ? MOVEFILE_WRITE_THROUGH | MOVEFILE_REPLACE_EXISTING : MOVEFILE_WRITE_THROUGH;
		if (Output && (!bReplaceMaterial || IsExistingMaterialFile(TargetPath)) &&
			MoveFileExW(TemporaryPath, TargetPath.c_str(), Flags))
		{
			return true;
		}

		DeleteFileW(TemporaryPath);
		return false;
	}
}

namespace ImportedAsset
{
	EType GetType(const fs::path& Path)
	{
		std::ifstream File(Path, std::ios::binary | std::ios::ate);
		uint64_t PayloadSize = 0;
		return ReadHeader(File, PayloadSize);
	}

	bool Read(const fs::path& Path, EType ExpectedType, std::vector<uint8_t>& OutPayload)
	{
		OutPayload.clear();
		if (!IsResourceType(ExpectedType))
		{
			return false;
		}

		std::ifstream File(Path, std::ios::binary | std::ios::ate);
		uint64_t PayloadSize = 0;
		return ReadHeader(File, PayloadSize) == ExpectedType && ReadBytes(File, PayloadSize, OutPayload);
	}

	bool WriteMaterialPackage(const fs::path& Path, const std::vector<uint8_t>& Payload,
		bool bReplace, fs::path& OutPath, std::string& OutError)
	{
		OutPath.clear();
		OutError.clear();
		if (_wcsicmp(Path.extension().c_str(), CAssetPackage::FileExtension) != 0 ||
			Payload.empty() || Payload.size() > MaxMaterialPayloadBytes)
		{
			OutError = "Invalid material file extension or package size.";
			return false;
		}

		static std::mutex MaterialWriteMutex;
		const std::lock_guard<std::mutex> Lock(MaterialWriteMutex);
		const fs::path Directory = ResolveImportDirectory(Path.parent_path(), true);
		if (Directory.empty())
		{
			OutError = "Select an existing directory inside Content without linked directories.";
			return false;
		}
		fs::path TargetPath = Directory / Path.filename();
		try
		{
			if (fs::path(TargetPath.generic_string()).generic_wstring() != TargetPath.generic_wstring())
			{
				OutError = "The asset path cannot be represented by the editor.";
				return false;
			}
		}
		catch (const std::system_error&)
		{
			OutError = "The asset path cannot be represented by the editor.";
			return false;
		}

		if (bReplace && !IsExistingMaterialFile(TargetPath))
		{
			OutError = "Select an existing material asset file.";
			return false;
		}
		if (!WritePackage(TargetPath, EType::Material, Payload, bReplace))
		{
			OutError = !bReplace && GetFileAttributesW(TargetPath.c_str()) != INVALID_FILE_ATTRIBUTES
				? "A file with that asset name already exists."
				: "The material asset could not be saved.";
			return false;
		}

		OutPath = std::move(TargetPath);
		return true;
	}

	bool Import(const fs::path& Source, const fs::path& Directory, const FValidatePayload& Validate,
		fs::path& OutPath, std::string& OutError)
	{
		OutPath.clear();
		OutError.clear();

		const fs::path Extension = Source.extension();
		EType Type = EType::NotImported;
		if (_wcsicmp(Extension.c_str(), L".obj") == 0)
		{
			Type = EType::Obj;
		}
		else if (_wcsicmp(Extension.c_str(), L".dds") == 0)
		{
			Type = EType::Dds;
		}
		else if (_wcsicmp(Extension.c_str(), L".fbx") == 0)
		{
			Type = EType::Fbx;
		}
		else
		{
			OutError = "Select an OBJ, DDS, or FBX file.";
			return false;
		}

		const fs::path TargetDirectory = ResolveImportDirectory(Directory);
		if (TargetDirectory.empty())
		{
			OutError = "Select an existing directory inside Content.";
			return false;
		}
		fs::path TargetPath = TargetDirectory / (Source.stem().native() + CAssetPackage::FileExtension);
		try
		{
			if (fs::path(TargetPath.generic_string()).generic_wstring() != TargetPath.generic_wstring())
			{
				OutError = "The asset path cannot be represented by the editor.";
				return false;
			}
		}
		catch (const std::system_error&)
		{
			OutError = "The asset path cannot be represented by the editor.";
			return false;
		}
		if (GetFileAttributesW(TargetPath.c_str()) != INVALID_FILE_ATTRIBUTES)
		{
			OutError = "A file with that asset name already exists.";
			return false;
		}

		std::error_code Error;
		if (!fs::is_regular_file(Source, Error))
		{
			OutError = "The source could not be opened as a regular file.";
			return false;
		}
		std::ifstream File(Source, std::ios::binary | std::ios::ate);
		const std::streamoff Size = File.tellg();
		if (Size > static_cast<std::streamoff>(MaxPayloadBytes))
		{
			OutError = "The source file exceeds the 512 MiB import limit.";
			return false;
		}
		std::vector<uint8_t> Payload;
		if (Size <= 0 || !File.seekg(0) || !ReadBytes(File, static_cast<uint64_t>(Size), Payload))
		{
			OutError = "The source file is empty or could not be read.";
			return false;
		}
		bool bValidPayload = false;
		try
		{
			bValidPayload = Validate && Validate(Type, Payload, OutError);
		}
		catch (const std::bad_alloc&)
		{
			OutError = "There was not enough memory to validate the source file.";
			return false;
		}
		if (!bValidPayload)
		{
			if (OutError.empty())
			{
				OutError = "The source data could not be imported.";
			}
			return false;
		}
		if (!WritePackage(TargetPath, Type, Payload))
		{
			OutError = GetFileAttributesW(TargetPath.c_str()) != INVALID_FILE_ATTRIBUTES
				? "A file with that asset name already exists."
				: "The imported asset could not be saved.";
			return false;
		}

		OutPath = std::move(TargetPath);
		return true;
	}
}
