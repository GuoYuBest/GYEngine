#include "CustomMeshComponent.h"
#include "../../Mesh/Core/MeshType.h"
#include "Core/MeshAssist.h"
#include "Core/AssetPackage.h"
#include "Core/ImportedAsset.h"

#include <array>
#include <atomic>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <locale>
#include <map>
#include <sstream>

namespace
{
	namespace fs = std::filesystem;
	constexpr size_t MaxObjBytes = 64u * 1024u * 1024u;

	bool ParseObjIndex(std::string_view Text, size_t Count, int& Index)
	{
		int Value = 0;
		const auto Result = std::from_chars(Text.data(), Text.data() + Text.size(), Value);
		if (Result.ec != std::errc() || Result.ptr != Text.data() + Text.size() || Value == 0)
		{
			return false;
		}
		const auto Resolved = Value > 0 ? static_cast<int64_t>(Value) - 1 : static_cast<int64_t>(Count) + Value;
		if (Resolved < 0 || Resolved >= static_cast<int64_t>(Count))
		{
			return false;
		}
		Index = static_cast<int>(Resolved);
		return true;
	}

	bool ParseObjCorner(std::string_view Token, size_t PositionCount, size_t UVCount, size_t NormalCount,
		std::array<int, 3>& Corner)
	{
		const size_t FirstSlash = Token.find('/');
		const size_t SecondSlash = FirstSlash == std::string_view::npos ? FirstSlash : Token.find('/', FirstSlash + 1);
		Corner = { -1, -1, -1 };
		if (!ParseObjIndex(Token.substr(0, FirstSlash), PositionCount, Corner[0]))
		{
			return false;
		}
		if (FirstSlash == std::string_view::npos)
		{
			return true;
		}
		const auto UV = Token.substr(FirstSlash + 1, SecondSlash == std::string_view::npos
			? std::string_view::npos : SecondSlash - FirstSlash - 1);
		if (!UV.empty() && !ParseObjIndex(UV, UVCount, Corner[1]))
		{
			return false;
		}
		return SecondSlash == std::string_view::npos
			? !UV.empty() : ParseObjIndex(Token.substr(SecondSlash + 1), NormalCount, Corner[2]);
	}

	bool ReadObjFile(const fs::path& Path, std::vector<uint8_t>& Bytes)
	{
		std::ifstream File(Path, std::ios::binary | std::ios::ate);
		const auto Size = File.tellg();
		if (Size <= 0 || Size > static_cast<std::streamoff>(MaxObjBytes))
		{
			return false;
		}
		Bytes.resize(static_cast<size_t>(Size));
		File.seekg(0);
		return static_cast<bool>(File.read(reinterpret_cast<char*>(Bytes.data()), static_cast<std::streamsize>(Size)));
	}
}

CCustomMeshComponent::CCustomMeshComponent()
{
}

void CCustomMeshComponent::CreateMesh(FMeshRenderingData& MeshData, const string& InPath, const FIEParam& InParam)
{
	const fs::path Path(InPath);
	const auto Extension = Path.extension().native();
	const bool bObjFile = _wcsicmp(Extension.c_str(), L".obj") == 0;
	if (_wcsicmp(Extension.c_str(), L".fbx") == 0 ||
		(!bObjFile && ImportedAsset::GetType(Path) == ImportedAsset::EType::Fbx))
	{
		FMeshAssist::LoadFBXMeshData(this, InPath, MeshData, InParam);
		return;
	}

	std::vector<uint8_t> Bytes;
	const bool Loaded = bObjFile
		? ReadObjFile(Path, Bytes) : ImportedAsset::Read(Path, ImportedAsset::EType::Obj, Bytes);
	if (Loaded && ReadObjMesh({ reinterpret_cast<const char*>(Bytes.data()), Bytes.size() }, MeshData))
	{
		SpawnDefaultMaterial();
	}
}

