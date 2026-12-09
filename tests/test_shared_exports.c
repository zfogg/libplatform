#include <libplatform/mutex.h>
#include <libplatform/rwlock.h>
#include <libplatform/cond.h>
#include <libplatform/debug/sync.h>
#ifndef _WIN32
#include "../lib/posix/terminal.h"
#endif

int main(void) {
#ifndef NDEBUG
  char buffer[8];
  if (mutex_format_state(NULL, buffer, sizeof(buffer)) != 0 ||
      rwlock_format_state(NULL, buffer, sizeof(buffer)) != 0 ||
      cond_format_state(NULL, buffer, sizeof(buffer)) != 0)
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
