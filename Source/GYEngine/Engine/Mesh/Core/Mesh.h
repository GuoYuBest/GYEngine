#pragma once
#include "../../Rendering/Core/Rendering.h"
#include "MeshType.h"
#include "../../Actor/Core/ActorObject.h"
#include "../../Interface/DirectXDeviceInterfece.h"
#include "../Core/MeshManage.h"
#include "Mesh.CodeReflection.h"
#include <array>

class CTransformationComponent;
class CMeshComponent;
class CMaterial;
enum EMeshRenderLayerType;

struct FMeshSource
{
	std::array<double, 6> Parameters{};
	std::string AssetPath;
	bool bOriginalCoordinate = true;
	bool bInitialized = false;
};

class GMesh :public GActorObject,public IRenderingInterface,public IDirectXDeviceInterfece
{
	CODEREFLECTION()

	CVARIABLE()
	CTransformationComponent* TransformationComponent;

	CVARIABLE()
	CMeshComponent* MeshComponent;
public:
	GMesh();

	virtual void Initialize();

	virtual void PreDraw(float DeltaTime);
	virtual void Draw(float DeltaTime);
	virtual void PostDraw(float DeltaTime);
public:
	virtual void SetPickup(bool bNewPickup);
public:
	virtual void SetPosition(const XMFLOAT3& InNewPosition);
	virtual void SetRotation(const fvector_3d& InRotation);
	virtual void SetScale(const fvector_3d& InNewScale);
public:
	virtual CMeshComponent * GetMeshComponent() { return MeshComponent; }
	
	template<class T>
	T* GetMeshComponent()
	{
		return dynamic_cast<T*>(MeshComponent);
	}
public:
	virtual void SetMeshRenderLayerType(EMeshRenderLayerType InRenderLayerType);

public:
	void SetCastShadow(bool bNewCastShadow);
	bool IsCastShadow()const;
	const FMeshSource& GetMeshSource() const { return MeshSource; }

protected:
	virtual void SetMeshComponent(CMeshComponent* InMeshComponent);
	FMeshSource MeshSource;

public:
	UINT GetMaterialNum()const;

	vector<CMaterial*>* GetMaterials();
};

