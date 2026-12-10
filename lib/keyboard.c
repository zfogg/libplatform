
/* Storage capacities in elements; text buffers include the terminating NUL. */
#define PLATFORM_KEYBOARD_SEQUENCE_BUFFER_SIZE 128

/* Existing buffer budgets in bytes, including NUL for text storage. */
#define KEYBOARD_DEFERRED_KEY_CAPACITY 1024

#include <libplatform/keyboard.h>
#include <libplatform/time.h>
#include <libplatform/system.h>
#include <libplatform/time.h>
#include <utf8proc.h>
#include <string.h>
#include <stdlib.h>
#include <libplatform/atomic.h>
#define NS_PER_MS_INT 1000000ULL

keyboard_key_t keyboard_read_with_timeout(uint32_t timeout_ms) {
  uint64_t deadline = (platform_get_monotonic_time_us() * 1000ULL) + (uint64_t)timeout_ms * NS_PER_MS_INT;
  do {
    keyboard_key_t key = keyboard_read_nonblocking();
    if (key != KEY_NONE || timeout_ms == 0)
      return key;
    platform_sleep_ns(NS_PER_MS_INT);
  } while ((platform_get_monotonic_time_us() * 1000ULL) < deadline);
  return KEY_NONE;
}

keyboard_line_edit_result_t keyboard_read_line_interactive(keyboard_line_edit_opts_t *opts) {
  return keyboard_apply_key(opts);
}

keyboard_key_t keyboard_text_decode(keyboard_text_decoder_t *s, int input) {
  if (input == 0)
    return KEY_NONE;
  if (s->length && input >= 0x80 && input <= 0xbf) {
    s->bytes[s->length++] = (uint8_t)input;
    if (s->length < s->expected)
      return KEY_NONE;
    s->length = 0;
    utf8proc_int32_t cp;
    if (utf8proc_iterate(s->bytes, s->expected, &cp) < 0)
      return KEY_NONE;
    return (keyboard_key_t)cp;
  }
  s->length = 0;
  if (input < 0x80 || input > 255)
    return (keyboard_key_t)input;
  s->expected = input >= 0xc2 && input <= 0xdf ? 2 :
                input >= 0xe0 && input <= 0xef ? 3 :
                input >= 0xf0 && input <= 0xf4 ? 4 : 0;
  if (s->expected > 1) {
    s->bytes[0] = (uint8_t)input;
    s->length = 1;
  }
  return KEY_NONE;
}

size_t keyboard_text_encode(keyboard_key_t key, char text[UTF8_BUFFER_SIZE]) {
  if (key == KEY_NONE || !utf8proc_codepoint_valid((utf8proc_int32_t)key))
    return 0;
  utf8proc_int32_t cp = (utf8proc_int32_t)key;
  size_t bytes = (size_t)utf8proc_encode_char(cp, (utf8proc_uint8_t *)text);
  text[bytes] = '\0';
  return bytes;
}

keyboard_key_t keyboard_text_utf16(uint16_t *pending_high, uint16_t unit) {
  uint16_t high = *pending_high;
  *pending_high = 0;
  if (unit >= 0xd800 && unit <= 0xdbff) {
    *pending_high = unit;
    return KEY_NONE;
  }
  if (unit >= 0xdc00 && unit <= 0xdfff) {
    if (!high)
      return KEY_NONE;
    return (keyboard_key_t)(0x10000 + ((high - 0xd800) << 10) + unit - 0xdc00);
  }
  return (keyboard_key_t)unit;
}

static atomic_int parser_guard = 0;
static atomic_uint_least64_t background_rgb = 0;
static atomic_uint_least64_t background_ns = 0;
static atomic_bool background_query_pending = false;
static atomic_uint_fast64_t background_query_deadline_us = 0;
static keyboard_key_t deferred[KEYBOARD_DEFERRED_KEY_CAPACITY];
static unsigned deferred_head, deferred_count;
static bool querying_background;

static bool parser_try_lock(void) {
  int expected = 0;
  return atomic_compare_exchange_strong(&parser_guard, &expected, 1);
}

