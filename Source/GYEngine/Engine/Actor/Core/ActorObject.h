#pragma once
#include "../../EngineMinimal.h"
#include "../../Component/BoxCollisionComponent.h"
#include "CoreObject/CoreMinimalObject.h"
#include <cstdint>
#include "ActorObject.CodeReflection.h"

class CTransformationComponent;
using FActorId = std::uint64_t;
//G -> Game
class GActorObject :public CCoreMinimalObject
{
	CODEREFLECTION()

	CVARIABLE()
	CTransformationComponent* RootComponent;

public:
	GActorObject();

public:
	FORCEINLINE CTransformationComponent* GetRootComponent() const {return RootComponent;}

	void GetBoundingBox(BoundingBox &OutBoundingBox);
	BoundingBox GetBoundingBox();
	CBoxCollisionComponent& GetBoxCollision() { return BoxCollision; }
	const CBoxCollisionComponent& GetBoxCollision() const { return BoxCollision; }
	FActorId GetActorId() const { return ActorId; }
	bool IsRuntimeActor() const { return bRuntimeActor; }
	bool IsVisible() const { return bVisible; }
	void SetVisible(bool bNewVisible) { bVisible = bNewVisible; }

public:
	virtual void OnInitialize();
	virtual void Tick(float DeltaTime);
	virtual void OnShutdown();
	virtual bool IsLevelActor() const { return true; }

public:
	CDIAPER(CodeType = Event, Category = "Event", DisplayName = "Begin")
	void Begin_Blueprint();

	CDIAPER(CodeType = Event, Category = "Event", DisplayName = "End")
	void End_Blueprint(int InType);

	CDIAPER(CodeType = Event, Category = "Event", DisplayName = "Tick")
	void Tick_Blueprint(float DeltaTime);

public:
	CDIAPER(CodeType = PureFunction, Category = "Actor")
	string GetActorString() { return "ActorString"; }

	CDIAPER(CodeType = PureFunction, Category = "Actor")
	string GetString() { return "Hellllsdaskdaksdkasdmka"; }

	virtual void SetPosition(const XMFLOAT3& InNewPosition);
	virtual void SetRotation(const fvector_3d& InRotation);
	virtual void SetRotation(const frotator& InNewRotation);
	virtual void SetRotationQuat(const fquat& InNewQuatRotation);
	virtual void SetScale(const fvector_3d& InNewScale);

	CDIAPER(CodeType = PureFunction, Category = "Actor")
	virtual void SetPickup(bool bNewPickup);

public:
	XMFLOAT3& GetPosition();
	const XMFLOAT3& GetPosition() const;
	frotator GetRotation()const;

	CDIAPER(CodeType = PureFunction, Category = "Actor")
	fvector_3d GetScale()const;

	fquat GetRotationQuat() const;

	XMFLOAT3& GetForwardVector();
	XMFLOAT3& GetRightVector();
	XMFLOAT3& GetUPVector();

private:
	friend class CWorld;
	friend class CLevel;
	CBoxCollisionComponent BoxCollision;
	FActorId ActorId = 0;
	bool bRuntimeActor = false;
	bool bVisible = true;
};
