#include "GYBuildTool.h"
#include "CodeReflection/CollectClassInfoFun/CollectClassInfo.h"
#include "CodeReflection/IntermediateFile/SpawnIntermediateFile.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;

namespace
{
    void WriteGeneratedFile(const fs::path& path, const std::vector<std::string>& lines)
    {
        std::string content;
        for (const auto& line : lines)
        {
            content += line;
            content += '\n';
        }

        {
            std::ifstream input(path, std::ios::binary);
            const std::string existing((std::istreambuf_iterator<char>(input)),
                                       std::istreambuf_iterator<char>());
            // guoyu:内容相同就跳过写入，保留产物时间戳，避免触发下游增量编译。
            if (input && existing == content)
            {
                return;
            }
        }

        // guoyu:先完整写入同目录的临时文件，再替换目标，避免直接截断现有产物。
        fs::path temporary = path;
        temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
        {
            std::ofstream output(temporary, std::ios::binary);
            output.write(content.data(), static_cast<std::streamsize>(content.size()));
            output.close();
            if (!output)
            {
                throw std::runtime_error("Could not write " + temporary.string());
            }
        }

        if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
        {
            const DWORD error = GetLastError();
            throw std::runtime_error("Could not replace " + path.string() +
                                     " (Windows error " + std::to_string(error) + ")");
        }
    }

    struct ReflectionNameLess
    {
        bool operator()(const std::string& left, const std::string& right) const
        {
            return _stricmp(left.c_str(), right.c_str()) < 0;
        }
    };

    using ReflectionNames = std::set<std::string, ReflectionNameLess>;

    void RemoveStaleOutputs(const fs::path& aggregate, const ReflectionNames& activeNames)
    {
        if (!fs::exists(aggregate))
        {
            return;
        }

        // guoyu:以上一轮聚合文件为清理依据，只删除本轮已不再生成的反射文件。
        std::ifstream previous(aggregate);
        if (!previous)
        {
            throw std::runtime_error("Could not read " + aggregate.string());
        }
        const std::string prefix = "#include \"";
        const std::string suffix = ".CodeReflection.cpp\"";
        const fs::path output = aggregate.parent_path();
        for (std::string line; std::getline(previous, line);)
        {
            if (line.size() <= prefix.size() + suffix.size() ||
                line.compare(0, prefix.size(), prefix) != 0 ||
                line.compare(line.size() - suffix.size(), suffix.size(), suffix) != 0)
            {
                continue;
            }

            const std::string stem = line.substr(prefix.size(), line.size() - prefix.size() - suffix.size());
            if (stem.find_first_of("/\\:") == std::string::npos && activeNames.count(stem) == 0)
            {
                fs::remove(output / (stem + ".CodeReflection.h"));
                fs::remove(output / (stem + ".CodeReflection.cpp"));
            }
        }
        if (previous.bad())
        {
            throw std::runtime_error("Could not read " + aggregate.string());
        }
    }

    void GenerateReflection(const fs::path& source, const fs::path& output, bool bEditor)
    {
        std::vector<fs::path> headers;
        for (auto entry = fs::recursive_directory_iterator(source);
             entry != fs::recursive_directory_iterator(); ++entry)
        {
            const auto& path = entry->path();
            if (entry->is_directory() && (path == source / "imgui" || (!bEditor && path == source / "EditorEngine")))
            {
                entry.disable_recursion_pending();
            }
            else if (entry->is_regular_file() && path.extension() == ".h")
            {
                headers.push_back(path);
            }
        }
        std::sort(headers.begin(), headers.end());

        fs::create_directories(output);
        ReflectionNames generatedNames;
        std::vector<std::string> includes;
        for (const auto& header : headers)
        {
            std::ifstream input(header, std::ios::binary);
            if (!input)
            {
                throw std::runtime_error("Could not open " + header.string());
            }

            std::vector<std::string> lines;
            for (std::string line; std::getline(input, line);)
            {
                lines.push_back(std::move(line));
            }
            if (input.bad())
            {
                throw std::runtime_error("Could not read " + header.string());
            }
            if (!IsCheckAllowCodeReflection(lines))
            {
                continue;
            }

            const std::string stem = header.stem().string();
            const std::string name = stem + ".CodeReflection";
            if (!generatedNames.insert(stem).second)
            {
                throw std::runtime_error("Duplicate generated name " + name + " from " + header.string());
            }

            FClassAnalysis analysis;
            if (!CollectClassInfo::Collection(header.string(), analysis))
            {
                throw std::runtime_error("Could not parse reflection declarations in " + header.string());
            }
            analysis.Filename = header.lexically_relative(source).generic_string();

            std::vector<std::string> generatedHeader;
            std::vector<std::string> generatedSource;
            if (!IntermediateFile::Builder(analysis, generatedHeader, generatedSource))
            {
                throw std::runtime_error("Could not generate reflection for " + header.string());
            }

            WriteGeneratedFile(output / (name + ".h"), generatedHeader);
            WriteGeneratedFile(output / (name + ".cpp"), generatedSource);
            includes.push_back("#include \"" + name + ".cpp\"");
        }

        if (includes.empty())
        {
            throw std::runtime_error("No reflection declarations found in " + source.string());
        }
        const fs::path aggregate = output / "LinkCodeReflection.build.cpp";
        RemoveStaleOutputs(aggregate, generatedNames);
        WriteGeneratedFile(aggregate, includes);
        std::cout << "Generated reflection for " << includes.size() << " headers.\n";
    }
}

int wmain(int argc, wchar_t* argv[])
{
    const bool bEditor = argc != 4 || std::wstring_view(argv[3]) != L"--runtime";
    if (argc != 3 && (argc != 4 || bEditor))
    {
        std::cerr << "Usage: GYBuildTool <engine source directory> <reflection output directory> [--runtime]\n";
        return 1;
    }

    try
    {
        GenerateReflection(fs::absolute(argv[1]).lexically_normal(),
                           fs::absolute(argv[2]).lexically_normal(), bEditor);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "GYBuildTool: " << error.what() << '\n';
        return 1;
    }
}
