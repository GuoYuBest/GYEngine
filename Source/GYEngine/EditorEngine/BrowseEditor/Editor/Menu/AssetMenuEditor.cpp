#include "AssetMenuEditor.h"
#include "FolderMenuEditor.h"
#include "CodeReflection/ClassManage.h"
#include "CoreObject/ClassObject.h"
#include "../../Core/AssetEditorCommon.h"
#include "../../../Core/EditorCommon.h"
#include "../../../MaterialEditor/MaterialEditor.h"
#include "../../../../Engine/Interface/DirectXDeviceInterfece.h"
#include "Core/AssetAssistLibrary.h"
#include "Core/ImportedAsset.h"
#include "Core/MaterialAsset.h"

#include <commdlg.h>
#include <filesystem>

void FAssetMenuEditor::RequestCreateDialog()
{
	if (auto SelectedFolder = CurrentSelectAssetPath.lock())
	{
		TargetDirectory = SelectedFolder->FileDirectory;
		AssetName[0] = '\0';
		CreationError.clear();
		ClassFilter.Clear();
		ParentClassIndex = -1;
		bOpenCreateDialog = true;
	}
}

void FAssetMenuEditor::ImportAsset()
{
	const auto SelectedFolder = CurrentSelectAssetPath.lock();
	if (!SelectedFolder)
	{
		return;
	}

	const std::filesystem::path Directory(SelectedFolder->FileDirectory);
	std::wstring SourcePath(32768, L'\0');
	OPENFILENAMEW Dialog = {};
	Dialog.lStructSize = sizeof(Dialog);
	Dialog.hwndOwner = IDirectXDeviceInterfece_Struct().GetMainWindowHandle();
	Dialog.lpstrFilter = L"Supported assets (*.obj;*.dds;*.fbx)\0*.obj;*.dds;*.fbx\0";
	Dialog.lpstrFile = SourcePath.data();
	Dialog.nMaxFile = static_cast<DWORD>(SourcePath.size());
	Dialog.lpstrTitle = L"Import Asset";
	Dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	if (!GetOpenFileNameW(&Dialog))
	{
		if (CommDlgExtendedError() != 0)
		{
			ImportStatus = "Could not open the file picker.";
		}
		return;
	}

	std::filesystem::path ImportedPath;
	std::string Error;
	if (!ImportedAsset::Import(SourcePath.c_str(), Directory, ValidateImportedAsset, ImportedPath, Error))
	{
		ImportStatus = std::move(Error);
		return;
	}

	ImportStatus = "Imported " + ImportedPath.filename().u8string();
}

void FAssetMenuEditor::RequestMaterialDialog()
{
	if (const auto SelectedFolder = CurrentSelectAssetPath.lock())
	{
		TargetDirectory = SelectedFolder->FileDirectory;
		AssetName[0] = '\0';
		CreationError.clear();
		bOpenMaterialDialog = true;
	}
}

