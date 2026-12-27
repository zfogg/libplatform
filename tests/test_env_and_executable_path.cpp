#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <libplatform/filesystem.h>
#include <libplatform/system.h>
#include <libplatform/terminal.h>
#include <string>
#include <vector>

namespace {

struct ScopedEnvVar {
  std::string name;
  bool had_previous = false;
  std::string previous;

  ScopedEnvVar(const char *env_name, const char *value) : name(env_name) {
    if (const char *existing = platform_getenv(env_name)) {
      had_previous = true;
      previous = existing;
    }
    if (value) {
      REQUIRE(platform_setenv(env_name, value) == 0);
    } else {
      (void)platform_unsetenv(env_name);
    }
  }

  ~ScopedEnvVar() {
    if (had_previous) {
      (void)platform_setenv(name.c_str(), previous.c_str());
    } else {
      (void)platform_unsetenv(name.c_str());
    }
  }
};

} // namespace

TEST_CASE("platform_getenv preserves independent pointers across consecutive lookups") {
  REQUIRE(platform_getenv(nullptr) == nullptr);
  REQUIRE(platform_getenv("") == nullptr);

  ScopedEnvVar unset_guard("LIBPLATFORM_TEST_UNSET_VAR", nullptr);
  REQUIRE(platform_getenv("LIBPLATFORM_TEST_UNSET_VAR") == nullptr);

  ScopedEnvVar term_guard("LIBPLATFORM_TEST_TERM", "xterm-256color");
  ScopedEnvVar colorterm_guard("LIBPLATFORM_TEST_COLORTERM", "truecolor");
  ScopedEnvVar cols_guard("LIBPLATFORM_TEST_COLUMNS", "132");
  ScopedEnvVar lines_guard("LIBPLATFORM_TEST_LINES", "43");

  const char *term = platform_getenv("LIBPLATFORM_TEST_TERM");
  const char *colorterm = platform_getenv("LIBPLATFORM_TEST_COLORTERM");
  const char *cols = platform_getenv("LIBPLATFORM_TEST_COLUMNS");
  const char *lines = platform_getenv("LIBPLATFORM_TEST_LINES");

  REQUIRE(term != nullptr);
  REQUIRE(colorterm != nullptr);
  REQUIRE(cols != nullptr);
  REQUIRE(lines != nullptr);

  REQUIRE(term != colorterm);
  REQUIRE(cols != lines);

  REQUIRE(std::string(term) == "xterm-256color");
  REQUIRE(std::string(colorterm) == "truecolor");
  REQUIRE(std::string(cols) == "132");
  REQUIRE(std::string(lines) == "43");
}

TEST_CASE("detect_terminal_capabilities preserves both TERM and COLORTERM") {
  ScopedEnvVar term_guard("TERM", "xterm-256color");
  ScopedEnvVar colorterm_guard("COLORTERM", "truecolor");

  terminal_capabilities_t caps = detect_terminal_capabilities(nullptr);
  REQUIRE(std::string(caps.term_type) == "xterm-256color");
  REQUIRE(std::string(caps.colorterm) == "truecolor");
}

TEST_CASE("platform_get_executable_path handles valid, exact-fit, and undersized buffers") {
  char small_buf[16];
  REQUIRE_FALSE(platform_get_executable_path(nullptr, sizeof(small_buf)));
  REQUIRE_FALSE(platform_get_executable_path(small_buf, 0));
  REQUIRE_FALSE(platform_get_executable_path(small_buf, 1));

  char full_path[PLATFORM_MAX_PATH_LENGTH];
  std::memset(full_path, 0x5A, sizeof(full_path));
  REQUIRE(platform_get_executable_path(full_path, sizeof(full_path)));
  const size_t full_len = std::strlen(full_path);
  REQUIRE(full_len > 0);
  REQUIRE(platform_is_regular_file(full_path) == 1);

  // Exact-fit buffer (path length + NUL) must succeed without writing past path_size.
  std::vector<char> exact_buf(full_len + 2, 0x5A);
  REQUIRE(platform_get_executable_path(exact_buf.data(), full_len + 1));
  REQUIRE(std::string(exact_buf.data()) == full_path);
  REQUIRE(exact_buf[full_len] == '\0');
  REQUIRE(exact_buf[full_len + 1] == 0x5A);

  // Undersized buffer (missing space for NUL) must fail without out-of-bounds writes.
  std::vector<char> short_buf(full_len + 1, 0x5A);
  REQUIRE_FALSE(platform_get_executable_path(short_buf.data(), full_len));
  REQUIRE(short_buf[full_len] == 0x5A);

  // Tiny buffer (2 bytes) must fail.
  char tiny_buf[3] = {0x5A, 0x5A, 0x5A};
  REQUIRE_FALSE(platform_get_executable_path(tiny_buf, 2));
  REQUIRE(tiny_buf[2] == 0x5A);
}
