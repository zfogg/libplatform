/** @file platform/systemd.h @brief Optional systemd service notifications. */
#pragma once
#include <libplatform/api.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#if defined(__linux__)
PLATFORM_API bool platform_systemd_is_managed(void);
PLATFORM_API void platform_systemd_notify_ready(void);
PLATFORM_API void platform_systemd_notify_status(const char *status);
PLATFORM_API void platform_systemd_notify_reloading(void);
PLATFORM_API void platform_systemd_notify_watchdog(void);
PLATFORM_API bool platform_systemd_watchdog_enabled(unsigned long long *usec);
PLATFORM_API void platform_systemd_journal_log(int level, const char *message, const char *identifier, const char *file, int line,
                                  const char *function);
#else
static inline bool platform_systemd_is_managed(void) {
  return false;
}
static inline void platform_systemd_notify_ready(void) {}
static inline void platform_systemd_notify_status(const char *status) {
  (void)status;
}
static inline void platform_systemd_notify_reloading(void) {}
static inline void platform_systemd_notify_watchdog(void) {}
static inline bool platform_systemd_watchdog_enabled(unsigned long long *usec) {
  (void)usec;
  return false;
}
static inline void platform_systemd_journal_log(int level, const char *message, const char *identifier,
                                                const char *file, int line, const char *function) {
  (void)level;
  (void)message;
  (void)identifier;
  (void)file;
  (void)line;
  (void)function;
}
#endif
