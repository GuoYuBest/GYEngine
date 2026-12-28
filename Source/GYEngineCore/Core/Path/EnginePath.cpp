#include "EnginePath.h"

#include <filesystem>

namespace fs = std::filesystem;

namespace
{
    fs::path ActiveProjectRoot;

    const fs::path& EngineRoot()
    {
        static const fs::path root = []()
        {
            std::wstring executable(32768, L'\0');
            const DWORD length = GetModuleFileNameW(nullptr, executable.data(),
                                                   static_cast<DWORD>(executable.size()));
            if (length == 0 || length >= executable.size())
            {
                return fs::current_path();
            }

            executable.resize(length);
            const fs::path binaryDirectory = fs::path(executable).parent_path();
            if (FEnginePathHelper::IsGameExecutable())
            {
                return binaryDirectory;
            }
            // guoyu:从可执行文件所在目录向上查找 Content 和 Shaders，避免资源路径随启动目录变化。
            for (fs::path candidate = binaryDirectory; !candidate.empty();)
            {
                std::error_code error;
                if (fs::is_directory(candidate / "Content", error) &&
                    fs::is_directory(candidate / "Shaders", error))
                {
                    return candidate;
                }
                const fs::path parent = candidate.parent_path();
                if (parent == candidate)
                {
                    break;
                }
                candidate = parent;
            }

            if (binaryDirectory.filename() == L"Win64" &&
                binaryDirectory.parent_path().filename() == L"Binaries")
            {
                return binaryDirectory.parent_path().parent_path();
            }
            return binaryDirectory;
        }();
        return root;
    }

    const fs::path& ProjectRoot()
    {
        return ActiveProjectRoot.empty() ? EngineRoot() : ActiveProjectRoot;
    }
}

bool FEnginePathHelper::IsGameExecutable()
{
#if defined(GY_GAME_RUNTIME)
    return true;
#else
    return false;
#endif
}

std::string FEnginePathHelper::GetEngineRootPath()
{
    return EngineRoot().string();
}

std::string FEnginePathHelper::GetProjectRootPath()
{
    return ProjectRoot().string();
}

void FEnginePathHelper::SetProjectRootPath(const std::wstring& InPath)
{
    ActiveProjectRoot = InPath;
}

std::string FEnginePathHelper::GetEngineBinariesPath()
{
    return (EngineRoot() / "Binaries" / "Win64").string();
}

std::string FEnginePathHelper::GetEngineLogsPath()
{
    return (ProjectRoot() / "Saved" / "Logs").string();
}

std::string FEnginePathHelper::GetEngineSavedPath()
{
    return (ProjectRoot() / "Saved").string();
}

std::string FEnginePathHelper::GetEngineSourcePath()
{
    return (EngineRoot() / "Source").string();
}

std::string FEnginePathHelper::GetEngineIntermediatePath()
{
    return (EngineRoot() / "Intermediate").string();
}

std::string FEnginePathHelper::GetEngineCodeReflectionPath()
{
    return (EngineRoot() / "Intermediate" / "x64" / "Debug" / "CodeReflection").string();
}

std::string FEnginePathHelper::GetEngineContentPath()
{
    return (ProjectRoot() / "Content").string();
}

std::string FEnginePathHelper::GetEngineBuiltinContentPath()
{
    return (EngineRoot() / "Content").string();
}

std::wstring FEnginePathHelper::GetEngineShadersPath()
{
    return (EngineRoot() / "Shaders").wstring();
}

std::string FEnginePathHelper::ResolveAbsolutePath(const std::string& InPath)
{
    return fs::absolute(fs::path(InPath)).lexically_normal().generic_string();
}
