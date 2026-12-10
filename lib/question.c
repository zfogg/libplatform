#include <libplatform/question.h>
#include <stdio.h>
#include <string.h>

static platform_question_callbacks_t g_callbacks;

void platform_question_set_callbacks(const platform_question_callbacks_t *callbacks) {
  if (callbacks)
    g_callbacks = *callbacks;
  else
    memset(&g_callbacks, 0, sizeof(g_callbacks));
}

const platform_question_callbacks_t *platform_question_callbacks(void) {
  return &g_callbacks;
}

#ifndef __EMSCRIPTEN__
platform_prompt_result_t platform_prompt_question_with_retry(const char *prompt, char *buffer, size_t max_len,
                                                             prompt_opts_t opts, unsigned max_attempts,
                                                             platform_prompt_validator_t validate, void *context) {
  if (!prompt || !buffer || max_len < 2 || !max_attempts || !validate)
    return PLATFORM_PROMPT_INVALID_ARGUMENT;

  const char *question = prompt;
  char retry_prompt[512];
  for (unsigned remaining = max_attempts; remaining > 0; --remaining) {
    int input_status = platform_prompt_question(question, buffer, max_len, opts);
    platform_prompt_validation_t decision = PLATFORM_PROMPT_ABORT;
    if (input_status == 0)
      decision = validate(buffer, context);

    // Clear even a partial answer left by a canceled or failed prompt.
    volatile unsigned char *answer = (volatile unsigned char *)buffer;
    for (size_t i = 0; i < max_len; ++i)
      answer[i] = 0;

    if (input_status != 0)
      return PLATFORM_PROMPT_INPUT_FAILED;
    if (decision == PLATFORM_PROMPT_ACCEPT)
      return PLATFORM_PROMPT_VALIDATED;
    if (decision != PLATFORM_PROMPT_RETRY)
      return PLATFORM_PROMPT_VALIDATION_FAILED;
    if (remaining > 1) {
      snprintf(retry_prompt, sizeof(retry_prompt), "Try again (%u/%u): %s",
               max_attempts - remaining + 2, max_attempts, prompt);
      question = retry_prompt;
    }
  }
  return PLATFORM_PROMPT_ATTEMPTS_EXHAUSTED;
}
#endif
