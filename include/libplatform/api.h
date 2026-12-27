// Shared-library visibility and static-consumer linkage.
#pragma once

#if defined(_WIN32)
#  if defined(PLATFORM_BUILDING_DLL)
#    define PLATFORM_API __declspec(dllexport)
#  elif defined(PLATFORM_STATIC)
#    define PLATFORM_API
#  else
#    define PLATFORM_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define PLATFORM_API __attribute__((visibility("default")))
#else
#  define PLATFORM_API
#endif

// Compatibility for consumers of the original spelling.
#define LIBPLATFORM_API PLATFORM_API

// Generated ABI configuration frozen to how libplatform was built.
// Falls back to NDEBUG only when headers are parsed outside a configured build.
#if defined(__has_include)
#  if __has_include(<libplatform/abi_config.h>)
#    include <libplatform/abi_config.h>
#  endif
#endif
#ifndef LIBPLATFORM_DEBUG_SYNC
#  ifdef NDEBUG
#    define LIBPLATFORM_DEBUG_SYNC 0
#  else
#    define LIBPLATFORM_DEBUG_SYNC 1
#  endif
#endif