void FAssetMenuEditor::DrawMaterialDialog()
{
	if (bOpenMaterialDialog)
	{
		ImGui::OpenPopup("Create Material");
		bOpenMaterialDialog = false;
	}
	if (!ImGui::BeginPopupModal("Create Material", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		return;
	}

	ImGui::TextWrapped("%s", std::filesystem::path(TargetDirectory).u8string().c_str());
	if (ImGui::IsWindowAppearing())
	{
		ImGui::SetKeyboardFocusHere();
	}
	const bool bEnter = ImGui::InputText("Asset Name", AssetName, IM_ARRAYSIZE(AssetName), ImGuiInputTextFlags_EnterReturnsTrue);
	if (ImGui::IsItemEdited())
	{
		CreationError.clear();
	}
	if (!CreationError.empty())
	{
		ImGui::TextWrapped("%s", CreationError.c_str());
	}

	ImGui::BeginDisabled(AssetName[0] == '\0');
	const bool bCreate = ImGui::Button("Create");
	ImGui::EndDisabled();
	if ((bCreate || bEnter) && AssetName[0] != '\0')
	{
		std::filesystem::path CreatedPath;
		if (MaterialAsset::Create(TargetDirectory, AssetName, CreatedPath, CreationError))
		{
			MaterialEditor::Open(CreatedPath.generic_string());
			ImGui::CloseCurrentPopup();
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Cancel"))
	{
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void FAssetMenuEditor::DrawToolbar()
{
	ImGui::BeginDisabled(CurrentSelectAssetPath.expired());
	if (ImGui::Button("New Blueprint"))
	{
		RequestCreateDialog();
	}
	ImGui::SameLine();
	if (ImGui::Button("Import Asset..."))
	{
		ImportAsset();
	}
	ImGui::SameLine();
	if (ImGui::Button("New Material"))
	{
		RequestMaterialDialog();
	}
	ImGui::EndDisabled();

	if (!ImportStatus.empty())
	{
		ImGui::TextWrapped("%s", ImportStatus.c_str());
	}
}

void FAssetMenuEditor::DrawEditor(float DeltaTime)
{
	if (ImGui::BeginPopupContextWindow("AssetMenu", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
	{
		const auto SelectedFolder = CurrentSelectAssetPath.lock();
		if (ImGui::MenuItem("New Folder", nullptr, false, SelectedFolder != nullptr))
		{
			FolderMenuEditor.RequestCreate(SelectedFolder->FileDirectory);
		}
		if (ImGui::MenuItem("New Blueprint", nullptr, false, !CurrentSelectAssetPath.expired()))
		{
			RequestCreateDialog();
		}
		if (ImGui::MenuItem("Import Asset...", nullptr, false, !CurrentSelectAssetPath.expired()))
		{
			ImportAsset();
		}
		if (ImGui::MenuItem("New Material", nullptr, false, !CurrentSelectAssetPath.expired()))
		{
			RequestMaterialDialog();
		}
		ImGui::EndPopup();
	}

	DrawMaterialDialog();
	if (bOpenCreateDialog)
	{
		ImGui::OpenPopup("Create Blueprint");
		bOpenCreateDialog = false;
	}

	if (!ImGui::BeginPopupModal("Create Blueprint", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		return;
	}

	ImGui::TextWrapped("Folder: %s", std::filesystem::path(TargetDirectory).u8string().c_str());
	ImGui::TextUnformatted("Parent Class");
	ClassFilter.Draw("Search##ParentClass");
	if (ImGui::BeginListBox("##ParentClasses", ImVec2(-FLT_MIN, 6 * ImGui::GetTextLineHeightWithSpacing())))
	{
		for (int Index = 0; Index < FClassManage::GetNum(); ++Index)
		{
			const FClassID* Class = FClassManage::Get(Index);
			if (!Class || !Class->ClassObject || !Class->ClassObject->RegisterClassObjectDelegate.IsBound() ||
				!ClassFilter.PassFilter(Class->ClassName))
			{
				continue;
			}

			ImGui::PushID(Index);
			if (ImGui::Selectable(Class->ClassName, ParentClassIndex == Index))
			{
				ParentClassIndex = Index;
				CreationError.clear();
			}
			ImGui::PopID();
		}

		ImGui::EndListBox();
	}

	if (ImGui::InputText("Asset Name", AssetName, IM_ARRAYSIZE(AssetName)))
	{
		CreationError.clear();
	}
	ImGui::TextUnformatted("1-64 letters, digits, underscores, or hyphens");
	if (!CreationError.empty())
	{
		ImGui::TextWrapped("%s", CreationError.c_str());
	}

	ImGui::BeginDisabled(ParentClassIndex < 0 || AssetName[0] == '\0');
	if (ImGui::Button("Create"))
	{
		if (AssetAssistLibrary::CreateAndSaveBlueprint(TargetDirectory, AssetName, ParentClassIndex, CreationError))
		{
			BlueprintEditorSelected::Add(EBlueprintSelectedType::BlueprintSelected_Object, AssetName);
			ImGui::CloseCurrentPopup();
		}
	}
	ImGui::EndDisabled();

	ImGui::SameLine();
	if (ImGui::Button("Cancel"))
	{
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();
}
