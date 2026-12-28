#pragma once
#include "Component/Component.h"
#include "../EngineMinimal.h"
#include "TransformationComponent.CodeReflection.h"

class CTransformationComponent :public CComponent
{
	CODEREFLECTION()
public:
	CTransformationComponent();

	virtual void SetPosition(const XMFLOAT3 &InNewPosition);
	virtual void SetRotation(const fvector_3d& InNewRotation);//add 旋转
	virtual void SetRotation(const frotator& InNewRotation);
	virtual void SetRotationQuat(const fquat& InNewQuatRotation);
	void SetRotationBasis(const XMFLOAT3& InRight, const XMFLOAT3& InUp, const XMFLOAT3& InForward);
	virtual void SetScale(const fvector_3d& InNewScale);

	virtual void SetForwardVector(const XMFLOAT3& InForwardVector);
	virtual void SetRightVector(const XMFLOAT3& InRightVector);
	virtual void SetUPVector(const XMFLOAT3& InUPVector);

public:
	XMFLOAT3 &GetPosition() { return Position; }
	frotator GetRotation() const;
	fvector_3d GetScale() const { return fvector_3d(Scale.x, Scale.y, Scale.z); }
	fquat GetRotationQuat() const;

	XMFLOAT3 &GetForwardVector() { return ForwardVector; }
	XMFLOAT3 &GetRightVector() { return RightVector; }
	XMFLOAT3 &GetUPVector() { return UPVector; }

#if EDITOR_ENGINE
	virtual bool UpdateEditorPropertyDetails(CPropertyObject* InProperty);
#endif // EDITOR_ENGINE
public:
	//矫正Up right look(fd) 返回 pos
	void CorrectionVector(); 

	fvector_3d GetCorrectionPosition();
	void GetCorrectionPosition(fvector_3d& InPos3);

private:
	CVARIABLE(CodeType = Resources, Category = Transformation,Draggable)
	XMFLOAT3 Position;

	CVARIABLE(CodeType = Resources, Category = Transformation,Draggable)
	frotator Rotation;

	CVARIABLE(CodeType = Resources, Category = Transformation,Draggable)
	XMFLOAT3 Scale;

	XMFLOAT3 ForwardVector;
	XMFLOAT3 RightVector;
	XMFLOAT3 UPVector;
};
