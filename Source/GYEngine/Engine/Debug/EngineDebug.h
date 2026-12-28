#pragma once

#include <stdexcept>

namespace EngineDebug
{
	inline thread_local bool bRecoverRenderErrors = false;

	class FScopedRenderErrorRecovery
	{
	public:
		FScopedRenderErrorRecovery() { bRecoverRenderErrors = true; }
		~FScopedRenderErrorRecovery() { bRecoverRenderErrors = bPrevious; }
		FScopedRenderErrorRecovery(const FScopedRenderErrorRecovery&) = delete;
		FScopedRenderErrorRecovery& operator=(const FScopedRenderErrorRecovery&) = delete;

	private:
		bool bPrevious = bRecoverRenderErrors;
	};
}

#define ANALYSIS_HRESULT(InValue) \
{\
	HRESULT HandleResult = InValue;\
	if (FAILED(HandleResult))\
	{\
		Engine_Log_Error("Error = %i",(int)HandleResult);\
		if (EngineDebug::bRecoverRenderErrors)\
		{\
			throw std::runtime_error("A render resource could not be created.");\
		}\
		assert(0);\
	}\
	else if (SUCCEEDED(HandleResult))\
	{\
		 \
	}\
}
