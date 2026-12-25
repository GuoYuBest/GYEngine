#pragma once
#include "../GYCoreObjectMacro.h"

class CCoreMinimalObject;
class CComponent;
struct FCreateObjectParam;

namespace ConstructionComponent
{
	void GYCOREOBJECT_API UpdateConstructionComponents(CComponent* InComponent, CComponent* InParentComponent);
	void GYCOREOBJECT_API ConstructionComponents(const FCreateObjectParam& InObjectParam, CCoreMinimalObject* NewObject);
}