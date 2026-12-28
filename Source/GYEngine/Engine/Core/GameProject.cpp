#include "GameProject.h"

#if EDITOR_ENGINE
#include "Level.h"
#include "../EngineMinimal.h"
#include <ShObjIdl.h>
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <optional>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")

namespace
{
	namespace fs = std::filesystem;
	std::optional<FGameProject> ActiveProject;
	constexpr auto StarterLevel = L"Content/Levels/Main.gylevel";
	constexpr auto ShortcutName = L"Open in GYEngine.lnk";
	constexpr auto ProjectVersion = 1;
	constexpr auto MaximumProjectFileBytes = 65536;

	bool HasProjectExtension(const fs::path& Path)
	{
		return _wcsicmp(Path.extension().c_str(), FGameProject::FileExtension) == 0 && !Path.stem().empty();
	}

	bool IsRelativeChild(const fs::path& Path)
	{
		if (Path.empty() || Path.has_root_path())
		{
			return false;
		}
		return std::none_of(Path.begin(), Path.end(), [](const fs::path& Part)
		{
			return Part.empty() || Part == L"." || Part == L".." || Part.native().find(L':') != std::wstring::npos;
		});
	}

	bool ResolveProjectLevel(const fs::path& Root, const fs::path& Level, bool bExisting, fs::path& Result)
	{
		if (_wcsicmp(Level.extension().c_str(), CLevel::FileExtension) != 0)
		{
			return false;
		}
		std::error_code FileError;
		const auto Content = fs::canonical(Root / L"Content", FileError);
		if (FileError || !IsRelativeChild(Content.lexically_relative(Root)))
		{
			return false;
		}
		const auto Absolute = bExisting ? fs::canonical(Root / Level, FileError) : fs::weakly_canonical(Root / Level, FileError);
		if (FileError || !IsRelativeChild(Absolute.lexically_relative(Content)) ||
			(bExisting && (!fs::is_regular_file(Absolute, FileError) || FileError)))
		{
			return false;
		}
		Result = Absolute;
		return true;
	}

	fs::path GetCurrentExecutable()
	{
		std::wstring Executable(32768, L'\0');
		const DWORD Size = GetModuleFileNameW(nullptr, Executable.data(), static_cast<DWORD>(Executable.size()));
		if (!Size || Size >= Executable.size())
		{
			return {};
		}
		Executable.resize(Size);
		return Executable;
	}

	bool WriteProject(const FGameProject& Project, bool bReplace, std::string& Error)
	{
		const auto Root = Project.FilePath.parent_path();
		const auto Temporary = fs::path(Project.FilePath.native() + L".tmp-" +
			std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
		bool bWritten = false;
		{
			std::ofstream Output(Temporary, std::ios::binary);
			Output << "GYPROJECT " << ProjectVersion << '\n'
				<< std::quoted(Project.StartupLevel.lexically_relative(Root).generic_u8string()) << '\n'
				<< std::quoted(Project.EngineExecutable.generic_u8string()) << '\n';
			Output.close();
			bWritten = static_cast<bool>(Output);
		}
		const DWORD Flags = MOVEFILE_WRITE_THROUGH | (bReplace ? MOVEFILE_REPLACE_EXISTING : 0);
		if (!bWritten || !MoveFileExW(Temporary.c_str(), Project.FilePath.c_str(), Flags))
		{
			std::error_code Ignored;
			fs::remove(Temporary, Ignored);
			Error = "Could not save the .gyproject file.";
			return false;
		}
		return true;
	}

	bool WriteShortcut(const FGameProject& Project, const fs::path& Destination)
	{
		const auto CoResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		if (FAILED(CoResult) && CoResult != RPC_E_CHANGED_MODE)
		{
			return false;
		}
		bool bSaved;
		{
			ComPtr<IShellLinkW> Shortcut;
			ComPtr<IPersistFile> File;
			const auto Arguments = L"--project \"" + Project.FilePath.native() + L"\"";
			bSaved = SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Shortcut))) &&
				SUCCEEDED(Shortcut->SetPath(Project.EngineExecutable.c_str())) &&
				SUCCEEDED(Shortcut->SetArguments(Arguments.c_str())) &&
				SUCCEEDED(Shortcut->SetWorkingDirectory(Project.FilePath.parent_path().c_str())) &&
				SUCCEEDED(Shortcut.As(&File)) && SUCCEEDED(File->Save(Destination.c_str(), TRUE));
		}
		if (SUCCEEDED(CoResult))
		{
			CoUninitialize();
		}
		return bSaved;
	}
}

