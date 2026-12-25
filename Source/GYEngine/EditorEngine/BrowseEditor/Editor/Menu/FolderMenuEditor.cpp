#include "FolderMenuEditor.h"

#include <filesystem>

namespace fs = std::filesystem;

namespace
{
	fs::path ResolveContentFolder(const std::string& Directory, bool bAllowRoot)
	{
		std::error_code Error;
		const auto ContentRoot = fs::canonical(FEnginePathHelper::GetEngineContentPath(), Error);
		if (Error)
		{
			return {};
		}

		const auto Folder = fs::canonical(Directory, Error);
		if (Error || !fs::is_directory(Folder, Error))
		{
			return {};
		}

		const auto Relative = Folder.lexically_relative(ContentRoot);
		if (Relative.empty() || *Relative.begin() == ".." || (Relative == "." && !bAllowRoot))
		{
			return {};
		}
		return Folder;
	}

	bool IsValidFolderName(const std::string& Name)
	{
		return !Name.empty() && Name.back() != '.' && Name.back() != ' ' &&
			Name.find_first_of("<>:\"/\\|?*") == std::string::npos;
	}
}

void FFolderMenuEditor::DrawEditor(float DeltaTime)
{
	if (!ImGui::BeginPopupContextItem())
	{
		return;
	}

	if (ImGui::Button("New Folder"))
	{
		NewFolderName[0] = '\0';
		OperationError.clear();
		ImGui::OpenPopup("New Folder");
	}

	const bool bSubfolder = !ResolveContentFolder(Path, false).empty();
	ImGui::BeginDisabled(!bSubfolder);
	if (ImGui::Button("Delete Empty Folder"))
	{
		OperationError.clear();
		ImGui::OpenPopup("Delete Empty Folder");
	}
	ImGui::EndDisabled();

	if (ImGui::BeginPopupModal("New Folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		if (ImGui::InputText("Folder Name", NewFolderName, IM_ARRAYSIZE(NewFolderName)))
		{
			OperationError.clear();
		}

		if (ImGui::Button("Create"))
		{
			const auto Folder = ResolveContentFolder(Path, true);
			if (Folder.empty() || !IsValidFolderName(NewFolderName))
			{
				OperationError = "Enter a valid folder name inside Content.";
			}
			else
			{
				const auto NewPath = Folder / fs::u8path(NewFolderName);
				try
				{
					if (fs::path(NewPath.string()) != NewPath)
					{
						OperationError = "The folder name cannot be represented by the project's path encoding.";
					}
					else if (CreateDirectoryW(NewPath.c_str(), nullptr))
					{
						ImGui::CloseCurrentPopup();
					}
					else
					{
						OperationError = "Could not create the folder. Check the name and whether it already exists.";
					}
				}
				catch (const std::system_error&)
				{
					OperationError = "The folder name cannot be represented by the project's path encoding.";
				}
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel"))
		{
			ImGui::CloseCurrentPopup();
		}
		ImGui::TextWrapped("%s", OperationError.c_str());
		ImGui::EndPopup();
	}

	if (ImGui::BeginPopupModal("Delete Empty Folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		const auto Folder = ResolveContentFolder(Path, false);
		ImGui::TextWrapped("Delete empty folder %s?", Folder.u8string().c_str());
		if (ImGui::Button("Delete"))
		{
			if (!Folder.empty() && RemoveDirectoryW(Folder.c_str()))
			{
				ImGui::CloseCurrentPopup();
			}
			else
			{
				OperationError = "Could not delete the folder. Only empty subfolders can be deleted.";
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel"))
		{
			ImGui::CloseCurrentPopup();
		}
		ImGui::TextWrapped("%s", OperationError.c_str());
		ImGui::EndPopup();
	}

	ImGui::EndPopup();
}
