
#include "ObjectConstruction.h"
#include "../CoreObject/ClassObject.h"
#include "../Archive/Archive.h"

void RZ_UpdateClass(CClassObject* InClass, CCoreMinimalObject* InObject)
{
	// guoyu:通过反射归档把类默认对象的脚本数据复制到新实例。
	if (InClass)
	{
		vector<unsigned char> Buffer;
		FArchive Archive(Buffer);
		InClass->GetDefaultObject()->GetNativeClass().Serialize(Archive);

		InObject->GetNativeClass().Deserialize(Archive);
	}
}