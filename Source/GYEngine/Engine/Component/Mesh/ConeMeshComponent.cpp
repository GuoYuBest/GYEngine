#include "ConeMeshComponent.h"
#include "../../Mesh/Core/MeshType.h"

CConeMeshComponent::CConeMeshComponent()
{

}

void CConeMeshComponent::CreateMesh(
	FMeshRenderingData& MeshData,
	float InRadius, float InHeight,
	uint32_t InAxialSubdivision, uint32_t InHeightSubdivision)
{
	MeshData.SectionDescribe.push_back(FMeshSection());
	FMeshSection& Section = MeshData.SectionDescribe[MeshData.SectionDescribe.size() - 1];

	const float BetaValue = XM_2PI / static_cast<float>(InAxialSubdivision);
	const uint32_t VerticesPerRing = InAxialSubdivision + 1;

	for (uint32_t i = 0; i <= InHeightSubdivision; ++i)
	{
		const float Fraction = static_cast<float>(i) / static_cast<float>(InHeightSubdivision);
		const float Y = (0.5f - Fraction) * InHeight;
		const float Radius = -InRadius * Fraction;
		for (uint32_t j = 0; j <= InAxialSubdivision; ++j)
		{
			const float Cosine = cosf(j * BetaValue);
			const float Sine = sinf(j * BetaValue);
			auto& Vertex = MeshData.Data.VertexData.emplace_back(
				XMFLOAT3(Radius * Cosine, Y, Radius * Sine), XMFLOAT4(Colors::White));
			Vertex.UTangent = XMFLOAT3(Sine, 0.f, -Cosine);
			const XMFLOAT3 Bitangent(-InRadius * Cosine, -InHeight, -InRadius * Sine);
			XMStoreFloat3(&Vertex.Normal, XMVector3Normalize(
				XMVector3Cross(XMLoadFloat3(&Vertex.UTangent), XMLoadFloat3(&Bitangent))));
		}
	}

	for (uint32_t i = 0; i < InHeightSubdivision; ++i)
	{
		for (uint32_t j = 0; j < InAxialSubdivision; ++j)
		{
			const uint32_t Top = i * VerticesPerRing + j;
			const uint32_t Bottom = Top + VerticesPerRing;
			// 顶部一圈顶点重合，每个扇形只需一个三角形。
			if (i != 0)
			{
				MeshData.Data.IndexData.push_back(Top);
				MeshData.Data.IndexData.push_back(Top + 1);
				MeshData.Data.IndexData.push_back(Bottom);
			}
			MeshData.Data.IndexData.push_back(Bottom);
			MeshData.Data.IndexData.push_back(Top + 1);
			MeshData.Data.IndexData.push_back(Bottom + 1);
		}
	}

	const auto CapStart = static_cast<uint32_t>(MeshData.Data.VertexData.size());
	const uint32_t LastSideRing = InHeightSubdivision * VerticesPerRing;
	const XMFLOAT3 CapNormal(0.f, -1.f, 0.f);
	for (uint32_t j = 0; j <= InAxialSubdivision; ++j)
	{
		const XMFLOAT3 Position = MeshData.Data.VertexData[LastSideRing + j].Position;
		MeshData.Data.VertexData.emplace_back(Position, XMFLOAT4(Colors::White), CapNormal);
	}
	const auto CapCenter = static_cast<uint32_t>(MeshData.Data.VertexData.size());
	MeshData.Data.VertexData.emplace_back(XMFLOAT3(0.f, -0.5f * InHeight, 0.f), XMFLOAT4(Colors::White), CapNormal);
	for (uint32_t j = 0; j < InAxialSubdivision; ++j)
	{
		MeshData.Data.IndexData.push_back(CapCenter);
		MeshData.Data.IndexData.push_back(CapStart + j);
		MeshData.Data.IndexData.push_back(CapStart + j + 1);
	}

	Section.IndexSize = MeshData.Data.IndexData.size();
	Section.VertexSize = MeshData.Data.VertexData.size();

	SpawnDefaultMaterial();
}

void CConeMeshComponent::BuildKey(size_t& OutHashKey, float InRadius, float InHeight, uint32_t InAxialSubdivision, uint32_t InHeightSubdivision)
{
	std::hash<float> FloatHash;
	std::hash<int> IntHash;

	OutHashKey = 2;
	OutHashKey += FloatHash(InRadius);
	OutHashKey += FloatHash(InHeight);

	OutHashKey += IntHash._Do_hash(InAxialSubdivision);
	OutHashKey += IntHash._Do_hash(InHeightSubdivision);
}
