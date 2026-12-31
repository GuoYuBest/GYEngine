#include "GameProject.h"

#if EDITOR_ENGINE
#include "Level.h"
#include "../EngineMinimal.h"
#include <ShObjIdl.h>
#include <algorithm>
#include <array>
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
	constexpr unsigned LegacyProjectVersion = 1;
	constexpr unsigned ProjectVersion = 2;
	constexpr auto MaximumProjectFileBytes = 65536;
	constexpr const wchar_t* TypeScriptTemplates[][2] = {
		{L"tsconfig.json", L"tsconfig.json"},
		{L"engine.d.ts", L"Scripts/engine.d.ts"},
		{L"main.ts", L"Scripts/main.ts"}
	};

	bool CreateTypeScriptFiles(const fs::path& Root, std::string& Error)
	{
		const auto Templates = fs::path(FEnginePathHelper::GetEngineShadersPath()).parent_path() / L"Tools/TypeScript";
		const auto Scripts = Root / L"Scripts";
		const DWORD Attributes = GetFileAttributesW(Scripts.c_str());
		if (Attributes != INVALID_FILE_ATTRIBUTES &&
			(!(Attributes & FILE_ATTRIBUTE_DIRECTORY) || (Attributes & FILE_ATTRIBUTE_REPARSE_POINT)))
		{
			Error = "Scripts must be a project directory.";
			return false;
		}
		std::error_code FileError;
		for (const auto& Entry : TypeScriptTemplates)
		{
			if (!fs::is_regular_file(Templates / Entry[0], FileError) || FileError)
			{
				Error = "The GYEngine TypeScript templates are missing from Tools/TypeScript.";
				return false;
			}
			if (fs::exists(Root / Entry[1], FileError) || FileError)
			{
				Error = "The project already contains " + fs::path(Entry[1]).generic_u8string() + ".";
				return false;
			}
		}
		const bool bCreatedDirectory = fs::create_directory(Scripts, FileError);
		if (FileError)
		{
			Error = "Could not create the project's Scripts folder.";
			return false;
		}
		size_t Copied = 0;
		for (const auto& Entry : TypeScriptTemplates)
		{
			if (!fs::copy_file(Templates / Entry[0], Root / Entry[1], FileError))
			{
				std::error_code Ignored;
				for (size_t Index = 0; Index < Copied; ++Index)
				{
					fs::remove(Root / TypeScriptTemplates[Index][1], Ignored);
				}
				if (bCreatedDirectory)
				{
					fs::remove(Scripts, Ignored);
				}
				Error = "Could not create the TypeScript project files.";
				return false;
			}
			++Copied;
		}
		return true;
	}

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

	std::wstring GetToolInvocationId()
	{
		return std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64());
	}

	bool RunProjectTool(const fs::path& ProjectFile, const wchar_t* ToolName,
		const std::wstring& Arguments, const fs::path& Diagnostics, std::string& Error)
	{
		const auto EngineRoot = fs::path(FEnginePathHelper::GetEngineShadersPath()).parent_path();
		const auto Tool = EngineRoot / L"Tools" / ToolName;
		std::error_code FileError;
		if (!fs::is_regular_file(Tool, FileError))
		{
			Error = "Could not access the GYEngine tool " + Tool.filename().u8string() + ".";
			return false;
		}

		wchar_t SystemDirectory[MAX_PATH]{};
		const UINT SystemPathLength = GetSystemDirectoryW(SystemDirectory, _countof(SystemDirectory));
		if (!SystemPathLength || SystemPathLength >= _countof(SystemDirectory))
		{
			Error = "Could not locate Windows PowerShell for " + Tool.filename().u8string() + ".";
			return false;
		}
		const auto PowerShell = fs::path(SystemDirectory) / L"WindowsPowerShell/v1.0/powershell.exe";
		std::wstring Command = L"\"" + PowerShell.native() +
			L"\" -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File \"" + Tool.native() +
			L"\" -Project \"" + ProjectFile.native() + L"\" " + Arguments +
			L" -DiagnosticsFile \"" + Diagnostics.native() + L"\"";
		STARTUPINFOW Startup{};
		Startup.cb = sizeof(Startup);
		PROCESS_INFORMATION Process{};
		if (!CreateProcessW(PowerShell.c_str(), Command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
			nullptr, ProjectFile.parent_path().c_str(), &Startup, &Process))
		{
			Error = "Could not start " + Tool.filename().u8string() + " (Windows error " + std::to_string(GetLastError()) + ").";
			return false;
		}
		CloseHandle(Process.hThread);
		DWORD ExitCode = 1;
		const bool bSucceeded = WaitForSingleObject(Process.hProcess, INFINITE) == WAIT_OBJECT_0 &&
			GetExitCodeProcess(Process.hProcess, &ExitCode) && ExitCode == 0;
		CloseHandle(Process.hProcess);
		if (!bSucceeded)
		{
			std::ifstream Input(Diagnostics, std::ios::binary);
			std::array<char, 4096> Text{};
			Input.read(Text.data(), Text.size());
			Error.assign(Text.data(), static_cast<size_t>(Input.gcount()));
			if (Error.empty())
			{
				Error = Tool.filename().u8string() + " failed (exit code " + std::to_string(ExitCode) + ").";
			}
		}
		return bSucceeded;
	}

	bool WriteSolution(const FGameProject& Project, std::string& Error)
	{
		const auto Saved = Project.FilePath.parent_path() / L"Saved";
		std::error_code FileError;
		fs::create_directories(Saved, FileError);
		if (FileError)
		{
			Error = "Could not access the project's Saved folder.";
			return false;
		}

		const auto Editor = fs::is_regular_file(Project.EngineExecutable, FileError)
			? Project.EngineExecutable : GetCurrentExecutable();
		if (Editor.empty())
		{
			Error = "Could not locate the GYEngine executable for the generated solution.";
			return false;
		}

		const auto Diagnostics = Saved / (L"solution-" + GetToolInvocationId() + L".txt");
		const bool bSucceeded = RunProjectTool(Project.FilePath, L"GenerateGameSolution.ps1",
			L"-EngineExecutable \"" + Editor.native() + L"\"", Diagnostics, Error);
		fs::remove(Diagnostics, FileError);
		if (!bSucceeded)
		{
			return false;
		}
		for (const auto* Extension : {L".sln", L".vcxproj", L".vcxproj.filters"})
		{
			auto Artifact = Project.FilePath;
			Artifact.replace_extension(Extension);
			if (!fs::is_regular_file(Artifact, FileError))
			{
				Error = "The solution generator did not produce " + Artifact.filename().u8string() + ".";
				return false;
			}
		}
		return true;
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
				<< std::quoted(Project.EngineExecutable.generic_u8string()) << '\n'
				<< GetRenderPipelineName(Project.RenderPipeline) << '\n';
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
	bool bCreatedScripts = false;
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
			if (!WriteShortcut(Project, Shortcut))
			{
				Error = "Could not create the project shortcut to GYEngine.";
			}
			else if (CreateTypeScriptFiles(Root, Error))
			{
				bCreatedScripts = true;
				if (WriteSolution(Project, Error))
				{
					return true;
				}
			}
		}
	}
	catch (const std::exception& Exception)
	{
		Error = Exception.what();
	}
	if (bCreatedScripts)
	{
		std::error_code Ignored;
		for (const auto& Entry : TypeScriptTemplates)
		{
			fs::remove(Root / Entry[1], Ignored);
		}
		fs::remove(Root / L"Scripts", Ignored);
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
	return ReadDescriptor(ProjectFile, Out, Error, true);
}

