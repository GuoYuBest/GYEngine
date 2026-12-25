#pragma once

#ifndef GYENGINECORE_EXPORTS
#define GYENGINECORE_EXPORTS
#endif

#ifdef GYENGINECORE_EXPORTS
#define GYENGINECORE_API __declspec(dllexport)
#else
#define GYENGINECORE_API __declspec(dllimport)
#endif // EEE