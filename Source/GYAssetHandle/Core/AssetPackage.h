#pragma once
#include "CoreObject/CoreMinimalObject.h"
#include "../GYAssetHandleMacro.h"

class CClassObject;
class GYASSETHANDLE_API CAssetPackage :public CCoreMinimalObject
{
	typedef CCoreMinimalObject Super;

public:
	static constexpr wchar_t FileExtension[] = L".gy";

	CAssetPackage();
	CAssetPackage(int);

public:
	virtual bool Save();
	virtual bool Load();
	bool SaveNewBlueprint(const std::wstring& InPath, const std::string& InParentObjectName);
public:
	void SetAssetRelativePath(const string& InNewPath) { AssetRelativePath = InNewPath; }
	void SetAssetName(const string& InAssetName) { AssetName = InAssetName; }
	void SetClassObject(CClassObject* InClass) { ClassObject = InClass; }

public:
	const std::string& GetAssetName() const { return AssetName; }
	std::wstring GetPackagePath() const;
	CClassObject* GetClassObject() const { return ClassObject; }
	vector<std::string>& GetBlueprintData() { return BlueprintDatas; }
protected:
	std::string AssetRelativePath;
	std::string AssetName;
	vector<std::string> BlueprintDatas;
	void SerializeContents(FArchive& Archive, const std::string& DefaultObjectName, FNativeClass& Bytecode);

	CClassObject* ClassObject = nullptr;
};