bool FGameProject::ReadDescriptor(const fs::path& ProjectFile, FGameProject& Out,
	std::string& Error, bool bRequireStartupLevel)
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
	std::string Header, LevelText, ExecutableText, RenderPipelineText;
	unsigned Version = 0;
	ERenderPipeline Pipeline = ERenderPipeline::Forward;
	if (!(Input >> Header >> Version) || Header != "GYPROJECT" ||
		(Version != LegacyProjectVersion && Version != ProjectVersion) ||
		!(Input >> std::quoted(LevelText) >> std::quoted(ExecutableText)) ||
		(Version == ProjectVersion && (!(Input >> RenderPipelineText) || !ParseRenderPipeline(RenderPipelineText, Pipeline))) ||
		!(Input >> std::ws).eof())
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
		if (!IsRelativeChild(RelativeLevel) || !ResolveProjectLevel(Root, RelativeLevel, bRequireStartupLevel, Level) ||
			!Editor.is_absolute() || _wcsicmp(Editor.extension().c_str(), L".exe") != 0)
		{
			Error = "The project must name a startup .gylevel under Content and an associated engine executable.";
			return false;
		}
		Out = {Absolute, Level, Editor, Absolute.stem().u8string(), Pipeline};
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
	CLevel SavedLevel;
	if (!SavedLevel.Load(Absolute, Error))
	{
		return false;
	}

	FGameProject Updated;
	if (!ReadDescriptor(ActiveProject->FilePath, Updated, Error, false))
	{
		return false;
	}
	Updated.StartupLevel = std::move(Absolute);
	if (!WriteProject(Updated, true, Error))
	{
		return false;
	}
	ActiveProject = std::move(Updated);
	return true;
}

