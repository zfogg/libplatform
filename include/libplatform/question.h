/**
 * @file platform/question.h
 * @brief Cross-platform interactive prompting utilities
 * @ingroup platform
 * @addtogroup platform
 * @{
 *
 * Provides interactive prompting functionality across Windows, Linux, and macOS.
 * Supports text input with optional echo, yes/no questions with defaults,
 * and configurable answer placement (same line or next line).
 *
 * All prompt functions handle terminal locking to prevent log interleaving,
 * check for TTY availability, and support non-interactive mode detection.
 *
 * @author Zachary Fogg <me@zfo.gg>
 * @date December 2025
 */

#pragma once
#include <libplatform/api.h>

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Options for text prompts
 */
typedef enum {
  UI_PROMPT_INPUT,
  UI_PROMPT_PASSWORD,
  UI_PROMPT_MEDIA_INPUT,
  UI_PROMPT_CONFIRMATION,
  UI_PROMPT_SSH_PASSPHRASE,
  UI_PROMPT_GPG_PASSPHRASE,
  UI_PROMPT_TRUST_HOST,
  UI_PROMPT_UNVERIFIED_HOST,
  UI_PROMPT_DISCOVERY_KEY_CHANGE,
  UI_PROMPT_IP_DISCLOSURE,
  UI_PROMPT_CONFIG_OVERWRITE,
  UI_PROMPT_MANPAGE_OVERWRITE,
  UI_PROMPT_COMPLETION_OVERWRITE
} ui_prompt_kind_t;

typedef struct {
  unsigned timeout_seconds; /**< Zero selects the default for this prompt type. */
  bool echo;                /**< Whether to echo input (false for passwords) */
  bool same_line;           /**< If true, answer on same line after prompt; if false, answer on next line */
  char mask_char;           /**< Character to display instead of input when echo=false (0 for no mask, '*' typical) */
  ui_prompt_kind_t kind;     /**< Fixed purpose; never derived from user input. */
/**
 */
} prompt_opts_t;

typedef struct {
  bool (*pop_response)(char *response, size_t response_size);
  int (*input)(const char *prompt, char *buffer, size_t max_len, prompt_opts_t options);
  ui_prompt_kind_t (*notice_kind)(void);
  const char *(*kind_name)(ui_prompt_kind_t kind);
  void (*error)(const char *prompt);
  void (*usage)(const char *kind, const char *result);
} platform_question_callbacks_t;

PLATFORM_API void platform_question_set_callbacks(const platform_question_callbacks_t *callbacks);
PLATFORM_API const platform_question_callbacks_t *platform_question_callbacks(void);

/**
 * @brief The useful part of prompt opts is in `timeout_seconds`, `echo`, `same_line`, `mask_char`: together they describe what is pending, who owns it, and how much data is valid. Keep the object with its parent operation and use the parent cleanup path.
 * @brief Default prompt options (echo enabled, answer on next line)
 */
#define PROMPT_OPTS_DEFAULT (prompt_opts_t){.echo = true, .same_line = false, .mask_char = 0}

/**
 * @brief Prompt options for password input (no echo, asterisk masking, same line)
 */
#define PROMPT_OPTS_PASSWORD (prompt_opts_t){.echo = false, .same_line = true, .mask_char = '*'}

/**
 * @brief Prompt options for inline text input (echo enabled, same line)
 */
#define PROMPT_OPTS_INLINE (prompt_opts_t){.echo = true, .same_line = true, .mask_char = 0}

/**
 * @brief Prompt the user for text input
 * @param prompt The prompt message to display
 * @param buffer Buffer to store the entered text
 * @param max_len Maximum length of the buffer (including null terminator)
 * @param opts Prompt options (use PROMPT_OPTS_DEFAULT, PROMPT_OPTS_PASSWORD, etc.)
 * @return 0 on success, -1 on failure or user cancellation (Ctrl+C)
 *
 * Displays a prompt and reads user input. The prompt format depends on opts:
 * - same_line=true:  "prompt: " (user types on same line)
 * - same_line=false: "prompt:\n> " (user types on next line after "> ")
 *
 * When echo=false, input is hidden and optionally masked with mask_char.
 *
 * @note Acquires terminal lock during prompting to prevent log interleaving.
 * @note Returns -1 if stdin is not a TTY (unless an explicit automated answer is available).
 * @note Deadline defaults to 30 seconds for text and 60 seconds for secrets. Timeout clears the buffer.
 *
 * @ingroup platform
 */
PLATFORM_API int platform_prompt_question(const char *prompt, char *buffer, size_t max_len, prompt_opts_t opts);

/** @brief Decision returned by an input validator. */
typedef enum {
  PLATFORM_PROMPT_ACCEPT,
  PLATFORM_PROMPT_RETRY,
  PLATFORM_PROMPT_ABORT
} platform_prompt_validation_t;

typedef platform_prompt_validation_t (*platform_prompt_validator_t)(const char *input, void *context);

/** @brief Result of prompting with validation. */
typedef enum {
  PLATFORM_PROMPT_VALIDATED = 0,
  PLATFORM_PROMPT_INPUT_FAILED = -1,
  PLATFORM_PROMPT_ATTEMPTS_EXHAUSTED = -2,
  PLATFORM_PROMPT_VALIDATION_FAILED = -3,
  PLATFORM_PROMPT_INVALID_ARGUMENT = -4
} platform_prompt_result_t;

/**
 * @brief Read and validate up to max_attempts answers on a native terminal.
 * @param prompt The original question.
 * @param buffer Scratch space for one answer, cleared after each attempt.
 * @param max_len Buffer size, including the terminating null.
 * @param opts Input options, including masking and the timeout per attempt.
 * @param max_attempts Total number of answers allowed, including the first.
 * @param validate Callback that may accept, request another answer, or abort.
 *                 Its input is valid only for the duration of the call.
 * @param context Caller state passed through to validate.
 * @return Validation, input failure (including cancellation), or exhaustion.
 */
PLATFORM_API platform_prompt_result_t platform_prompt_question_with_retry(const char *prompt, char *buffer, size_t max_len,
                                                             prompt_opts_t opts, unsigned max_attempts,
                                                             platform_prompt_validator_t validate, void *context);

/**
 * @brief Prompt the user for a yes/no answer
 * @param prompt The question to ask (without the yes/no suffix)
 * @param default_yes If true, default is Yes (Y/n); if false, default is No (y/N)
 * @return true if user answered yes, false if user answered no or on error
 *
 * Displays a yes/no prompt with the default shown in uppercase:
 * - default_yes=true:  "prompt (Y/n)? "
 * - default_yes=false: "prompt (y/N)? "
 *
 * Accepts: "yes", "y", "Y" for yes; "no", "n", "N" for no.
 * Empty input (just Enter) returns the default value.
 *
 * @note Acquires terminal lock during prompting to prevent log interleaving.
 * @note Returns false if stdin is not a TTY (non-interactive mode).
 *
 * @ingroup platform
 */
PLATFORM_API bool platform_prompt_yes_no(const char *prompt, bool default_yes);
PLATFORM_API bool platform_prompt_yes_no_timeout(const char *prompt, bool default_yes, unsigned timeout_seconds);

/**
 * @brief Check if interactive prompting is available
 * @return true if stdin is a TTY and interactive prompting is possible
 *
 * Use this to check before calling prompt functions in contexts where
 * non-interactive operation is acceptable (e.g., scripted usage).
 *
 * @ingroup platform
 */
PLATFORM_API bool platform_is_interactive(void);

#ifdef __cplusplus
}
#endif

/** @} */
