#pragma once

#ifndef GYCOREOBJECT_EXPORTS
#define GYCOREOBJECT_EXPORTS
#endif

#ifdef GYCOREOBJECT_EXPORTS
#define GYCOREOBJECT_API __declspec(dllexport)
#else
#define GYCOREOBJECT_API __declspec(dllimport)
#endif // EEE