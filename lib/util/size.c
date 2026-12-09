#include <libplatform/size.h>

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const char prefixes[] = "\0kmgtpezy";
static const char *const decimal_names[] = {"", "kilo", "mega", "giga", "tera", "peta", "exa", "zetta", "yotta"};
static const char *const binary_names[] = {"", "kibi", "mebi", "gibi", "tebi", "pebi", "exbi", "zebi", "yobi"};

static bool word_matches(const char *unit, size_t length, const char *prefix, const char *word) {
  char expected[16];
  int count = snprintf(expected, sizeof(expected), "%s%s", prefix, word);
  return count >= 0 && (size_t)count == length && tolower((unsigned char)unit[0]) == expected[0] && memcmp(unit + 1, expected + 1, length - 1) == 0;
}

static bool parse_unit(const char *unit, size_t length, unsigned *power, unsigned *base, unsigned *divisor) {
  *power = 0;
  *base = 1000;
  *divisor = 1;
  if (!length || (length == 1 && tolower((unsigned char)unit[0]) == 'b'))
    return true;
  if (length == 2 && islower((unsigned char)unit[0]) && isupper((unsigned char)unit[1]))
    return false;
  for (unsigned i = 0; i < sizeof(prefixes) - 1; ++i) {
    if (i && tolower((unsigned char)unit[0]) == prefixes[i]) {
      if (length == 1 || (length == 2 && tolower((unsigned char)unit[1]) == 'b')) {
        *power = i;
        return true;
      }
      if (length == 3 && tolower((unsigned char)unit[1]) == 'i' && tolower((unsigned char)unit[2]) == 'b') {
        *power = i;
        *base = 1024;
        return true;
      }
    }
    for (unsigned binary = 0; binary <= (i != 0); ++binary) {
      const char *prefix = binary ? binary_names[i] : decimal_names[i];
      bool bits = word_matches(unit, length, prefix, "bit") || word_matches(unit, length, prefix, "bits");
      if (bits || word_matches(unit, length, prefix, "byte") || word_matches(unit, length, prefix, "bytes")) {
        *power = i;
        *base = binary ? 1024 : 1000;
        *divisor = bits ? 8 : 1;
        return true;
      }
    }
  }
  return false;
}

bool platform_parse_data_size(const char *text, platform_data_size_t *out) {
  if (!text || !out)
    return false;

  // All unit conversions terminate within 83 decimal fractional places.
  // Retaining these digits avoids binary floating-point rounding at limits.
  enum { FRACTION = 83, DIGITS = FRACTION + 41 };
  unsigned char digits[DIGITS] = {0};
  while (isspace((unsigned char)*text))
    ++text;
  const char *whole = text;
  while (*text >= '0' && *text <= '9')
    ++text;
  const char *end_whole = text;
  const char *fraction = text, *end_fraction = text;
  if (*text == '.') {
    fraction = ++text;
    while (*text >= '0' && *text <= '9')
      ++text;
    end_fraction = text;
    if (fraction == end_fraction)
      return false;
  }
  if (whole == end_whole && fraction == end_fraction)
    return false;
  while (whole < end_whole && *whole == '0')
    ++whole;
  size_t count = (size_t)(end_whole - whole);
  if (count > DIGITS - FRACTION)
    return false;
  for (size_t i = 0; i < count; ++i)
    digits[FRACTION + i] = (unsigned char)(end_whole[-1 - (ptrdiff_t)i] - '0');
  for (size_t i = 0; i < FRACTION && fraction + i < end_fraction; ++i)
    digits[FRACTION - 1 - i] = (unsigned char)(fraction[i] - '0');

  while (isspace((unsigned char)*text))
    ++text;
  const char *unit = text;
  while (isalpha((unsigned char)*text))
    ++text;
  size_t length = (size_t)(text - unit);
  while (isspace((unsigned char)*text))
    ++text;
  unsigned power, base, divisor;
  if (*text || !parse_unit(unit, length, &power, &base, &divisor))
    return false;
  for (unsigned i = 0; i < power; ++i) {
    unsigned carry = 0;
    for (size_t j = 0; j < DIGITS; ++j) {
      unsigned value = digits[j] * base + carry;
      digits[j] = (unsigned char)(value % 10);
      carry = value / 10;
    }
    if (carry)
      return false;
  }
  unsigned remainder = 0;
  for (size_t j = DIGITS; j-- > FRACTION;) {
    unsigned value = remainder * 10 + digits[j];
    digits[j] = (unsigned char)(value / divisor);
    remainder = value % divisor;
  }
  size_t last = DIGITS - 1;
  while (last > FRACTION && !digits[last])
    --last;
  count = last - FRACTION + 1;
  if (count >= sizeof(out->bytes))
    return false;
  for (size_t i = 0; i < count; ++i)
    out->bytes[i] = (char)('0' + digits[last - i]);
  out->bytes[count] = '\0';
  return true;
}

bool platform_parse_size_u64(const char *text, uint64_t *out) {
  platform_data_size_t wide;
  if (!out || !platform_parse_data_size(text, &wide))
    return false;
  uint64_t value = 0;
  for (const char *p = wide.bytes; *p; ++p) {
    unsigned digit = (unsigned)(*p - '0');
    if (value > (UINT64_MAX - digit) / 10)
      return false;
    value = value * 10 + digit;
  }
  *out = value;
  return true;
}

void platform_format_data_size(const platform_data_size_t *size, bool binary, char *out, size_t capacity) {
  static const char *const si[] = {"B", "KB", "MB", "GB", "TB", "PB", "EB", "ZB", "YB"};
  static const char *const iec[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB", "ZiB", "YiB"};
  if (!size || !out || !capacity)
    return;
  long double number = 0;
  for (const char *p = size->bytes; *p; ++p)
    number = number * 10 + (*p - '0');
  unsigned base = binary ? 1024 : 1000;
  size_t unit = 0;
  while (number >= base && unit + 1 < sizeof(si) / sizeof(*si)) {
    number /= base;
    ++unit;
  }
  if (unit)
    (void)snprintf(out, capacity, "%.2Lf %s", number, (binary ? iec : si)[unit]);
  else
    (void)snprintf(out, capacity, "%s B", size->bytes);
}
