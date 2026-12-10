#include <libplatform/filesystem.h>
#include <libplatform/named.h>
#include <stdint.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

static int test_private_files(void) {
  char root[PLATFORM_MAX_PATH_LENGTH], directory[PLATFORM_MAX_PATH_LENGTH];
  char source[PLATFORM_MAX_PATH_LENGTH], destination[PLATFORM_MAX_PATH_LENGTH];
  char resolved[PLATFORM_MAX_PATH_LENGTH];
  if (platform_mkdtemp(root, sizeof(root), "private-files") != 0)
    return 6;
  int result = 7;
  const int dir_length = snprintf(directory, sizeof(directory), "%s/private", root);
  const int src_length = snprintf(source, sizeof(source), "%s/source", root);
  const int dest_length = snprintf(destination, sizeof(destination), "%s/destination", root);
  if (dir_length < 0 || (size_t)dir_length >= sizeof(directory) ||
      src_length < 0 || (size_t)src_length >= sizeof(source) ||
      dest_length < 0 || (size_t)dest_length >= sizeof(destination))
    goto cleanup;
  if (platform_mkdir_private(directory) != 0 || platform_mkdir_private(directory) == 0 ||
      platform_resolve_file_parent(source, resolved, sizeof(resolved)) != 0)
    goto cleanup;
  FILE *file = fopen(source, "wb");
  if (!file)
    goto cleanup;
  const int written = fputs("replacement", file);
  if (fclose(file) != 0 || written == EOF)
    goto cleanup;
  file = fopen(destination, "wb");
  if (!file || fclose(file) != 0)
    goto cleanup;
#ifndef _WIN32
  if (platform_chmod(source, 0644) != 0)
    goto cleanup;
  file = platform_fopen_private_read(source);
  if (file) {
    fclose(file);
    goto cleanup;
  }
  if (platform_chmod(source, 0600) != 0)
    goto cleanup;
#endif
  if (!platform_is_regular_file_nofollow(resolved) ||
      platform_is_regular_file_nofollow(directory) ||
      platform_replace_file(source, destination) != 0 ||
      platform_is_regular_file_nofollow(source) ||
      platform_sync_parent_directory(destination) != 0)
    goto cleanup;
  file = platform_fopen_private_read(destination);
  if (!file)
    goto cleanup;
  char contents[12] = {0};
  const size_t read = fread(contents, 1, sizeof(contents) - 1, file);
  if (fclose(file) == 0 && read == sizeof(contents) - 1 && strcmp(contents, "replacement") == 0)
    result = 0;
cleanup:
  platform_rmdir_recursive(root);
  return result;
}

int main(void) {
  int missing = 0, present = 0;
  if (named_init() != 0)
    return 1;
  named_unregister((uintptr_t)&missing);
  if (!named_register_fmt((uintptr_t)&present, "fixture", "%p", __FILE__,
                          __LINE__, __func__, "present") ||
      !named_get((uintptr_t)&present))
    return 2;
  named_unregister((uintptr_t)&present);
#ifdef _WIN32
  char expected[MAX_PATH + 1], actual[32767], tiny[1];
  DWORD length = GetTempPathA(sizeof(expected), expected);
  if (!length || length >= sizeof(expected))
    return 3;
  if (!platform_get_temp_dir(actual, sizeof(actual)) ||
      strcmp(actual, expected))
    return 4;
  if (platform_get_temp_dir(tiny, sizeof(tiny)) ||
      platform_get_temp_dir(NULL, 1) || platform_get_temp_dir(actual, 0))
    return 5;
#endif
  return test_private_files();
}
