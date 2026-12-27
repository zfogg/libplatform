#include <catch2/catch_test_macros.hpp>
#include <cstdio>
#include <cstring>
#include <libplatform/filesystem.h>
#include <libplatform/symbols.h>
#include <libplatform/system.h>
#include <string>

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

TEST_CASE("symbol_module_is_project matches versioned shared library SONAMEs") {
  const char *libraries[] = {"libexample", nullptr};
  REQUIRE(symbol_module_is_project("libexample.so", "example", libraries));
  REQUIRE(symbol_module_is_project("libexample.so.1", "example", libraries));
  REQUIRE(symbol_module_is_project("/usr/lib/libexample.so.0.17.49", "example", libraries));
  REQUIRE(symbol_module_is_project("libexample.dylib", "example", libraries));
  REQUIRE(symbol_module_is_project("libexample.0.dylib", "example", libraries));
  REQUIRE(symbol_module_is_project("/usr/local/lib/libexample.1.2.3.dylib", "example", libraries));
  REQUIRE_FALSE(symbol_module_is_project("libexample.so.", "example", libraries));
  REQUIRE_FALSE(symbol_module_is_project("libexample.foo.dylib", "example", libraries));
  REQUIRE_FALSE(symbol_module_is_project("libother.so.1", "example", libraries));
}

#ifndef _WIN32
TEST_CASE("symbol_cache_resolve_batch falls back to addr2line using executable path") {
  struct SavedEnv {
    const char *name;
    bool present = false;
    std::string value;
    explicit SavedEnv(const char *env_name) : name(env_name) {
      if (const char *val = platform_getenv(env_name)) {
        present = true;
        value = val;
      }
    }
    void restore() const {
      if (present) {
        (void)platform_setenv(name, value.c_str());
      } else {
        (void)platform_unsetenv(name);
      }
    }
  };

  SavedEnv old_path("PATH");
  SavedEnv old_llvm("LLVM_SYMBOLIZER_PATH");
  SavedEnv old_addr2line("ADDR2LINE_PATH");

  char temp_dir[PLATFORM_MAX_PATH_LENGTH] = {0};
  REQUIRE(platform_mkdtemp(temp_dir, sizeof(temp_dir), "libplatform-symbols") == 0);

  struct Cleanup {
    const char *dir;
    SavedEnv path, llvm, addr2line;
    ~Cleanup() {
      symbol_cache_destroy();
      path.restore();
      llvm.restore();
      addr2line.restore();
      if (dir && dir[0]) {
        (void)platform_rmdir_recursive(dir);
      }
    }
  } cleanup{temp_dir, old_path, old_llvm, old_addr2line};

  const std::string script_path = std::string(temp_dir) + "/addr2line";
  FILE *fp = platform_fopen("addr2line-fixture", script_path.c_str(), "w");
  REQUIRE(fp != nullptr);
  const char *program =
      "#!/bin/sh\n"
      "for arg do\n"
      "  case \"$arg\" in\n"
      "    0x1111) printf 'resolved_fn\\n/tmp/project/source.c:42\\n';;\n"
      "  esac\n"
      "done\n";
  REQUIRE(std::fwrite(program, 1, std::strlen(program), fp) == std::strlen(program));
  REQUIRE(std::fclose(fp) == 0);
  REQUIRE(platform_chmod(script_path.c_str(), 0700) == 0);

  REQUIRE(platform_setenv("PATH", temp_dir) == 0);
  REQUIRE(platform_setenv("LLVM_SYMBOLIZER_PATH", "/missing/llvm-symbolizer") == 0);
  REQUIRE(platform_setenv("ADDR2LINE_PATH", script_path.c_str()) == 0);

  REQUIRE(symbol_cache_init_default() == 0);
  void *addresses[] = {reinterpret_cast<void *>(0x1111)};
  char **symbols = symbol_cache_resolve_batch(addresses, 1, nullptr);
  REQUIRE(symbols != nullptr);
  REQUIRE(symbols[0] != nullptr);
  REQUIRE(std::strstr(symbols[0], "source.c:42") != nullptr);
  REQUIRE(std::strstr(symbols[0], "resolved_fn()") != nullptr);
  symbol_cache_free_symbols(symbols);

  // Destroying the symbol cache must also reset cached symbolizer tool discovery
  // so subsequent runs in the same process pick up updated PATH / ADDR2LINE_PATH.
  symbol_cache_destroy();
  const std::string second_script = std::string(temp_dir) + "/addr2line_second";
  FILE *fp2 = platform_fopen("addr2line-fixture-2", second_script.c_str(), "w");
  REQUIRE(fp2 != nullptr);
  const char *program2 =
      "#!/bin/sh\n"
      "for arg do\n"
      "  case \"$arg\" in\n"
      "    0x2222) printf 'reinitialized_fn\\n/tmp/project/second.c:99\\n';;\n"
      "  esac\n"
      "done\n";
  REQUIRE(std::fwrite(program2, 1, std::strlen(program2), fp2) == std::strlen(program2));
  REQUIRE(std::fclose(fp2) == 0);
  REQUIRE(platform_chmod(second_script.c_str(), 0700) == 0);
  REQUIRE(platform_setenv("ADDR2LINE_PATH", second_script.c_str()) == 0);

  REQUIRE(symbol_cache_init_default() == 0);
  void *second_addresses[] = {reinterpret_cast<void *>(0x2222)};
  char **second_symbols = symbol_cache_resolve_batch(second_addresses, 1, nullptr);
  REQUIRE(second_symbols != nullptr);
  REQUIRE(second_symbols[0] != nullptr);
  REQUIRE(std::strstr(second_symbols[0], "second.c:99") != nullptr);
  REQUIRE(std::strstr(second_symbols[0], "reinitialized_fn()") != nullptr);
  symbol_cache_free_symbols(second_symbols);
}
#endif
