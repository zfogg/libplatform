#include <libplatform/question.h>

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned answers_entered;
static unsigned validators_called;
static unsigned cancel_on;
static char output_buffer[32];

int platform_prompt_question(const char *prompt, char *buffer, size_t max_len, prompt_opts_t options) {
  assert(!options.echo);
  for (size_t i = 0; i < max_len; ++i)
    assert(buffer[i] == 0);
  ++answers_entered;
  if (answers_entered == 1) {
    assert(strcmp(prompt, "Passphrase") == 0);
  } else {
    char expected[64];
    snprintf(expected, sizeof(expected), "Try again (%u/3): Passphrase", answers_entered);
    assert(strcmp(prompt, expected) == 0);
  }
  snprintf(buffer, max_len, "answer %u", answers_entered);
  return answers_entered == cancel_on ? -1 : 0;
}

static platform_prompt_validation_t validate(const char *answer, void *context) {
  const unsigned accept_on = *(const unsigned *)context;
  ++validators_called;
  assert(strncmp(answer, "answer ", 7) == 0);
  if (accept_on == 0)
    return PLATFORM_PROMPT_ABORT;
  return validators_called == accept_on ? PLATFORM_PROMPT_ACCEPT : PLATFORM_PROMPT_RETRY;
}

static void test_attempts(unsigned accept_on, unsigned cancel_attempt, platform_prompt_result_t expected,
                          unsigned expected_prompts, unsigned expected_validations) {
  answers_entered = validators_called = 0;
  cancel_on = cancel_attempt;
  platform_prompt_result_t result = platform_prompt_question_with_retry(
      "Passphrase", output_buffer, sizeof(output_buffer), PROMPT_OPTS_PASSWORD, 3, validate, &accept_on);
  assert(result == expected);
  assert(answers_entered == expected_prompts);
  assert(validators_called == expected_validations);
  for (size_t i = 0; i < sizeof(output_buffer); ++i)
    assert(output_buffer[i] == 0);
}

int main(void) {
  test_attempts(1, 0, PLATFORM_PROMPT_VALIDATED, 1, 1);
  test_attempts(3, 0, PLATFORM_PROMPT_VALIDATED, 3, 3);
  test_attempts(4, 0, PLATFORM_PROMPT_ATTEMPTS_EXHAUSTED, 3, 3);
  test_attempts(3, 1, PLATFORM_PROMPT_INPUT_FAILED, 1, 0);
  test_attempts(3, 2, PLATFORM_PROMPT_INPUT_FAILED, 2, 1);
  test_attempts(0, 0, PLATFORM_PROMPT_VALIDATION_FAILED, 1, 1);
  assert(platform_prompt_question_with_retry(
      "Passphrase", output_buffer, sizeof(output_buffer), PROMPT_OPTS_PASSWORD, 0, validate, NULL)
      == PLATFORM_PROMPT_INVALID_ARGUMENT);
  return 0;
}
