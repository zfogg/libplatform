#pragma once
#include <libplatform/api.h>
/** @file stats.h
 * @brief Statistics worker for error totals and memory reports. Signal handlers may only request a report.
 */
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
PLATFORM_API void debug_stats_set_main_thread_id(void);
PLATFORM_API uint64_t debug_stats_get_main_thread_id(void);
PLATFORM_API int debug_stats_init(void);
PLATFORM_API int debug_stats_start_thread(void);
PLATFORM_API void debug_stats_cleanup_thread(void);
PLATFORM_API void debug_stats_destroy(void);
PLATFORM_API bool debug_stats_is_cleanup_in_progress(void);
PLATFORM_API void debug_stats_trigger_print(void);
/** Request a deferred memory report from the diagnostics worker. */
PLATFORM_API void debug_stats_trigger_memory_report(void);
PLATFORM_API void debug_stats_set_memory_report_interval(uint64_t interval_ns);
PLATFORM_API void debug_stats_print(void);
// Event-loop integration for single-threaded WASM builds.
PLATFORM_API void debug_stats_poll(void);
#ifdef __cplusplus
}
#endif
