#ifndef LIBPLATFORM_UTIL_STRING_H
#define LIBPLATFORM_UTIL_STRING_H

#include <libplatform/api.h>
#include <stddef.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifdef _WIN32
#include <BaseTsd.h>
typedef SSIZE_T ssize_t;
#else
#include <sys/types.h>
#endif

PLATFORM_API int platform_vsnprintf(char *str, size_t size, const char *format, va_list ap);
PLATFORM_API int platform_vasprintf(char **strp, const char *format, va_list ap);
PLATFORM_API int platform_asprintf(char **strp, const char *format, ...);
PLATFORM_API ssize_t platform_getline(char **lineptr, size_t *n, FILE *stream);
PLATFORM_API char *platform_strdup(const char *s);
PLATFORM_API int platform_strcasecmp(const char *s1, const char *s2);
PLATFORM_API int platform_strncasecmp(const char *s1, const char *s2, size_t n);
PLATFORM_API size_t platform_strlcpy(char *dst, const char *src, size_t size);
PLATFORM_API int platform_strncpy(char *dst, size_t dst_size, const char *src, size_t count);
PLATFORM_API char *platform_strtok_r(char *str, const char *delim, char **saveptr);

PLATFORM_API void escape_ascii(const char *str, const char *escape_char, char *out_buffer, size_t out_buffer_size);

PLATFORM_API bool validate_shell_safe(const char *str, const char *allowed_chars);
PLATFORM_API bool escape_path_for_shell(const char *path, char *out_buffer, size_t out_buffer_size);

typedef enum platform_color {
  PLATFORM_COLOR_GREY,
  PLATFORM_COLOR_FATAL,
  PLATFORM_COLOR_DEBUG,
  PLATFORM_COLOR_INFO,
  PLATFORM_COLOR_ERROR,
  PLATFORM_COLOR_WARN,
  PLATFORM_COLOR_DEV,
  PLATFORM_COLOR_RESET,
  PLATFORM_COLOR_COUNT
} platform_color_t;

PLATFORM_API void platform_color_set_enabled(bool enabled);
PLATFORM_API void platform_color_set_truecolor_supported(bool supported);
PLATFORM_API void platform_color_set_code(platform_color_t color, const char *ansi_code);
PLATFORM_API const char *platform_colored_string(bool enabled, platform_color_t color, const char *text);

#endif /* LIBPLATFORM_UTIL_STRING_H */

#ifdef __cplusplus
}
#endif
