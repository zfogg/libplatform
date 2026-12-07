#pragma once
#include <libplatform/api.h>
/** @file errno.h
 * @brief Dedicated worker for all pending errno stacks and handled history. Signal handlers may only request a report.
 */
#include <application/common/error_codes.h>
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
PLATFORM_API asciichat_error_t debug_errno_init(void);
PLATFORM_API asciichat_error_t debug_errno_start_thread(void);
PLATFORM_API void debug_errno_cleanup_thread(void);
PLATFORM_API void debug_errno_destroy(void);
PLATFORM_API bool debug_errno_is_cleanup_in_progress(void);
PLATFORM_API void debug_errno_trigger_print(void);
// Schedule one-shot error reports.
PLATFORM_API void debug_errno_print_delayed(uint64_t delay_ns);
PLATFORM_API void debug_errno_print(void);
// Event-loop integration for single-threaded WASM builds.
PLATFORM_API void debug_errno_poll(void);
#ifdef __cplusplus
}
#endif