static void parser_unlock(void) {
  atomic_store(&parser_guard, 0);
}

static bool parse_background(const char *text, uint32_t *rgb) {
  uint32_t value = 0;
  for (unsigned channel = 0; channel < 3; ++channel) {
    unsigned component = 0, digits = 0;
    while (*text) {
      unsigned digit;
      if (*text >= '0' && *text <= '9')
        digit = (unsigned)(*text - '0');
      else if (*text >= 'a' && *text <= 'f')
        digit = (unsigned)(*text - 'a' + 10);
      else if (*text >= 'A' && *text <= 'F')
        digit = (unsigned)(*text - 'A' + 10);
      else
        break;
      if (++digits > 4)
        return false;
      component = component * 16 + digit;
      ++text;
    }
    if (!digits)
      return false;
    if (channel < 2) {
      if (*text++ != '/')
        return false;
    } else if (*text != 7 && !(*text == 27 && text[1] == '\\'))
      return false;
    if (digits == 1)
      component *= 17;
    else if (digits > 2)
      component >>= 4 * (digits - 2);
    value = (value << 8) | component;
  }
  *rgb = value;
  return true;
}

static char sequence[PLATFORM_KEYBOARD_SEQUENCE_BUFFER_SIZE];
static atomic_uint_least64_t terminal_reply_ns = 0;

uint64_t keyboard_stream_terminal_reply_ns(void) {
  return atomic_load(&terminal_reply_ns);
}
static size_t length;
static uint64_t started;
static bool pasting;
static keyboard_text_decoder_t text_decoder;
static bool pending_escape;
static bool discarding_osc;
static bool osc_escape;
static keyboard_key_t queued_key;

void keyboard_stream_reset(void) {
  while (!parser_try_lock())
    platform_sleep_ms(1);
  deferred_head = deferred_count = 0;
  length = 0;
  pasting = false;
  memset(&text_decoder, 0, sizeof(text_decoder));
  pending_escape = discarding_osc = osc_escape = false;
  queued_key = KEY_NONE;
  atomic_store(&background_query_pending, false);
  atomic_store(&background_query_deadline_us, 0);
  parser_unlock();
}

void keyboard_stream_query_started(void) {
  atomic_store(&background_query_deadline_us, platform_get_monotonic_time_us() + 500000);
  atomic_store(&background_query_pending, true);
}

