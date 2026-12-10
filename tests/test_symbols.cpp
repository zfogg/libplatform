#include <catch2/catch_test_macros.hpp>
#include <string>
#include <libplatform/symbols.h>
TEST_CASE("symbol API supports configured and explicit modules") {
  const char *libraries[] = {"libexample", nullptr};
  char old_path[256], new_path[256];
  bool old_external = false, new_external = false;
  symbol_cache_set_project_modules("example", libraries);
  REQUIRE(symbol_format_source_path("example", "src/main.c", old_path, sizeof(old_path), &old_external, nullptr) == 0);
  REQUIRE(symbol_format_source_path_with_modules("example", "example", libraries, "src/main.c", new_path, sizeof(new_path), &new_external, nullptr) == 0);
  REQUIRE(std::string(old_path) == new_path);
  REQUIRE(old_external == new_external);
  REQUIRE(symbol_cache_init("example", libraries) == 0);
  symbol_cache_destroy();
  REQUIRE(symbol_cache_init_default() == 0);
  symbol_cache_destroy();
  symbol_cache_set_project_modules(nullptr, nullptr);
}
