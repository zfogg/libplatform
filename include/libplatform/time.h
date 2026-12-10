#pragma once
#include <libplatform/api.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif
PLATFORM_API uint64_t time_get_ns(void);
PLATFORM_API uint64_t time_get_realtime_ns(void);
PLATFORM_API void time_ns_to_timespec(uint64_t nanoseconds, struct timespec *result);
PLATFORM_API int platform_time_pretty(uint64_t nanoseconds, int precision, char *output, size_t capacity);

#ifdef __cplusplus
}
#endif