static keyboard_key_t keyboard_stream_read_unlocked(int (*read_byte)(void)) {
  if (queued_key != KEY_NONE) {
    keyboard_key_t key = queued_key;
    queued_key = KEY_NONE;
    return key;
  }
  for (unsigned i = 0; i < 64; ++i) {
    int byte = read_byte();
    if (!byte) {
      if (length == 1 && !pasting && (platform_get_monotonic_time_us() * 1000ULL) - started >= 50 * NS_PER_MS_INT) {
        if (atomic_load(&background_query_pending) &&
            platform_get_monotonic_time_us() < atomic_load(&background_query_deadline_us))
          return KEY_NONE;
        atomic_store(&background_query_pending, false);
        length = 0;
        pending_escape = false;
        return KEY_ESCAPE;
      }
      return KEY_NONE;
    }
    if (discarding_osc) {
      bool complete = byte == 7 || (osc_escape && byte == '\\');
      osc_escape = byte == 27;
      if (complete) {
        discarding_osc = osc_escape = false;
        bool escape = pending_escape;
        pending_escape = false;
        return escape ? KEY_ESCAPE : KEY_NONE;
      }
      continue;
    }
    if (!pasting && length > 2 && sequence[1] == ']' && sequence[length - 1] == 27 && byte != '\\') {
      // ESC is only part of an OSC reply when followed by the ST terminator.
      // Preserve a physical Escape inserted between reply fragments.
      pending_escape = true;
      --length;
    }
    if (!pasting && byte == 27 && length && !(length > 1 && sequence[1] == ']')) {
      // A physical Escape can precede the ESC that starts a frontend reply.
      // Keep the reply framed; its ']' and color components are never keys.
      pending_escape |= length == 1;
      length = 0;
    }
    if (!length && byte != 27) {
      if (pasting)
        return (keyboard_key_t)byte;
      keyboard_key_t text = keyboard_text_decode(&text_decoder, byte);
      if (text != KEY_NONE)
        return text;
      continue;
    }
    text_decoder.length = 0;
    if (!length)
      started = (platform_get_monotonic_time_us() * 1000ULL);
    if (byte > 255 || length == sizeof(sequence) - 1) {
      if (!pasting && length > 1 && sequence[1] == ']') {
        bool complete = byte == 7 || (sequence[length - 1] == 27 && byte == '\\');
        discarding_osc = !complete;
        osc_escape = !complete && byte == 27;
        if (complete && pending_escape) {
          length = 0;
          pending_escape = false;
          return KEY_ESCAPE;
        }
      }
      length = 0;
      return pasting ? (keyboard_key_t)27 : KEY_NONE;
    }
    sequence[length++] = (char)byte;
    sequence[length] = '\0';
    if (length == 1)
      continue;
    if (length == 2 && (byte == '[' || byte == ']'))
      continue;
    if (length >= 3 && sequence[1] == ']' && !pasting) {
      bool complete = byte == 7 || (byte == '\\' && sequence[length - 2] == 27);
      if (!complete)
        continue;
      if (!strncmp(sequence, "\033]11;rgb:", 9)) {
        uint64_t completed_ns = platform_get_monotonic_time_us() * 1000ULL;
        atomic_store(&terminal_reply_ns, completed_ns);
        uint32_t rgb;
        if (parse_background(sequence + 9, &rgb)) {
          atomic_store(&background_rgb, rgb);
          atomic_store(&background_ns, completed_ns);
        }
        atomic_store(&background_query_pending, false);
}
      length = 0;
      bool escape = pending_escape;
      pending_escape = false;
      return escape ? KEY_ESCAPE : KEY_NONE;
    }
    if (length >= 3 && ((byte >= '0' && byte <= '9') || byte == ';'))
      continue;
    keyboard_key_t key = KEY_NONE;
    if (!strcmp(sequence, "\033[200~")) {
      pasting = true;
      key = KEY_PASTE_BEGIN;
    } else if (!strcmp(sequence, "\033[201~")) {
      pasting = false;
      key = KEY_PASTE_END;
    } else if (pasting)
      key = (keyboard_key_t)27;
    else if (!strcmp(sequence, "\033[13;2u") || !strcmp(sequence, "\033[27;2;13~"))
      key = KEY_SHIFT_ENTER;
    else if (!strcmp(sequence, "\033[27;2u") || !strcmp(sequence, "\033[27;2;27~"))
      key = KEY_SHIFT_ESCAPE;
    else if (!strcmp(sequence, "\033[27u"))
      key = KEY_ESCAPE;
    else if (!strcmp(sequence, "\033[13u"))
      key = (keyboard_key_t)13;
    else if (!strcmp(sequence, "\033[9u"))
      key = (keyboard_key_t)9;
    else if (!strcmp(sequence, "\033[127u"))
      key = (keyboard_key_t)127;
    else if (!strcmp(sequence, "\033[99;5u") || !strcmp(sequence, "\033[27;5;99~"))
      key = (keyboard_key_t)3;
    else if (!strcmp(sequence, "\033[118;5u") || !strcmp(sequence, "\033[27;5;118~"))
      key = (keyboard_key_t)22;
    else if (!strcmp(sequence, "\033[A"))
      key = KEY_UP;
    else if (!strcmp(sequence, "\033[B"))
      key = KEY_DOWN;
    else if (!strcmp(sequence, "\033[C"))
      key = KEY_RIGHT;
    else if (!strcmp(sequence, "\033[D"))
      key = KEY_LEFT;
    else if (!strcmp(sequence, "\033[H") || !strcmp(sequence, "\033[1~"))
      key = KEY_HOME;
    else if (!strcmp(sequence, "\033[F") || !strcmp(sequence, "\033[4~"))
      key = KEY_END;
    else if (!strcmp(sequence, "\033[5~"))
      key = KEY_PAGEUP;
    else if (!strcmp(sequence, "\033[6~"))
      key = KEY_PAGEDOWN;
    else if (!strcmp(sequence, "\033[3~"))
      key = KEY_DELETE;
    else if (!strcmp(sequence, "\033[3;5~") || !strcmp(sequence, "\033[2~"))
      key = KEY_CTRL_DELETE;
    else if (!strcmp(sequence, "\033[24~"))
      key = KEY_F12;
    else if (sequence[1] == '[' && byte == 'u') {
      char *end;
      unsigned long cp = strtoul(sequence + 2, &end, 10);
      unsigned long modifiers = 1;
      if (*end == ';')
        modifiers = strtoul(end + 1, &end, 10);
      if (end == sequence + length - 1 && cp > 0 && cp <= 0x10ffff && utf8proc_codepoint_valid((utf8proc_int32_t)cp) &&
          !(cp >= 0xe000 && cp <= 0xf8ff) && (modifiers == 1 || modifiers == 2))
        key = (keyboard_key_t)cp;
    }
    length = 0;
    if (pending_escape) {
      pending_escape = false;
      queued_key = key;
      return KEY_ESCAPE;
    }
    return key;
  }
  return KEY_NONE;
}

