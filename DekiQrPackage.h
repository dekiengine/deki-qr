#pragma once

#ifdef _WIN32
#ifdef DEKI_QR_EXPORTS
#define DEKI_QR_API __declspec(dllexport)
#else
#define DEKI_QR_API __declspec(dllimport)
#endif
#else
#define DEKI_QR_API __attribute__((visibility("default")))
#endif
