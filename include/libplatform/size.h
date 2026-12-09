#pragma once
#include <libplatform/api.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** An exact whole-byte count in decimal, with room for yottabyte quantities. */
typedef struct {
  char bytes[40];
} platform_data_size_t;

/** Parse decimal SI/IEC sizes and bit units. Discard fractions of one byte. */
PLATFORM_API bool platform_parse_data_size(const char *text, platform_data_size_t *out);

/** Parse a size and reject values that exceed UINT64_MAX. */
PLATFORM_API bool platform_parse_size_u64(const char *text, uint64_t *out);

/** Format an exact decimal size using SI or IEC units, with two decimal places. */
PLATFORM_API void platform_format_data_size(const platform_data_size_t *size, bool binary, char *out, size_t capacity);

/** Format a native byte count using the legacy binary scale and labels. */
PLATFORM_API void format_bytes_pretty(size_t bytes, char *out, size_t capacity);

#ifdef __cplusplus
}
#endif
