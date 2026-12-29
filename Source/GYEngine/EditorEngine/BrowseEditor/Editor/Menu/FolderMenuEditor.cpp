#include "FolderMenuEditor.h"

#include <filesystem>
#include <string_view>
#include <utility>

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

	bool IsValidFolderName(const std::wstring& Name)
	{
		if (Name.empty() || Name.back() == L'.' || Name.back() == L' ' ||
			Name.find_first_of(L"<>:\"/\\|?*") != std::wstring::npos)
		{
			return false;
		}
		for (const wchar_t Character : Name)
		{
			if (Character < L' ')
			{
				return false;
			}
		}

		auto Device = Name.substr(0, Name.find(L'.'));
		Device.erase(Device.find_last_not_of(L' ') + 1);
		const wchar_t* ReservedNames[] = {L"CON", L"PRN", L"AUX", L"NUL", L"CONIN$", L"CONOUT$"};
		for (const wchar_t* Reserved : ReservedNames)
		{
			if (_wcsicmp(Device.c_str(), Reserved) == 0)
			{
				return false;
			}
		}
		return Device.size() != 4 ||
			(_wcsnicmp(Device.c_str(), L"COM", 3) != 0 && _wcsnicmp(Device.c_str(), L"LPT", 3) != 0) ||
			std::wstring_view(L"123456789\u00B9\u00B2\u00B3").find(Device.back()) == std::wstring_view::npos;
	}
}

void FFolderMenuEditor::DrawContextMenu(const std::string& Directory)
{
	if (!ImGui::BeginPopupContextItem())
	{
		return;
	}

	if (ImGui::MenuItem("New Folder"))
	{
		RequestCreate(Directory);
	}

	if (ImGui::MenuItem("Delete Empty Folder", nullptr, false, !ResolveContentFolder(Directory, false).empty()))
	{
		TargetDirectory = Directory;
		OperationError.clear();
		PendingDialog = EDialog::Delete;
	}
	ImGui::EndPopup();
}

void FFolderMenuEditor::RequestCreate(const std::string& Directory)
{
	TargetDirectory = Directory;
	NewFolderName[0] = '\0';
	OperationError.clear();
	PendingDialog = EDialog::Create;
}

std::string FFolderMenuEditor::TakeCreatedDirectory()
{
	return std::exchange(CreatedDirectory, std::string());
}

void FFolderMenuEditor::DrawEditor(float DeltaTime)
{
	switch (std::exchange(PendingDialog, EDialog::None))
	{
	case EDialog::Create:
		ImGui::OpenPopup("New Folder");
		break;
	case EDialog::Delete:
		ImGui::OpenPopup("Delete Empty Folder");
		break;
	case EDialog::None:
		break;
	}
	DrawCreateDialog();
	DrawDeleteDialog();
}

void FFolderMenuEditor::DrawCreateDialog()
{
	if (!ImGui::BeginPopupModal("New Folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		return;
	}

	ImGui::TextWrapped("Folder: %s", fs::path(TargetDirectory).u8string().c_str());
	if (ImGui::IsWindowAppearing())
	{
		ImGui::SetKeyboardFocusHere();
	}
	const bool bEnter = ImGui::InputText("Folder Name", NewFolderName, IM_ARRAYSIZE(NewFolderName),
		ImGuiInputTextFlags_EnterReturnsTrue);
	if (ImGui::IsItemEdited())
	{
		OperationError.clear();
	}

	if (ImGui::Button("Create") || bEnter)
	{
		try
		{
			const auto Parent = ResolveContentFolder(TargetDirectory, true);
			const auto Name = fs::u8path(NewFolderName);
			if (Parent.empty())
			{
				OperationError = "The target folder is unavailable inside Content.";
			}
			else if (!IsValidFolderName(Name.native()))
			{
				OperationError = "Enter a valid Windows folder name.";
			}
			else
			{
				const auto NewPath = fs::path(TargetDirectory) / Name;
				auto BrowserPath = NewPath.generic_string();
				if (fs::path(BrowserPath).generic_wstring() != NewPath.generic_wstring())
				{
					OperationError = "The folder name cannot be represented by the project's path encoding.";
				}
				else
				{
					BrowserPath += '/';
					if (CreateDirectoryW((Parent / Name).c_str(), nullptr))
					{
						CreatedDirectory = std::move(BrowserPath);
						ImGui::CloseCurrentPopup();
					}
					else
					{
						const DWORD Error = GetLastError();
						OperationError = Error == ERROR_ALREADY_EXISTS || Error == ERROR_FILE_EXISTS
							? "An item with this name already exists." : "Could not create the folder.";
					}
				}
			}
		}
		catch (const std::system_error&)
		{
			OperationError = "The folder name cannot be represented by the project's path encoding.";
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Cancel"))
	{
		ImGui::CloseCurrentPopup();
	}
	if (!OperationError.empty())
	{
		ImGui::TextWrapped("%s", OperationError.c_str());
	}
	ImGui::EndPopup();
}

void FFolderMenuEditor::DrawDeleteDialog()
{
	if (!ImGui::BeginPopupModal("Delete Empty Folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		return;
	}
	const auto Folder = ResolveContentFolder(TargetDirectory, false);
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
	if (!OperationError.empty())
	{
		ImGui::TextWrapped("%s", OperationError.c_str());
	}
	ImGui::EndPopup();
}
