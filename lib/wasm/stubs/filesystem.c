/**
 * @file platform/wasm/stubs/filesystem.c
 * @brief Filesystem directory discovery stubs for WASM/Emscripten
 * @ingroup platform
 */

#include <libplatform/filesystem.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *platform_get_config_dir(const char *app_name) {
  const char *dir_name = (app_name && app_name[0] != '\0')
                             ? app_name
                             : platform_application_config()->config_directory;
  size_t len = strlen("/config/") + strlen(dir_name) + 2;
  char *dir = malloc(len);
  if (!dir) {
    return NULL;
  }
  snprintf(dir, len, "/config/%s/", dir_name);
  return dir;
}

char *platform_get_data_dir(const char *app_name) {
  (void)app_name;
  return NULL; // No persistent data directory in WASM
}

int platform_get_data_dir_candidates(const char *install_prefix, platform_directory_list_t *list_out) {
  (void)install_prefix;
  if (!list_out) {
    errno = EINVAL;
    return -1;
  }
  list_out->candidates = NULL;
  list_out->count = 0;
  return 0;
}
