#pragma once
#include <libplatform/api.h>
#include <stddef.h>

typedef int (*platform_clipboard_format_paths_fn)(const char *const *paths, size_t count, char *output,
                                                   size_t capacity);
PLATFORM_API void platform_clipboard_set_path_formatter(platform_clipboard_format_paths_fn formatter);
PLATFORM_API int platform_clipboard_read(char *output, size_t capacity);
