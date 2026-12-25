#include "EditorCommon.h"
#include "../BlueprintEditor/ObjectBlueprintEditor/ObjectBlueprintEditor.h"

#include <algorithm>
#include <list>

namespace
{
	struct FOpenBlueprint
	{
		explicit FOpenBlueprint(const std::string& BlueprintName)
			: Editor(std::make_shared<FObjectBlueprintEditor>())
		{
			Editor->BlueprintName = BlueprintName;
			Editor->InitializeEditor();
		}

		FOpenBlueprint(const FOpenBlueprint&) = delete;
		FOpenBlueprint& operator=(const FOpenBlueprint&) = delete;

		~FOpenBlueprint()
		{
			Editor->ShutdownEditor();
		}

		std::shared_ptr<FObjectBlueprintEditor> Editor;
	};

	std::list<FOpenBlueprint> OpenBlueprints;

	auto FindBlueprint(const std::string& BlueprintName)
	{
		return std::find_if(OpenBlueprints.begin(), OpenBlueprints.end(), [&BlueprintName](const FOpenBlueprint& Item)
		{
			return Item.Editor->BlueprintName == BlueprintName;
		});
	}
}

namespace BlueprintEditorSelected
{
	void Add(EBlueprintSelectedType InType, const std::string& InBlueprintName)
	{
		if (InType != BlueprintSelected_Object || InBlueprintName.empty() ||
			FindBlueprint(InBlueprintName) != OpenBlueprints.end())
		{
			return;
		}

		OpenBlueprints.emplace_back(InBlueprintName);
	}

	void Close(const std::string& InBlueprintName)
	{
		const auto Item = FindBlueprint(InBlueprintName);
		if (Item != OpenBlueprints.end())
		{
			OpenBlueprints.erase(Item);
		}
	}

	void Tick(float DeltaTime)
	{
		for (auto Item = OpenBlueprints.begin(); Item != OpenBlueprints.end();)
		{
			Item->Editor->DrawEditor(DeltaTime);
			if (Item->Editor->bOpenBlueprint)
			{
				++Item;
			}
			else
			{
				// guoyu:就地移除已关闭的窗口，当前迭代器直接移到下一个窗口。
				Item = OpenBlueprints.erase(Item);
			}
		}
	}
}
