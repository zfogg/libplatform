#pragma once
#include <stdbool.h>
#include <libplatform/api.h>

// Serialize terminal queries against foreground process-group handoffs.
void terminal_input_lock(void);
bool terminal_input_trylock(void);
void terminal_input_unlock(void);
PLATFORM_API bool terminal_release_subprocess_gate(int fd);
