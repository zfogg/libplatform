/**
 * @file platform/macos/filesystem.m
 * @brief macOS application directory discovery (XDG + native Application Support)
 * @ingroup platform
 */

#import <Foundation/Foundation.h>
#include <libplatform/filesystem.h>
#include <libplatform/system.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *macos_join_dir(const char *base, const char *subdir, const char *app_name) {
  if (!base || base[0] == '\0' || !app_name || app_name[0] == '\0') {
    return NULL;
  }

  size_t base_len = strlen(base);
  while (base_len > 1 && base[base_len - 1] == '/') {
    base_len--;
  }

  size_t subdir_len = (subdir && subdir[0] != '\0') ? strlen(subdir) : 0;
  size_t app_len = strlen(app_name);
  size_t total = base_len + (subdir_len ? 1 + subdir_len : 0) + 1 + app_len + 2;
  char *result = malloc(total);
  if (!result) {
    return NULL;
  }

  if (subdir_len > 0) {
    snprintf(result, total, "%.*s/%s/%s/", (int)base_len, base, subdir, app_name);
  } else {
    snprintf(result, total, "%.*s/%s/", (int)base_len, base, app_name);
  }
  return result;
}

static char *macos_app_support_dir(NSSearchPathDomainMask domain, const char *app_name) {
  @autoreleasepool {
    NSArray<NSString *> *paths = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, domain, YES);
    if (!paths || paths.count == 0) {
      return NULL;
    }
    const char *base = [paths[0] fileSystemRepresentation];
    if (!base || base[0] == '\0') {
      return NULL;
    }
    return macos_join_dir(base, NULL, app_name);
  }
}

char *platform_get_config_dir(const char *app_name) {
  const char *dir_name = (app_name && app_name[0] != '\0')
                             ? app_name
                             : platform_application_config()->config_directory;

  const char *xdg_config_home = platform_getenv("XDG_CONFIG_HOME");
  if (xdg_config_home && xdg_config_home[0] != '\0') {
    return macos_join_dir(xdg_config_home, NULL, dir_name);
  }

  char *app_support = macos_app_support_dir(NSUserDomainMask, dir_name);
  if (app_support) {
    return app_support;
  }

  const char *home = platform_getenv("HOME");
  if (home && home[0] != '\0') {
    return macos_join_dir(home, ".config", dir_name);
  }

  return NULL;
}

char *platform_get_data_dir(const char *app_name) {
  const char *dir_name = (app_name && app_name[0] != '\0')
                             ? app_name
                             : platform_application_config()->data_directory;

  const char *xdg_data_home = platform_getenv("XDG_DATA_HOME");
  if (xdg_data_home && xdg_data_home[0] != '\0') {
    return macos_join_dir(xdg_data_home, NULL, dir_name);
  }

  char *app_support = macos_app_support_dir(NSUserDomainMask, dir_name);
  if (app_support) {
    return app_support;
  }

  const char *home = platform_getenv("HOME");
  if (home && home[0] != '\0') {
    return macos_join_dir(home, ".local/share", dir_name);
  }

  return NULL;
}

int platform_get_data_dir_candidates(const char *install_prefix, platform_directory_list_t *list_out) {
  if (!list_out) {
    return -1;
  }

  list_out->candidates = NULL;
  list_out->count = 0;

  const char *dir_name = platform_application_config()->data_directory;
  const bool add_default_local = !install_prefix || strcmp(install_prefix, "/usr/local") != 0;
  const size_t max_candidates = 4;
  list_out->candidates = calloc(max_candidates, sizeof(*list_out->candidates));
  if (!list_out->candidates) {
    return -1;
  }

  size_t idx = 0;

  char *user_support = macos_app_support_dir(NSUserDomainMask, dir_name);
  if (user_support) {
    list_out->candidates[idx].path = user_support;
    list_out->candidates[idx].mode = DIR_PERM_PRIVATE;
    idx++;
  }

  char *local_support = macos_app_support_dir(NSLocalDomainMask, dir_name);
  if (!local_support) {
    local_support = macos_join_dir("/Library/Application Support", NULL, dir_name);
  }
  if (local_support) {
    list_out->candidates[idx].path = local_support;
    list_out->candidates[idx].mode = 0755;
    idx++;
  }

  if (install_prefix && install_prefix[0] != '\0') {
    char *prefix_var = macos_join_dir(install_prefix, "var", dir_name);
    if (!prefix_var) {
      list_out->count = idx;
      platform_directory_list_destroy(list_out);
      return -1;
    }
    list_out->candidates[idx].path = prefix_var;
    list_out->candidates[idx].mode = 0755;
    idx++;
  }

  if (add_default_local) {
    char *local_var = macos_join_dir("/usr/local", "var", dir_name);
    if (!local_var) {
      list_out->count = idx;
      platform_directory_list_destroy(list_out);
      return -1;
    }
    list_out->candidates[idx].path = local_var;
    list_out->candidates[idx].mode = 0755;
    idx++;
  }

  list_out->count = idx;
  return 0;
}