bool CCustomMeshComponent::ReadObjMesh(std::string_view Text, FMeshRenderingData& MeshData)
{
	if (Text.empty() || Text.size() > MaxObjBytes || Text.find('\0') != std::string_view::npos)
	{
		return false;
	}
	if (Text.substr(0, 3) == "\xef\xbb\xbf")
	{
		Text.remove_prefix(3);
	}

	std::vector<XMFLOAT3> Positions;
	std::vector<XMFLOAT3> Normals;
	std::vector<XMFLOAT2> UVs;
	std::vector<int> NormalIndices;
	std::map<std::array<int, 3>, uint16_t> VerticesByCorner;
	FMeshRenderingData Parsed;
	auto& Vertices = Parsed.Data.VertexData;
	auto& Indices = Parsed.Data.IndexData;

	std::istringstream Input{ std::string(Text) };
	std::istringstream Fields;
	Fields.imbue(std::locale::classic());
	std::string Line;
	std::string Tag;
	while (std::getline(Input, Line))
	{
		const size_t Comment = Line.find('#');
		Fields.clear();
		Fields.str(Line.substr(0, Comment));
		if (!(Fields >> Tag))
		{
			continue;
		}
		if (Tag == "v" || Tag == "vn")
		{
			XMFLOAT3 Value;
			if (!(Fields >> Value.x >> Value.y >> Value.z) ||
				!std::isfinite(Value.x) || !std::isfinite(Value.y) || !std::isfinite(Value.z))
			{
				return false;
			}
			(Tag == "v" ? Positions : Normals).push_back(Value);
		}
		else if (Tag == "vt")
		{
			XMFLOAT2 Value;
			if (!(Fields >> Value.x >> Value.y) || !std::isfinite(Value.x) || !std::isfinite(Value.y))
			{
				return false;
			}
			UVs.push_back(Value);
		}
		else if (Tag == "f")
		{
			for (int Vertex = 0; Vertex < 3; ++Vertex)
			{
				std::string Token;
				std::array<int, 3> Corner;
				if (!(Fields >> Token) || !ParseObjCorner(Token, Positions.size(), UVs.size(), Normals.size(), Corner))
				{
					return false;
				}

				const auto Existing = VerticesByCorner.find(Corner);
				if (Existing != VerticesByCorner.end())
				{
					Indices.push_back(Existing->second);
					continue;
				}
				if (Vertices.size() > (std::numeric_limits<uint16_t>::max)())
				{
					return false;
				}
				const auto Index = static_cast<uint16_t>(Vertices.size());
				VerticesByCorner.emplace(Corner, Index);
				Vertices.emplace_back(Positions[Corner[0]], XMFLOAT4(Colors::White),
					Corner[2] >= 0 ? Normals[Corner[2]] : XMFLOAT3(0.f, 0.f, 0.f),
					Corner[1] >= 0 ? UVs[Corner[1]] : XMFLOAT2(0.f, 0.f));
				NormalIndices.push_back(Corner[2]);
				Indices.push_back(Index);
			}
			std::string Extra;
			if (Fields >> Extra)
			{
				return false; // Only triangle faces are supported by this importer.
			}

			const size_t First = Indices.size() - 3;
			const auto A = XMLoadFloat3(&Vertices[Indices[First]].Position);
			const auto B = XMLoadFloat3(&Vertices[Indices[First + 1]].Position);
			const auto C = XMLoadFloat3(&Vertices[Indices[First + 2]].Position);
			const auto FaceNormal = XMVector3Cross(B - A, C - A);
			for (size_t Index = First; Index < Indices.size(); ++Index)
			{
				auto& Normal = Vertices[Indices[Index]].Normal;
				if (NormalIndices[Indices[Index]] < 0)
				{
					XMStoreFloat3(&Normal, XMLoadFloat3(&Normal) + FaceNormal);
				}
			}
		}
	}
	if (!Parsed.Data.IsVaild())
	{
		return false;
	}

	for (auto& Vertex : Vertices)
	{
		auto Normal = XMLoadFloat3(&Vertex.Normal);
		const float LengthSquared = XMVectorGetX(XMVector3LengthSq(Normal));
		Normal = LengthSquared > 0.f && std::isfinite(LengthSquared)
			? XMVector3Normalize(Normal) : XMVectorSet(0.f, 1.f, 0.f, 0.f);
		XMStoreFloat3(&Vertex.Normal, Normal);
		const auto Up = std::abs(Vertex.Normal.y) < 0.99f
			? XMVectorSet(0.f, 1.f, 0.f, 0.f) : XMVectorSet(0.f, 0.f, 1.f, 0.f);
		XMStoreFloat3(&Vertex.UTangent, XMVector3Normalize(XMVector3Cross(Up, Normal)));
	}
	auto& Section = Parsed.SectionDescribe.emplace_back();
	Section.VertexSize = static_cast<UINT>(Vertices.size());
	Section.IndexSize = static_cast<UINT>(Indices.size());
	MeshData = std::move(Parsed);
	return true;
}

void CCustomMeshComponent::BuildKey(size_t& OutHashKey, const std::string& InPath, const FIEParam& InParam)
{
	OutHashKey = 3 + std::hash<std::string>{}(InPath);
	const fs::path Path(InPath);
	if (_wcsicmp(Path.extension().c_str(), CAssetPackage::FileExtension) == 0 &&
		ImportedAsset::GetType(Path) == ImportedAsset::EType::Fbx)
	{
		// The generic cache gives duplicates one default material. A new key keeps every FBX material slot.
		static std::atomic_size_t NextImportedMeshKey{ 1 };
		OutHashKey ^= NextImportedMeshKey.fetch_add(1, std::memory_order_relaxed);
	}
}
