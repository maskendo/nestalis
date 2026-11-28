#pragma once

#if defined(NESTALIS_STATIC)
#define NESTALIS_API
#elif defined(_WIN32) || defined(_WIN64)
#if defined(NESTALIS_BUILD)
#define NESTALIS_API __declspec (dllexport)
#else
#define NESTALIS_API __declspec (dllimport)
#endif
#else
#define NESTALIS_API __attribute__ ((visibility ("default")))
#endif