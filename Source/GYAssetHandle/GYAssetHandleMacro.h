#pragma once

#ifndef GYASSETHANDLE_EXPORTS
#define GYASSETHANDLE_EXPORTS
#endif

#ifdef GYASSETHANDLE_EXPORTS
#define GYASSETHANDLE_API __declspec(dllexport)
#else
#define GYASSETHANDLE_API __declspec(dllimport)
#endif // EEE