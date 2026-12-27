#pragma once
#include "../../../Mesh/Core/MeshType.h"

struct FIEParam;
struct FIERenderData;

class CMeshComponent;

struct FFbxPreviewData
{
	FSkinnedMeshRenderingData Mesh;
	FIESkeleton Skeleton;
	FIEAnimationData Animation;
	std::vector<size_t> BoneEvaluationOrder;
	std::vector<XMFLOAT4X4> InverseBindTransforms;
};

struct FMeshAssist
{
	static bool ValidateFbxPayload(const std::vector<uint8_t>& Payload);
	static bool ReadFbxPreviewData(const std::vector<uint8_t>& Payload, FFbxPreviewData& OutData);
	static bool LoadFBXSkinnedMeshData(CMeshComponent* InMeshComponent, const string& InPath,FSkinnedMeshRenderingData& MeshData, const FIEParam& InParam);
	static bool LoadFBXMeshData(CMeshComponent* InMeshComponent, const string& InPath, FMeshRenderingData& MeshData, const FIEParam& InParam);

protected:
	template<class T>
	static bool LoadFBXMeshDataInternal(
		CMeshComponent* InMeshComponent,
		const string& InPath,
		FRenderContent<T>& MeshData,
		const FIEParam& InParam, std::function<bool(const FIERenderData&)> ExtendFunction);
};
