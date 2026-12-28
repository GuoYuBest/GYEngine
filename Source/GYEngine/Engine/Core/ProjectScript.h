#pragma once

#include <filesystem>
#include <memory>
#include <string>

class CWorld;

class FProjectScript
{
public:
	FProjectScript();
	~FProjectScript();

	bool Start(CWorld& World, const std::filesystem::path& ScriptPath, std::string& Error);
	bool Tick(float DeltaSeconds, std::string& Error);

private:
	struct FState;
	std::unique_ptr<FState> State;
};
