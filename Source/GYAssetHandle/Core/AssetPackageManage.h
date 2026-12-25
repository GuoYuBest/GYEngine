#pragma once
#include "../GYAssetHandle.h"
#include "../GYAssetHandleMacro.h"
#include "AssetPackage.h"

struct GYASSETHANDLE_API FAssetPackageManage
{
public:
	static FAssetPackageManage* Get();

	static void Tick(float DeltaTime);

	static void Destroy();

public:
	void Initialize();

public:
	CAssetPackage* AddPackage(const string& InName, CAssetPackage* InPackage);
	CAssetPackage* AddNewBlueprint(const string& InName, CAssetPackage* InPackage,
		const std::wstring& InPath, const string& InParentObjectName);
	CAssetPackage* FindPackage(const string& InPackageName);
	CAssetPackage* FindPackageSafe(const string& InPackageName);
	CAssetPackage* FindPackageByPath(const std::wstring& InPath) const;
	bool RemovePackage(const string& InPackageName, CAssetPackage* InPackage);

	bool ContainsPackage(const string& InPackageName);
	bool ContainsPackageIgnoringCase(const string& InPackageName) const;
private:
	std::map<string, CAssetPackage*> Packages;

	static FAssetPackageManage* Instance;
};