#include "MaterialAsset.h"
#include "AssetPackage.h"
#include "ImportedAsset.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <string_view>

namespace
{
	namespace fs = std::filesystem;
	constexpr uint8_t PayloadVersion = 1;
	constexpr size_t MaxTextureKeyBytes = 1024;
	constexpr size_t ParameterCount = 5;
	// Windows build targets use little-endian IEEE 754 floats.
	static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
	constexpr size_t HeaderBytes = 1 + ParameterCount * sizeof(float);

	bool IsSafePathPart(const fs::path& Path)
	{
		const std::wstring& Part = Path.native();
		if (Part.empty() || Part.back() == L' ' || Part.back() == L'.' ||
			Part.find_first_of(L"<>:\"/\\|?*") != std::wstring::npos ||
			std::any_of(Part.begin(), Part.end(), [](wchar_t Ch) { return Ch < 32; }))
		{
			return false;
		}

		std::wstring Device = Part.substr(0, Part.find(L'.'));
		const size_t LastCharacter = Device.find_last_not_of(L' ');
		Device.resize(LastCharacter == std::wstring::npos ? 0 : LastCharacter + 1);
		for (const wchar_t* Reserved : { L"CON", L"PRN", L"AUX", L"NUL", L"CONIN$", L"CONOUT$" })
		{
			if (_wcsicmp(Device.c_str(), Reserved) == 0)
			{
				return false;
			}
		}
		return Device.size() != 4 ||
			(_wcsnicmp(Device.c_str(), L"COM", 3) != 0 && _wcsnicmp(Device.c_str(), L"LPT", 3) != 0) ||
			std::wstring_view(L"0123456789\u00B9\u00B2\u00B3").find(Device.back()) == std::wstring_view::npos;
	}

	bool HasAssetExtension(const fs::path& Path)
	{
		return _wcsicmp(Path.extension().c_str(), CAssetPackage::FileExtension) == 0;
	}

	bool NormalizeTextureKey(std::string& Key)
	{
		if (Key.empty())
		{
			return true;
		}
		if (Key.size() > MaxTextureKeyBytes)
		{
			return false;
		}

		try
		{
			const fs::path Path(Key);
			if (Path.has_root_name() || Path.has_root_directory() || !HasAssetExtension(Path) ||
				!std::all_of(Path.begin(), Path.end(), IsSafePathPart))
			{
				return false;
			}
			std::string Normalized = Path.generic_string();
			if (Normalized.size() > MaxTextureKeyBytes || fs::path(Normalized).generic_wstring() != Path.generic_wstring())
			{
				return false;
			}
			Key = std::move(Normalized);
			return true;
		}
		catch (const std::system_error&)
		{
			return false;
		}
	}

	bool IsUnitValue(float Value)
	{
		return std::isfinite(Value) && Value >= 0.0f && Value <= 1.0f;
	}

	bool ValidateData(FMaterialAssetData& Data, std::string& OutError)
	{
		if (!std::all_of(Data.BaseColor.begin(), Data.BaseColor.end(), IsUnitValue) ||
			!IsUnitValue(Data.Roughness) || !IsUnitValue(Data.Metallic))
		{
			OutError = "Material parameters must be finite numbers between 0 and 1.";
			return false;
		}
		if (!NormalizeTextureKey(Data.BaseColorTexture) || !NormalizeTextureKey(Data.NormalTexture))
		{
			OutError = "Texture references must be Content-relative .gy paths.";
			return false;
		}
		return true;
	}

	void AppendTextureKey(std::vector<uint8_t>& Payload, const std::string& Key)
	{
		Payload.push_back(static_cast<uint8_t>(Key.size()));
		Payload.push_back(static_cast<uint8_t>(Key.size() >> 8));
		Payload.insert(Payload.end(), Key.begin(), Key.end());
	}

