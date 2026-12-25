#pragma once

#include "CoreObject/CoreMinimalObject.h"

#if defined(_WIN32)
#include "WinMainCommandParameters.h"
#endif // 1

class CEngine :public CCoreMinimalObject
{
public:
	CEngine();

	virtual int PreInitialize(
#if defined(_WIN32)
		FWinMainCommandParameters InParameters
#endif // 1
	) = 0;

	virtual int Initialize(
#if defined(_WIN32)
		FWinMainCommandParameters InParameters
#endif // 1
	) = 0;
	virtual int PostInitialize() = 0;

	virtual void Tick(float DeltaTime) {};
	virtual void OnResize(int InWidth, int InHeight) = 0;

	virtual int PreShutdown() = 0;
	virtual int Shutdown() = 0;
	virtual int PostShutdown() = 0;
};