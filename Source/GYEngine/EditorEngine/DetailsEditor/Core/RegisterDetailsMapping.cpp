#include "RegisterDetailsMapping.h"

map<std::string, shared_ptr<FClassDetailsMapping>> FRegisterDetailsMapping::ClassDetailsMappings;
map<std::string, shared_ptr<FPropertyDetailsMapping>> FRegisterDetailsMapping::PropertyDetailsMappings;

void FRegisterDetailsMapping::RegisterClassDetails(const std::string& InClassName, shared_ptr<FClassDetailsMapping> InMapping)
{
	if (InMapping && !InClassName.empty())
	{
		ClassDetailsMappings.insert(std::pair<string, shared_ptr<FClassDetailsMapping>>(InClassName, InMapping));
	}
}

void FRegisterDetailsMapping::RegisterPropertyDetails(const std::string& InPropertyName, shared_ptr<FPropertyDetailsMapping> InMapping)
{
	if (InMapping && !InPropertyName.empty())
	{
		PropertyDetailsMappings.insert(std::pair<string, shared_ptr<FPropertyDetailsMapping>>(InPropertyName, InMapping));
	}
}

shared_ptr<FClassDetailsMapping> FRegisterDetailsMapping::FindClass(const std::string& InClassName)
{
	auto iterator = ClassDetailsMappings.find(InClassName);
	if (iterator != ClassDetailsMappings.end())
	{
		return iterator->second;
	}

	return nullptr;
}

shared_ptr<FPropertyDetailsMapping> FRegisterDetailsMapping::FindProperty(const std::string& InPropertyName)
{
	auto iterator = PropertyDetailsMappings.find(InPropertyName);
	if (iterator != PropertyDetailsMappings.end())
	{
		return iterator->second;
	}

	return nullptr;
}

bool FRegisterDetailsMapping::UpdateClassWidget(CCoreMinimalObject* InObject)
{
	if (InObject)
	{
		for (auto& Tmp : InObject->GetNativeClass().InheritClassTypes)
		{
			//需要考虑继承关系 映射继承的内容
			if (shared_ptr<FClassDetailsMapping> ClassDetailsMapping = FindClass(Tmp))
			{
				ClassDetailsMapping->UpdateDetailsWidget(InObject);
			}
		}
	}

	return false;
}

namespace
{
const std::string* FindEditableCategory(CPropertyObject& Property)
{
	// guoyu:分区显示和字段绘制共用分类与编辑器映射检查，避免空分区。
	const auto& Metas = Property.GetNativeClass().Metas;
	const auto Category = Metas.find("Category");
	if (Category == Metas.end() || Category->second.empty() ||
		!FRegisterDetailsMapping::FindProperty(Property.GetType()))
	{
		return nullptr;
	}

	return &Category->second;
}
}

bool FRegisterDetailsMapping::HasEditableProperties(CPropertyObject* InProperty)
{
	for (auto* Property = InProperty; Property; Property = dynamic_cast<CPropertyObject*>(Property->Nest))
	{
		if (FindEditableCategory(*Property))
		{
			return true;
		}
	}

	return false;
}

bool FRegisterDetailsMapping::UpdatePropertyWidget(CPropertyObject* InProperty, const char* HiddenCategory)
{
	std::map<std::string, std::vector<CPropertyObject*>> Categories;
	for (auto* Property = InProperty; Property; Property = dynamic_cast<CPropertyObject*>(Property->Nest))
	{
		if (const auto* Category = FindEditableCategory(*Property); Category && *Category != HiddenCategory)
		{
			Categories[*Category].push_back(Property);
		}
	}

	for (const auto& Category : Categories)
	{
		if (ImGui::CollapsingHeader(Category.first.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
		{
			for (auto* Property : Category.second)
			{
				UpdatePropertyWidgetElement(Property);
			}
		}
	}

	return !Categories.empty();
}

bool FRegisterDetailsMapping::UpdatePropertyWidgetNoCategory(CPropertyObject* InProperty)
{
	//收集我们的类别
	while (InProperty)
	{
		InProperty = UpdatePropertyWidgetElement(InProperty);
	}

	return true;
}

CPropertyObject* FRegisterDetailsMapping::UpdatePropertyWidgetElement(CPropertyObject* InProperty)
{
	if (auto InDetailsProperty = FindProperty(InProperty->GetType().c_str()))
	{
		if (InDetailsProperty->UpdateDetailsWidget(InProperty))
		{
			if (CCoreMinimalObject* InObject = dynamic_cast<CCoreMinimalObject*>(InProperty->GetOuter()))
			{
				InObject->UpdateEditorPropertyDetails(InProperty);
			}
		}
	}

	return dynamic_cast<CPropertyObject*>(InProperty->Nest);
}

bool FRegisterDetailsMapping::UpdatePropertyWidgetKeyValue(CPropertyObject* InProperty)
{
	//收集我们的类别
	while (InProperty)
	{
		InProperty = UpdatePropertyWidgetElement(InProperty);//Key

		ImGui::SameLine();

		InProperty = UpdatePropertyWidgetElement(InProperty);//Value
	}

	return true;
}
