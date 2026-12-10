#include <libplatform/filesystem.h>
#include <libplatform/system.h>
#include <windows.h>

#include <stdio.h>
#include <string.h>

#define REQUIRE(condition)                                                                                             \
  do {                                                                                                                 \
    if (!(condition)) {                                                                                                \
      fprintf(stderr, "Line %d: %s\n", __LINE__, #condition);                                                           \
      return 1;                                                                                                        \
    }                                                                                                                  \
  } while (0)

static bool cancel_at_deadline(void *data) {
  return GetTickCount64() >= *(const ULONGLONG *)data;
}

int main(int argc, char **argv) {
  if (argc > 1 && strcmp(argv[1], "echo") == 0) {
    REQUIRE(argc == 6);
    printf("%s|%s|%s|%s", argv[2], argv[3], argv[4], argv[5]);
    return 7;
  }
  if (argc > 1 && strcmp(argv[1], "wait") == 0) {
    Sleep(30000);
    return 0;
  }

  char path[PLATFORM_MAX_PATH_LENGTH];
  REQUIRE(platform_get_executable_path(path, sizeof(path)));
  const char *echo[] = {"display-name", "echo", "two words", "", "quote\"and\\", "shell&metachar", NULL};
  char output[128];
  REQUIRE(platform_execute_subprocess(path, echo, output, sizeof(output), NULL, NULL) == 7);
  REQUIRE(strcmp(output, "two words||quote\"and\\|shell&metachar") == 0);

  char short_output[5];
  REQUIRE(platform_execute_subprocess(path, echo, short_output, sizeof(short_output), NULL, NULL) == -1);
  REQUIRE(strcmp(short_output, "two ") == 0);

  const char *wait[] = {"display-name", "wait", NULL};
  const ULONGLONG start = GetTickCount64();
  ULONGLONG deadline = start + 300;
  REQUIRE(platform_execute_subprocess(path, wait, NULL, 0, cancel_at_deadline, &deadline) == -1);
  REQUIRE(GetTickCount64() - start < 5000);
  return 0;
}