	bool ReadTextureKey(const std::vector<uint8_t>& Payload, size_t& Offset, std::string& OutKey)
	{
		if (Payload.size() - Offset < 2)
		{
			return false;
		}
		const size_t Size = size_t{ Payload[Offset] } | (size_t{ Payload[Offset + 1] } << 8);
		Offset += 2;
		if (Size > MaxTextureKeyBytes || Size > Payload.size() - Offset)
		{
			return false;
		}
		OutKey.assign(reinterpret_cast<const char*>(Payload.data() + Offset), Size);
		Offset += Size;
		return true;
	}

	bool SavePackage(const fs::path& Path, FMaterialAssetData Data, bool bReplace, fs::path& OutPath, std::string& OutError)
	{
		if (!IsSafePathPart(Path.filename()) || !HasAssetExtension(Path))
		{
			OutError = "Select a valid .gy material filename.";
			return false;
		}
		if (!ValidateData(Data, OutError))
		{
			return false;
		}

		const std::array<float, ParameterCount> Parameters{ Data.BaseColor[0], Data.BaseColor[1], Data.BaseColor[2],
			Data.Roughness, Data.Metallic };
		std::vector<uint8_t> Payload(HeaderBytes);
		Payload.reserve(HeaderBytes + 4 + Data.BaseColorTexture.size() + Data.NormalTexture.size());
		Payload[0] = PayloadVersion;
		std::memcpy(Payload.data() + 1, Parameters.data(), ParameterCount * sizeof(float));
		AppendTextureKey(Payload, Data.BaseColorTexture);
		AppendTextureKey(Payload, Data.NormalTexture);
		return ImportedAsset::WriteMaterialPackage(Path, Payload, bReplace, OutPath, OutError);
	}
}

namespace MaterialAsset
{
	bool Create(const fs::path& Directory, const std::string& Name, fs::path& OutPath, std::string& OutError)
	{
		OutPath.clear();
		OutError.clear();
		if (Name.empty() || Name.size() > 64 || !std::all_of(Name.begin(), Name.end(), [](char Ch)
			{
				return (Ch >= 'a' && Ch <= 'z') || (Ch >= 'A' && Ch <= 'Z') ||
					(Ch >= '0' && Ch <= '9') || Ch == '_' || Ch == '-';
			}))
		{
			OutError = "Use 1 to 64 letters, digits, underscores, or hyphens for the material name.";
			return false;
		}
		fs::path Filename(Name);
		Filename += CAssetPackage::FileExtension;
		return SavePackage(Directory / Filename, FMaterialAssetData{}, false, OutPath, OutError);
	}

	bool Load(const fs::path& Path, FMaterialAssetData& OutData, std::string& OutError)
	{
		OutError.clear();
		std::vector<uint8_t> Payload;
		if (!HasAssetExtension(Path) || !ImportedAsset::Read(Path, ImportedAsset::EType::Material, Payload) ||
			Payload.size() < HeaderBytes || Payload[0] != PayloadVersion)
		{
			OutError = "The material package could not be read or its version is unsupported.";
			return false;
		}

		std::array<float, ParameterCount> Parameters{};
		std::memcpy(Parameters.data(), Payload.data() + 1, ParameterCount * sizeof(float));
		FMaterialAssetData Data;
		Data.BaseColor = { Parameters[0], Parameters[1], Parameters[2] };
		Data.Roughness = Parameters[3];
		Data.Metallic = Parameters[4];
		size_t Offset = HeaderBytes;
		if (!ReadTextureKey(Payload, Offset, Data.BaseColorTexture) ||
			!ReadTextureKey(Payload, Offset, Data.NormalTexture) || Offset != Payload.size())
		{
			OutError = "The material payload is incomplete or malformed.";
			return false;
		}
		if (!ValidateData(Data, OutError))
		{
			return false;
		}

		OutData = std::move(Data);
		return true;
	}

	bool Save(const fs::path& Path, const FMaterialAssetData& Data, std::string& OutError)
	{
		OutError.clear();
		fs::path SavedPath;
		return SavePackage(Path, Data, true, SavedPath, OutError);
	}
}