bool FGameProject::SetRenderPipeline(ERenderPipeline Pipeline, std::string& Error)
{
	if (!ActiveProject || !*GetRenderPipelineName(Pipeline))
	{
		Error = "Choose a supported render pipeline for the active project.";
		return false;
	}
	FGameProject Updated;
	if (!Read(ActiveProject->FilePath, Updated, Error))
	{
		return false;
	}
	if (Updated.RenderPipeline != Pipeline)
	{
		Updated.RenderPipeline = Pipeline;
		if (!WriteProject(Updated, true, Error))
		{
			return false;
		}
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

bool FGameProject::EnableTypeScript(const fs::path& ProjectFile, std::string& Error)
{
	FGameProject Project;
	return Read(ProjectFile, Project, Error) && CreateTypeScriptFiles(Project.FilePath.parent_path(), Error);
}

bool FGameProject::HasTypeScript()
{
	std::error_code Error;
	return ActiveProject && fs::exists(ActiveProject->FilePath.parent_path() / L"tsconfig.json", Error);
}

bool FGameProject::CompileTypeScript(fs::path& CompiledScript, std::string& Error, bool bPlaySnapshot)
{
	CompiledScript.clear();
	Error.clear();
	if (!ActiveProject)
	{
		return true;
	}
	const auto ProjectRoot = ActiveProject->FilePath.parent_path();
	std::error_code FileError;
	const bool bConfigured = fs::exists(ProjectRoot / L"tsconfig.json", FileError);
	if (FileError || !bConfigured)
	{
		if (FileError)
		{
			Error = "Could not inspect the project's tsconfig.json.";
		}
		return !FileError;
	}

	const auto OutputDirectory = ProjectRoot / L"Saved/ScriptBuild";
	fs::create_directories(OutputDirectory, FileError);
	if (FileError)
	{
		Error = "Could not access Saved/ScriptBuild.";
		return false;
	}
	const auto BuildId = GetToolInvocationId();
	const auto Diagnostics = OutputDirectory / (L"compile-" + BuildId + L".txt");
	const auto Bundle = OutputDirectory / (bPlaySnapshot ? L"Play-" + BuildId + L".js" : L"Game.js");
	if (!RunProjectTool(ActiveProject->FilePath, L"BuildGameScripts.ps1",
		L"-OutputFile \"" + Bundle.native() + L"\"", Diagnostics, Error))
	{
		return false;
	}
	if (!fs::is_regular_file(Bundle, FileError))
	{
		Error = "TypeScript compilation did not produce " + Bundle.filename().u8string() + ".";
		return false;
	}
	CompiledScript = Bundle;
	return true;
}

bool FGameProject::GenerateSolution(const fs::path& ProjectFile, std::string& Error)
{
	FGameProject Project;
	return Read(ProjectFile, Project, Error) && WriteSolution(Project, Error);
}
#endif