bool keyboard_stream_ready(int (*read_byte)(void)) {
  if (!parser_try_lock())
    return false;
  if (!deferred_count) {
    keyboard_key_t key = keyboard_stream_read_unlocked(read_byte);
    if (key != KEY_NONE)
      deferred[(deferred_head + deferred_count++) % 1024] = key;
  }
  bool ready = deferred_count != 0;
  parser_unlock();
  return ready;
}

keyboard_key_t keyboard_stream_read(int (*read_byte)(void)) {
  if (!parser_try_lock())
    return KEY_NONE;
  keyboard_key_t key;
  if (deferred_count) {
    key = deferred[deferred_head];
    deferred_head = (deferred_head + 1) % 1024;
    --deferred_count;
  } else {
    key = keyboard_stream_read_unlocked(read_byte);
  }
  parser_unlock();
  return key;
}

bool keyboard_stream_query_background(int (*read_byte)(void), bool (*send_query)(void), uint8_t *r, uint8_t *g,
                                      uint8_t *b) {
  if (!r || !g || !b || !read_byte || !send_query)
    return false;
  uint64_t deadline = (platform_get_monotonic_time_us() * 1000ULL) + 100 * NS_PER_MS_INT;
  while (!parser_try_lock()) {
    if ((platform_get_monotonic_time_us() * 1000ULL) >= deadline)
      return false;
    platform_sleep_ms(1);
  }
  uint64_t before = atomic_load(&background_ns);
  querying_background = true;
  bool received = false;
  if (deferred_count < 1024 && send_query()) {
    keyboard_stream_query_started();
    do {
      keyboard_key_t key = keyboard_stream_read_unlocked(read_byte);
      if (key != KEY_NONE)
        deferred[(deferred_head + deferred_count++) % 1024] = key;
      if (atomic_load(&background_ns) > before) {
        uint64_t rgb = atomic_load(&background_rgb);
        *r = (uint8_t)(rgb >> 16);
        *g = (uint8_t)(rgb >> 8);
        *b = (uint8_t)rgb;
        received = true;
        break;
      }
      if (key == KEY_NONE)
        platform_sleep_ms(1);
    } while (deferred_count < 1024 && (platform_get_monotonic_time_us() * 1000ULL) < deadline);
  }
  querying_background = false;
  parser_unlock();
  return received;
}

bool keyboard_stream_background(uint8_t *r, uint8_t *g, uint8_t *b) {
  if (!atomic_load(&background_ns))
    return false;
  uint64_t rgb = atomic_load(&background_rgb);
  *r = (uint8_t)(rgb >> 16);
  *g = (uint8_t)(rgb >> 8);
  *b = (uint8_t)rgb;
  return true;
}

