#include <catch2/catch_test_macros.hpp>
#include <libplatform/question.h>
#include <cstdio>
#include <cstring>

extern "C" int test_backtrace(void);
#ifndef __EMSCRIPTEN__
static unsigned entered, validated, cancel_on;
static unsigned limit;

extern "C" int platform_prompt_question(const char *prompt, char *buffer, size_t size, prompt_opts_t opts) {
  REQUIRE_FALSE(opts.echo);
  for (size_t i = 0; i < size; ++i) REQUIRE(buffer[i] == 0);
  ++entered;
  if (entered == 1) REQUIRE(std::strcmp(prompt, "Passphrase") == 0);
  else {
    char expected[64];
    std::snprintf(expected, sizeof(expected), "Try again (%u/%u): Passphrase", entered, limit);
    REQUIRE(std::strcmp(prompt, expected) == 0);
  }
  std::snprintf(buffer, size, "answer %u", entered);
  return entered == cancel_on ? -1 : 0;
}
static platform_prompt_validation_t validate(const char *answer, void *context) {
  REQUIRE(std::strncmp(answer, "answer ", 7) == 0);
  ++validated;
  unsigned accept_on = *static_cast<unsigned *>(context);
  return accept_on == 0 ? PLATFORM_PROMPT_ABORT : validated == accept_on ? PLATFORM_PROMPT_ACCEPT : PLATFORM_PROMPT_RETRY;
}
#endif
TEST_CASE("backtrace") { REQUIRE(test_backtrace() == 0); }
#ifndef __EMSCRIPTEN__
TEST_CASE("question retry clears answers and respects limits") {
  struct Scenario { unsigned accept, cancel, attempts, prompts, validations; platform_prompt_result_t result; };
  const Scenario cases[] = {
    {1, 0, 3, 1, 1, PLATFORM_PROMPT_VALIDATED},
    {3, 0, 3, 3, 3, PLATFORM_PROMPT_VALIDATED},
    {4, 0, 3, 3, 3, PLATFORM_PROMPT_ATTEMPTS_EXHAUSTED},
    {2, 0, 1, 1, 1, PLATFORM_PROMPT_ATTEMPTS_EXHAUSTED},
    {3, 1, 3, 1, 0, PLATFORM_PROMPT_INPUT_FAILED},
    {3, 2, 3, 2, 1, PLATFORM_PROMPT_INPUT_FAILED},
    {0, 0, 3, 1, 1, PLATFORM_PROMPT_VALIDATION_FAILED}
  };
  for (const auto &scenario : cases) {
    entered = validated = 0; cancel_on = scenario.cancel; limit = scenario.attempts;
    char buffer[32] = {};
    prompt_opts_t opts = {}; opts.echo = false;
    unsigned accept = scenario.accept;
    REQUIRE(platform_prompt_question_with_retry("Passphrase", buffer, sizeof(buffer), opts, limit, validate, &accept) == scenario.result);
    REQUIRE(entered == scenario.prompts);
    REQUIRE(validated == scenario.validations);
    for (char byte : buffer) REQUIRE(byte == 0);
  }
  char buffer[32] = {}; prompt_opts_t opts = {};
  REQUIRE(platform_prompt_question_with_retry("Passphrase", buffer, sizeof(buffer), opts, 0, validate, nullptr) == PLATFORM_PROMPT_INVALID_ARGUMENT);
}

#endif