bool FGameProject::Create(const fs::path& ProjectFile, std::string& Error)
{
	Error.clear();
	std::error_code FileError;
	const auto Absolute = fs::absolute(ProjectFile, FileError).lexically_normal();
	if (FileError || !HasProjectExtension(Absolute))
	{
		Error = "Choose a valid .gyproject file in a new folder.";
		return false;
	}
	const auto Root = Absolute.parent_path();
	const auto Levels = Root / L"Content/Levels";
	const auto Saved = Root / L"Saved";
	const auto Shortcut = Root / ShortcutName;
	const FGameProject Project{Absolute, Root / StarterLevel, GetCurrentExecutable(), Absolute.stem().u8string()};
	if (Project.EngineExecutable.empty())
	{
		Error = "Could not locate the GYEngine executable for the project shortcut.";
		return false;
	}
	if (!fs::create_directory(Root, FileError))
	{
		Error = "Choose a new project folder inside an existing writable parent folder.";
		return false;
	}
	try
	{
		if (fs::path(Root.string()) != Root)
		{
			Error = "The project folder must be representable in the system's current Windows code page.";
		}
		else if (!fs::create_directories(Levels, FileError) || !fs::create_directory(Saved, FileError))
		{
			Error = "Could not create the project's Content/Levels and Saved folders.";
		}
		else if (CLevel::MakeProjectStarter().Save(Project.StartupLevel, Error, false) && WriteProject(Project, false, Error))
		{
			if (WriteShortcut(Project, Shortcut))
			{
				return true;
			}
			Error = "Could not create the project shortcut to GYEngine.";
		}
	}
	catch (const std::exception& Exception)
	{
		Error = Exception.what();
	}
	for (const auto& Path : {Shortcut, Project.FilePath, Project.StartupLevel, Levels, Levels.parent_path(), Saved, Root})
	{
		std::error_code Ignored;
		fs::remove(Path, Ignored);
	}
	return false;
}

bool FGameProject::Read(const fs::path& ProjectFile, FGameProject& Out, std::string& Error)
{
	Error.clear();
	std::error_code FileError;
	const auto Absolute = fs::canonical(ProjectFile, FileError);
	if (FileError || !HasProjectExtension(ProjectFile) || !HasProjectExtension(Absolute) ||
		!fs::is_regular_file(Absolute, FileError) || FileError ||
		fs::file_size(Absolute, FileError) > MaximumProjectFileBytes || FileError)
	{
		Error = "Choose an existing GYEngine .gyproject file.";
		return false;
	}
	std::ifstream Input(Absolute, std::ios::binary);
	std::string Header, LevelText, ExecutableText;
	unsigned Version = 0;
	if (!(Input >> Header >> Version) || Header != "GYPROJECT" || Version != ProjectVersion ||
		!(Input >> std::quoted(LevelText) >> std::quoted(ExecutableText)) || !(Input >> std::ws).eof())
	{
		Error = "Invalid or unsupported GYEngine project descriptor.";
		return false;
	}
	try
	{
		const auto Root = Absolute.parent_path();
		if (fs::path(Root.string()) != Root)
		{
			Error = "The project folder must be representable in the system's current Windows code page.";
			return false;
		}
		const auto RelativeLevel = fs::u8path(LevelText);
		const auto Editor = fs::u8path(ExecutableText);
		fs::path Level;
		if (!IsRelativeChild(RelativeLevel) || !ResolveProjectLevel(Root, RelativeLevel, true, Level) ||
			!Editor.is_absolute() || _wcsicmp(Editor.extension().c_str(), L".exe") != 0)
		{
			Error = "The project must name a startup .gylevel under Content and an associated engine executable.";
			return false;
		}
		Out = {Absolute, Level, Editor, Absolute.stem().u8string()};
	}
	catch (const std::exception&)
	{
		Error = "The project descriptor contains an unsupported path.";
		return false;
	}
	return true;
}

bool FGameProject::Open(const fs::path& ProjectFile, std::string& Error)
{
	FGameProject Project;
	if (!Read(ProjectFile, Project, Error))
	{
		return false;
	}
	if (ActiveProject && ActiveProject->FilePath != Project.FilePath)
	{
		Error = "Open a different project in a new GYEngine window.";
		return false;
	}
	FEnginePathHelper::SetProjectRootPath(Project.FilePath.parent_path().native());
	ActiveProject = std::move(Project);
	return true;
}

const FGameProject* FGameProject::GetActive()
{
	return ActiveProject ? &*ActiveProject : nullptr;
}

bool FGameProject::SetStartupLevel(const fs::path& Level, std::string& Error)
{
	Error.clear();
	fs::path Absolute;
	if (!ActiveProject || !ResolveProjectLevel(ActiveProject->FilePath.parent_path(), Level, true, Absolute))
	{
		Error = "Choose a saved .gylevel inside the active project's Content folder.";
		return false;
	}
	auto Updated = *ActiveProject;
	Updated.StartupLevel = std::move(Absolute);
	if (!WriteProject(Updated, true, Error))
	{
		return false;
	}
	ActiveProject = std::move(Updated);
	return true;
}

bool FGameProject::IsProjectLevel(const fs::path& Level, bool bExisting)
{
	if (!ActiveProject)
	{
		return true;
	}
	std::error_code FileError;
	const auto Absolute = fs::absolute(Level, FileError);
	fs::path Resolved;
	return !FileError && ResolveProjectLevel(ActiveProject->FilePath.parent_path(), Absolute, bExisting, Resolved);
}
#endif