static bool line_edit_space(unsigned char ch) {
  return ch == ' ' || (ch >= '\t' && ch <= '\r');
}

static size_t line_edit_previous(const char *text, size_t cursor) {
  while (cursor) {
    if (((unsigned char)text[--cursor] & 0xc0) != 0x80)
      break;
  }
  return cursor;
}

static size_t line_edit_next(const char *text, size_t cursor, size_t length) {
  if (cursor < length) {
    do {
      ++cursor;
    } while (cursor < length && ((unsigned char)text[cursor] & 0xc0) == 0x80);
  }
  return cursor;
}

static bool line_edit_valid(const char *text, size_t length, size_t cursor) {
  if (memchr(text, '\0', length + 1) != text + length || ((unsigned char)text[cursor] & 0xc0) == 0x80)
    return false;
  for (size_t offset = 0; offset < length;) {
    size_t remaining = length - offset;
    utf8proc_int32_t codepoint;
    utf8proc_ssize_t width = utf8proc_iterate((const utf8proc_uint8_t *)text + offset,
                                            remaining < UTF8_MAX_BYTES ? (utf8proc_ssize_t)remaining : UTF8_MAX_BYTES,
                                            &codepoint);
    if (width <= 0)
      return false;
    offset += (size_t)width;
  }
  return true;
}

keyboard_line_edit_result_t keyboard_apply_key(keyboard_line_edit_opts_t *opts) {
  if (!opts || !opts->buffer || !opts->len || !opts->cursor || *opts->len >= opts->max_len ||
      *opts->cursor > *opts->len || opts->key == KEY_NONE)
    return LINE_EDIT_NO_INPUT;

  char *text = opts->buffer;
  size_t length = *opts->len;
  size_t cursor = *opts->cursor;
  if (!line_edit_valid(text, length, cursor))
    return LINE_EDIT_NO_INPUT;

  keyboard_key_t key = opts->key;
  if (key == '\r' || key == '\n')
    return LINE_EDIT_ACCEPTED;
  if (key == KEY_ESCAPE || key == 3 || ((key == 8 || key == 127 || key == 23) && !length))
    return LINE_EDIT_CANCELLED;

  size_t start = cursor, end = cursor;
  switch ((unsigned)key) {
  case KEY_HOME:
    cursor = 0;
    break;
  case KEY_END:
    cursor = length;
    break;
  case KEY_LEFT:
    cursor = line_edit_previous(text, cursor);
    break;
  case KEY_RIGHT:
    cursor = line_edit_next(text, cursor, length);
    break;
  case 8:
  case 127:
    start = line_edit_previous(text, cursor);
    break;
  case KEY_DELETE:
    end = line_edit_next(text, cursor, length);
    break;
  case 23:
    while (start && line_edit_space((unsigned char)text[start - 1]))
      start = line_edit_previous(text, start);
    while (start && !line_edit_space((unsigned char)text[start - 1]))
      start = line_edit_previous(text, start);
    break;
  case KEY_CTRL_DELETE:
    while (end < length && !line_edit_space((unsigned char)text[end]))
      end = line_edit_next(text, end, length);
    while (end < length && line_edit_space((unsigned char)text[end]))
      ++end;
    break;
  default:
    if (key == '\t' || (key >= KEY_SPACE && key < KEY_UP)) {
      char encoded[UTF8_BUFFER_SIZE];
      size_t bytes = keyboard_text_encode(key, encoded);
      if (bytes && bytes < opts->max_len - length) {
        memmove(text + cursor + bytes, text + cursor, length - cursor + 1);
        memcpy(text + cursor, encoded, bytes);
        cursor += bytes;
        length += bytes;
      }
    }
    break;
  }

  if (start != end) {
    memmove(text + start, text + end, length - end + 1);
    length -= end - start;
    cursor = start;
  }
  *opts->len = length;
  *opts->cursor = cursor;
  return LINE_EDIT_CONTINUE;
}
