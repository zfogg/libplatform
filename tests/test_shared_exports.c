#include <libplatform/mutex.h>
#include <libplatform/rwlock.h>
#include <libplatform/cond.h>
#include <libplatform/debug/backtrace.h>
#include <libplatform/debug/sync.h>
#include <string.h>
#ifndef _WIN32
#include "../lib/posix/terminal.h"
#endif

static void noop_line_writer(const char *line, void *user_data) {
  (void)line;
  (void)user_data;
}

static const char *noop_color_fn(backtrace_color_t color, const char *text) {
  (void)color;
  return text;
}

int main(void) {
  platform_mutex_stack_set_callbacks(NULL);
  debug_sync_set_line_writer(noop_line_writer, NULL);
  debug_sync_set_line_writer(NULL, NULL);
  backtrace_set_color_fn(noop_color_fn);
  backtrace_set_color_fn(NULL);
#if LIBPLATFORM_DEBUG_SYNC
  char buffer[8];
  if (mutex_format_state(NULL, buffer, sizeof(buffer)) != 0 ||
      rwlock_format_state(NULL, buffer, sizeof(buffer)) != 0 ||
      cond_format_state(NULL, buffer, sizeof(buffer)) != 0)
    return 1;
  rwlock_t lock;
  if (rwlock_init(&lock, "export-test") != 0 || rwlock_rdlock(&lock) != 0)
    return 1;
  char state[256];
  if (rwlock_format_state(&lock, state, sizeof(state)) <= 0 ||
      !strstr(state, "READ_LOCKED=1"))
    return 1;
  if (rwlock_rdunlock(&lock) != 0 || rwlock_wrlock(&lock) != 0)
    return 1;
  if (rwlock_format_state(&lock, state, sizeof(state)) <= 0 ||
      !strstr(state, "WRITE_LOCKED_BY="))
    return 1;
  if (rwlock_wrunlock(&lock) != 0 || rwlock_destroy(&lock) != 0)
    return 1;
  void (*check_deadlocks)(void) = debug_sync_check_cond_deadlocks;
  if (!check_deadlocks)
    return 1;
#endif
#ifndef _WIN32
  bool (*release_gate)(int) = terminal_release_subprocess_gate;
  if (!release_gate)
    return 1;
#endif
  return 0;
}
