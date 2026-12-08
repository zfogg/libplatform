#pragma once
#include <libplatform/api.h>
#include <stdbool.h>
#include <stdint.h>
typedef struct platform_wakeup platform_wakeup_t;
PLATFORM_API int platform_wakeup_create(platform_wakeup_t **out);
PLATFORM_API void platform_wakeup_signal(platform_wakeup_t *wake);
PLATFORM_API bool platform_wakeup_wait(platform_wakeup_t *wake, uint64_t timeout_ns);
PLATFORM_API void platform_wakeup_destroy(platform_wakeup_t *wake);
