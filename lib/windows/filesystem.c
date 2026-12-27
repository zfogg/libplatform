/**
 * @file windows/filesystem.c
 * @brief Windows implementation of filesystem utilities
 */

#ifdef _WIN32

/* Storage capacities in elements; text buffers include the terminating NUL. */
#define PLATFORM_WINDOWS_FILESYSTEM_TMP_BUFFER_SIZE 512
#define PLATFORM_WINDOWS_FILESYSTEM_UNIQUE_BUFFER_SIZE 32
#define PLATFORM_WINDOWS_FILESYSTEM_BIN_WITH_SUFFIX_BUFFER_SIZE 512

#include <libplatform/filesystem.h>
#include "util/string.h"
#include <libplatform/system.h>
#include <windows.h>
#include <shlobj.h>
#include <sddl.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <io.h>
#include <fcntl.h>
#include <share.h>
#include <sys/stat.h>
#include <direct.h>
#include <errno.h>
#include <stdlib.h>
#include <limits.h>

static bool wide_path(const char *path, wchar_t wide[PLATFORM_MAX_PATH_LENGTH]) {
  return path && *path &&
         MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, PLATFORM_MAX_PATH_LENGTH) != 0;
}

int platform_mkdir_private(const char *path) {
  wchar_t wide[PLATFORM_MAX_PATH_LENGTH];
  PSECURITY_DESCRIPTOR descriptor = NULL;
  if (!wide_path(path, wide) ||
      !ConvertStringSecurityDescriptorToSecurityDescriptorW(
          L"D:P(A;OICI;FA;;;OW)(A;OICI;FA;;;SY)", SDDL_REVISION_1, &descriptor, NULL))
    return -1;
  SECURITY_ATTRIBUTES attributes = {sizeof(attributes), descriptor, FALSE};
  const BOOL created = CreateDirectoryW(wide, &attributes);
  LocalFree(descriptor);
  return created ? 0 : -1;
}

int platform_replace_file(const char *source, const char *destination) {
  wchar_t from[PLATFORM_MAX_PATH_LENGTH], to[PLATFORM_MAX_PATH_LENGTH];
  if (!wide_path(source, from) || !wide_path(destination, to))
    return -1;
  return MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) ? 0 : -1;
}

int platform_resolve_file_parent(const char *path, char *resolved, size_t capacity) {
  wchar_t input[PLATFORM_MAX_PATH_LENGTH], output[PLATFORM_MAX_PATH_LENGTH], *name;
  if (!resolved || !capacity || capacity > INT_MAX || !wide_path(path, input))
    return -1;
  const DWORD length = GetFullPathNameW(input, PLATFORM_MAX_PATH_LENGTH, output, &name);
  if (!length || length >= PLATFORM_MAX_PATH_LENGTH || !name || !*name)
    return -1;
  return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, output, -1, resolved,
                             (int)capacity, NULL, NULL) ? 0 : -1;
}

bool platform_is_regular_file_nofollow(const char *path) {
  wchar_t wide[PLATFORM_MAX_PATH_LENGTH];
  if (!wide_path(path, wide))
    return false;
  const DWORD attrs = GetFileAttributesW(wide);
  return attrs != INVALID_FILE_ATTRIBUTES &&
         !(attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE));
}

int platform_sync_directory(const char *path) {
  return path && *path ? 0 : -1;
}

int platform_sync_parent_directory(const char *path) {
  return platform_sync_directory(path);
}

FILE *platform_fopen_private_read(const char *path) {
  wchar_t wide[PLATFORM_MAX_PATH_LENGTH];
  if (!wide_path(path, wide))
    return NULL;
  FILE *stream = _wfsopen(wide, L"rb", _SH_DENYNO);
  if (!stream)
    return NULL;
  struct _stat64 info;
  if (_fstat64(_fileno(stream), &info) != 0 || (info.st_mode & _S_IFMT) != _S_IFREG) {
    fclose(stream);
    return NULL;
  }
  return stream;
}

// ============================================================================
// Basic File Checks
// ============================================================================

bool file_is_readable(const char *path) {
  if (!path) {
    return false;
  }

  DWORD attrs = GetFileAttributesA(path);
  if (attrs == INVALID_FILE_ATTRIBUTES) {
    return false;
  }

  HANDLE hFile = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL, NULL);

  if (hFile == INVALID_HANDLE_VALUE) {
    return false;
  }

  CloseHandle(hFile);
  return true;
}

bool file_is_writable(const char *path) {
  if (!path) {
    return false;
  }

  DWORD attrs = GetFileAttributesA(path);
  if (attrs == INVALID_FILE_ATTRIBUTES) {
    return true; // Optimistically assume writable if doesn't exist yet
  }

  if (attrs & FILE_ATTRIBUTE_READONLY) {
    return false;
  }

  HANDLE hFile = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL, NULL);

  if (hFile == INVALID_HANDLE_VALUE) {
    return false;
  }

  CloseHandle(hFile);
  return true;
}

// ============================================================================
// Directory Management
// ============================================================================

int platform_mkdir(const char *path, int mode) {
  (void)mode; // Windows doesn't use Unix-style permissions

  if (!path) {
    return -1;
  }

  if (CreateDirectoryA(path, NULL)) {
    return 0;
  }

  DWORD error = GetLastError();
  if (error == ERROR_ALREADY_EXISTS) {
    // Verify it's actually a directory
    DWORD attrs = GetFileAttributesA(path);
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
      return 0;
    }
    return -1;
  }

  return -1;
}

int platform_mkdir_recursive(const char *path, int mode) {
  (void)mode; // Windows ignores POSIX permission modes
  if (!path || path[0] == '\0') {
    return -1;
  }

  char tmp[PLATFORM_WINDOWS_FILESYSTEM_TMP_BUFFER_SIZE];
  size_t len = strlen(path);
  if (len >= sizeof(tmp)) {
    return -1;
  }

  (void)platform_strncpy(tmp, sizeof(tmp), path, sizeof(tmp) - 1);
  tmp[sizeof(tmp) - 1] = '\0';

  // Create each directory in the path
  for (char *p = tmp + 1; *p; p++) {
    if (*p == '/' || *p == '\\') {
      char orig = *p;
      *p = '\0';

      // Skip empty components and drive letters (e.g., "C:")
      if (tmp[0] != '\0' && strcmp(tmp, ".") != 0 && !(strlen(tmp) == 2 && tmp[1] == ':')) {
        DWORD attrs = GetFileAttributesA(tmp);
        if (attrs == INVALID_FILE_ATTRIBUTES) {
          if (!CreateDirectoryA(tmp, NULL)) {
            DWORD error = GetLastError();
            if (error != ERROR_ALREADY_EXISTS) {
              return -1;
            }
          }
        }
      }

      *p = orig;
    }
  }

  // Create the final directory
  DWORD attrs = GetFileAttributesA(tmp);
  if (attrs == INVALID_FILE_ATTRIBUTES) {
    if (!CreateDirectoryA(tmp, NULL)) {
      DWORD error = GetLastError();
      if (error != ERROR_ALREADY_EXISTS) {
        return -1;
      }
    }
  }

  return 0;
}

// ============================================================================
// File Statistics
// ============================================================================

int platform_stat(const char *path, platform_stat_t *stat_out) {
  if (!path || !stat_out) {
    return -1;
  }

  WIN32_FILE_ATTRIBUTE_DATA fad;
  if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) {
    (void)0;
return ERROR_FILE_NOT_FOUND;
  }

  LARGE_INTEGER size;
  size.HighPart = fad.nFileSizeHigh;
  size.LowPart = fad.nFileSizeLow;
  stat_out->size = (size_t)size.QuadPart;
  stat_out->mode = 0;
  stat_out->is_regular_file = (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 0 : 1;
  stat_out->is_directory = (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
  stat_out->is_symlink = (fad.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? 1 : 0;

  return 0;
}

int platform_is_regular_file(const char *path) {
  if (!path) {
    return 0;
  }

  platform_stat_t stat_info;
  if (platform_stat(path, &stat_info) != 0) {
    return 0;
  }

  return stat_info.is_regular_file;
}

int platform_is_directory(const char *path) {
  if (!path) {
    return 0;
  }

  platform_stat_t stat_info;
  if (platform_stat(path, &stat_info) != 0) {
    return 0;
  }

  return stat_info.is_directory;
}

// ============================================================================
// Temporary Files and Directories
// ============================================================================

int platform_create_temp_file(char *path_out, size_t path_size, const char *prefix, int *fd) {
  char temp_dir[MAX_PATH];
  if (!GetTempPathA(MAX_PATH, temp_dir)) {
    return -1;
  }

  char temp_file[MAX_PATH];
  if (!GetTempFileNameA(temp_dir, prefix, 0, temp_file)) {
    return -1;
  }

  if (strlen(temp_file) >= path_size) {
    DeleteFileA(temp_file);
    return -1;
  }

  (void)platform_strncpy(path_out, path_size, temp_file, path_size - 1);

  // Open the file and get the file descriptor
  int temp_fd = -1;
  errno_t err = _sopen_s(&temp_fd, temp_file, _O_RDWR | _O_BINARY, _SH_DENYNO, _S_IREAD | _S_IWRITE);
  if (err != 0 || temp_fd < 0) {
    DeleteFileA(temp_file);
    return -1;
  }

  *fd = temp_fd;
  return 0;
}

int platform_delete_temp_file(const char *path) {
  return DeleteFileA(path) ? 0 : -1;
}

int platform_mkdtemp(char *path_out, size_t path_size, const char *prefix) {
  if (!path_out || path_size < 32 || !prefix) {
    return -1;
  }

  char temp_dir[MAX_PATH];
  if (!GetTempPathA(MAX_PATH, temp_dir)) {
    return -1;
  }

  // Generate a unique directory name
  for (int attempt = 0; attempt < 100; attempt++) {
    char unique[PLATFORM_WINDOWS_FILESYSTEM_UNIQUE_BUFFER_SIZE];
    snprintf(unique, sizeof(unique), "%s%lu%d", prefix, GetTickCount(), attempt);

    int needed = snprintf(path_out, path_size, "%s%s", temp_dir, unique);
    if (needed < 0 || (size_t)needed >= path_size) {
      return -1;
    }

    if (CreateDirectoryA(path_out, NULL)) {
      return 0;
    }

    if (GetLastError() != ERROR_ALREADY_EXISTS) {
      break;
    }
  }

  return -1;
}

int platform_dir_foreach(const char *path, platform_dir_foreach_cb callback, void *user_data) {
  if (!path || !callback) {
    return -1;
  }

  char search_path[MAX_PATH];
  int written = snprintf(search_path, sizeof(search_path), "%s\\*", path);
  if (written < 0 || written >= (int)sizeof(search_path)) {
    return -1;
  }

  WIN32_FIND_DATAA find_data;
  HANDLE handle = FindFirstFileA(search_path, &find_data);
  if (handle == INVALID_HANDLE_VALUE) {
    return -1;
  }

  do {
    if (strcmp(find_data.cFileName, ".") == 0 || strcmp(find_data.cFileName, "..") == 0) {
      continue;
    }
    platform_dir_entry_t entry = {
        .name = find_data.cFileName,
        .is_dir = (find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0,
    };
    if (!callback(&entry, user_data)) {
      break;
    }
  } while (FindNextFileA(handle, &find_data));

  FindClose(handle);
  return 0;
}

int platform_rmdir_recursive(const char *path) {
  if (!path) {
    return -1;
  }

  // Check if path exists
  DWORD attrs = GetFileAttributesA(path);
  if (attrs == INVALID_FILE_ATTRIBUTES) {
    return 0; // Path doesn't exist - treat as success
  }

  if (!(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
    // It's a file, just delete it
    if (!DeleteFileA(path)) {
      return -1;
    }
    return 0;
  }

  // Build search pattern
  char search_path[MAX_PATH];
  snprintf(search_path, sizeof(search_path), "%s\\*", path);

  WIN32_FIND_DATAA ffd;
  HANDLE hFind = FindFirstFileA(search_path, &ffd);
  if (hFind == INVALID_HANDLE_VALUE) {
    // Empty or inaccessible directory
    if (!RemoveDirectoryA(path)) {
      return -1;
    }
    return 0;
  }

  int result = 0;

  do {
    // Skip . and ..
    if (strcmp(ffd.cFileName, ".") == 0 || strcmp(ffd.cFileName, "..") == 0) {
      continue;
    }

    char full_path[MAX_PATH];
    snprintf(full_path, sizeof(full_path), "%s\\%s", path, ffd.cFileName);

    if (ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      // Recursively delete subdirectory
      int subdir_result = platform_rmdir_recursive(full_path);
      if (subdir_result != 0) {
        result = subdir_result;
      }
    } else {
      // Delete file
      if (!DeleteFileA(full_path)) {
    (void)0;
result = -1;
      }
    }
  } while (FindNextFileA(hFind, &ffd));

  FindClose(hFind);

  // Delete the directory itself
  if (!RemoveDirectoryA(path)) {
    return -1;
  }

  return result;
}

// ============================================================================
// Key File Security
// ============================================================================

int platform_validate_key_file_permissions(const char *key_path) {
  if (!key_path) {
    return -1;
  }

  // On Windows, file permission checking is more complex (ACLs)
  // For now, just verify the file exists and is readable
  DWORD attrs = GetFileAttributesA(key_path);
  if (attrs == INVALID_FILE_ATTRIBUTES) {
    return -1;
  }

  // TODO: Could check ACLs for more thorough security validation
  return 0;
}

// ============================================================================
// Config File Search
// ============================================================================

int platform_find_config_file(const char *filename, config_file_list_t *list_out) {
  if (!filename || !list_out) {
    return -1;
  }

  // Initialize output list
  list_out->files = NULL;
  list_out->count = 0;
  list_out->capacity = 0;

  // Pre-allocate capacity for possible results
  const size_t total_dirs = 4;
  list_out->capacity = total_dirs;
  list_out->files = malloc(sizeof(config_file_result_t) * total_dirs);
  if (!list_out->files) {
    return -1;
  }

  uint8_t priority = 0;
  char full_path[MAX_PATH];
  const platform_application_config_t *app_config = platform_application_config();
  const char *config_directory = app_config->config_directory;

  // Priority 0: %APPDATA%\<configured application directory> (user config).
  // Config discovery must honor the application identity registered by the app.
  char appdata[MAX_PATH];
  if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_APPDATA, NULL, 0, appdata))) {
    int ret = snprintf(full_path, sizeof(full_path), "%s\\%s\\%s", appdata, config_directory, filename);
    if (ret >= 0 && (size_t)ret < sizeof(full_path)) {
      if (platform_is_regular_file(full_path)) {
        config_file_result_t *result = &list_out->files[list_out->count];
        result->path = platform_strdup(full_path);
        if (result->path) {
          result->priority = priority++;
          result->exists = true;
          result->is_system_config = false;
          list_out->count++;
        }
      }
    }
  }

  // Priority 1: %LOCALAPPDATA%\<config-directory>
  char localappdata[MAX_PATH];
  if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localappdata))) {
    int ret = snprintf(full_path, sizeof(full_path), "%s\\%s\\%s", localappdata, config_directory, filename);
    if (ret >= 0 && (size_t)ret < sizeof(full_path)) {
      if (platform_is_regular_file(full_path)) {
        config_file_result_t *result = &list_out->files[list_out->count];
        result->path = platform_strdup(full_path);
        if (result->path) {
          result->priority = priority++;
          result->exists = true;
          result->is_system_config = false;
          list_out->count++;
        }
      }
    }
  }

  // Priority 2: %PROGRAMDATA%\<config-directory> (system config)
  char programdata[MAX_PATH];
  if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_COMMON_APPDATA, NULL, 0, programdata))) {
    int ret = snprintf(full_path, sizeof(full_path), "%s\\%s\\%s", programdata, config_directory, filename);
    if (ret >= 0 && (size_t)ret < sizeof(full_path)) {
      if (platform_is_regular_file(full_path)) {
        config_file_result_t *result = &list_out->files[list_out->count];
        result->path = platform_strdup(full_path);
        if (result->path) {
          result->priority = priority++;
          result->exists = true;
          result->is_system_config = true;
          list_out->count++;
        }
      }
    }
  }

  return 0;
}

void config_file_list_destroy(config_file_list_t *list) {
  if (!list) {
    return;
  }

  if (list->files) {
    for (size_t i = 0; i < list->count; i++) {
      free(list->files[i].path);
    }
    free(list->files);
    list->files = NULL;
  }

  list->count = 0;
  list->capacity = 0;
}

// ============================================================================
// Home and Config Directory Discovery
// ============================================================================

const char *platform_get_home_dir(void) {
  // Try USERPROFILE first
  const char *userprofile = platform_getenv("USERPROFILE");
  if (userprofile && userprofile[0] != '\0') {
    return userprofile;
  }

  // Fallback to HOMEDRIVE + HOMEPATH
  static _Thread_local char home_buffer[MAX_PATH];
  const char *homedrive = platform_getenv("HOMEDRIVE");
  if (homedrive) {
    char drive[MAX_PATH];
    size_t drive_len = strlen(homedrive);
    if (drive_len < sizeof(drive)) {
      memcpy(drive, homedrive, drive_len + 1);
      const char *homepath = platform_getenv("HOMEPATH");
      if (homepath) {
        snprintf(home_buffer, sizeof(home_buffer), "%s%s", drive, homepath);
        return home_buffer;
      }
    }
  }

  return NULL;
}

static char *windows_join_dir(const char *base, const char *app_name) {
  if (!base || base[0] == '\0' || !app_name || app_name[0] == '\0') {
    return NULL;
  }

  size_t base_len = strlen(base);
  while (base_len > 0 && (base[base_len - 1] == '\\' || base[base_len - 1] == '/')) {
    base_len--;
  }

  size_t app_len = strlen(app_name);
  size_t len = base_len + 1 + app_len + 2;
  char *dir = malloc(len);
  if (!dir) {
    return NULL;
  }
  snprintf(dir, len, "%.*s\\%s\\", (int)base_len, base, app_name);
  return dir;
}

char *platform_get_config_dir(const char *app_name) {
  const char *config_directory = (app_name && app_name[0] != '\0')
                                     ? app_name
                                     : platform_application_config()->config_directory;
  const char *appdata_env = platform_getenv("APPDATA");
  if (appdata_env && appdata_env[0] != '\0') {
    return windows_join_dir(appdata_env, config_directory);
  }

  char folder[MAX_PATH];
  if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_APPDATA, NULL, 0, folder)) && folder[0] != '\0') {
    return windows_join_dir(folder, config_directory);
  }

  const char *local_env = platform_getenv("LOCALAPPDATA");
  if (local_env && local_env[0] != '\0') {
    return windows_join_dir(local_env, config_directory);
  }

  if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, folder)) && folder[0] != '\0') {
    return windows_join_dir(folder, config_directory);
  }

  return NULL;
}

char *platform_get_data_dir(const char *app_name) {
  const char *data_directory = (app_name && app_name[0] != '\0')
                                   ? app_name
                                   : platform_application_config()->data_directory;
  const char *local_env = platform_getenv("LOCALAPPDATA");
  if (local_env && local_env[0] != '\0') {
    return windows_join_dir(local_env, data_directory);
  }

  char folder[MAX_PATH];
  if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, folder)) && folder[0] != '\0') {
    return windows_join_dir(folder, data_directory);
  }

  const char *appdata_env = platform_getenv("APPDATA");
  if (appdata_env && appdata_env[0] != '\0') {
    return windows_join_dir(appdata_env, data_directory);
  }

  if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_APPDATA, NULL, 0, folder)) && folder[0] != '\0') {
    return windows_join_dir(folder, data_directory);
  }

  return NULL;
}

int platform_get_data_dir_candidates(const char *install_prefix, platform_directory_list_t *list_out) {
  (void)install_prefix;
  if (!list_out) {
    return -1;
  }

  list_out->candidates = NULL;
  list_out->count = 0;

  const char *program_data = platform_getenv("PROGRAMDATA");
  if (!program_data || program_data[0] == '\0') {
    return 0;
  }

  const char *data_directory = platform_application_config()->data_directory;
  list_out->candidates = calloc(1, sizeof(*list_out->candidates));
  if (!list_out->candidates) {
    return -1;
  }

  list_out->candidates[0].path = windows_join_dir(program_data, data_directory);
  if (!list_out->candidates[0].path) {
    platform_directory_list_destroy(list_out);
    return -1;
  }

  list_out->candidates[0].mode = 0755;
  list_out->count = 1;
  return 0;
}

// ============================================================================
// Platform Path Utilities
// ============================================================================

int platform_temp_file_open(const char *name, const char *path, int *fd_out) {
  if (!name || !path || !fd_out) {
    return -1;
  }

  int temp_fd = -1;
  errno_t err = _sopen_s(&temp_fd, path, _O_RDWR | _O_BINARY, _SH_DENYNO, _S_IREAD | _S_IWRITE);
  if (err != 0 || temp_fd < 0) {
    return -1;
  }

  *fd_out = temp_fd;
  return 0;
}

const char *platform_path_skip_absolute_prefix(const char *path) {
  if (!path) {
    return path;
  }

  // Skip drive letter (e.g., "C:")
  if (path[0] != '\0' && path[1] == ':') {
    return path + 2;
  }

  // Handle UNC paths (\\server\share)
  if (path[0] == '\\' && path[1] == '\\') {
    // Skip \\server\share
    const char *p = path + 2;
    int slashes = 0;
    while (*p && slashes < 2) {
      if (*p == '\\') {
        slashes++;
      }
      p++;
    }
    return p;
  }

  return path;
}

void platform_normalize_path_separators(char *path) {
  if (!path) {
    return;
  }

  // Convert forward slashes to backslashes on Windows
  for (char *p = path; *p; p++) {
    if (*p == '/') {
      *p = '\\';
    }
  }
}

int platform_path_strcasecmp(const char *a, const char *b, size_t n) {
  // Windows: Case-insensitive comparison for paths
  return _strnicmp(a, b, n);
}

int platform_truncate_file(const char *path, size_t size) {
  if (!path) {
    return -1;
  }

  HANDLE hFile = CreateFileA(path, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (hFile == INVALID_HANDLE_VALUE) {
    return -1;
  }

  LARGE_INTEGER li;
  li.QuadPart = (LONGLONG)size;

  if (!SetFilePointerEx(hFile, li, NULL, FILE_BEGIN)) {
    CloseHandle(hFile);
    return -1;
  }

  if (!SetEndOfFile(hFile)) {
    CloseHandle(hFile);
    return -1;
  }

  CloseHandle(hFile);
  return 0;
}

bool platform_path_is_absolute(const char *path) {
  if (!path || path[0] == '\0') {
    return false;
  }

  // Windows: Absolute if starts with drive letter (C:) or UNC path (\\)
  if (path[0] != '\0' && path[1] == ':') {
    return true;
  }

  if (path[0] == '\\' && path[1] == '\\') {
    return true;
  }

  return false;
}

char platform_path_get_separator(void) {
  return '\\';
}

int platform_path_normalize(const char *input, char *output, size_t output_size) {
  if (!input || !output || output_size == 0) {
    return -1;
  }

  size_t input_len = strlen(input);
  if (input_len >= output_size) {
    return -1;
  }

  // Copy and normalize path
  size_t output_pos = 0;
  bool last_was_sep = false;

  for (size_t i = 0; i < input_len; i++) {
    char c = input[i];

    // Convert forward slashes to backslashes
    if (c == '/') {
      c = '\\';
    }

    if (c == '\\') {
      if (!last_was_sep) {
        output[output_pos++] = c;
        last_was_sep = true;
      }
    } else {
      output[output_pos++] = c;
      last_was_sep = false;
    }
  }

  // Remove trailing separator unless it's root (C:\ or \\)
  if (output_pos > 1 && output[output_pos - 1] == '\\') {
    // Check if it's a root path
    if (!(output_pos == 3 && output[1] == ':') && !(output_pos >= 3 && output[0] == '\\' && output[1] == '\\')) {
      output_pos--;
    }
  }

  output[output_pos] = '\0';
  return 0;
}

// ============================================================================
// Get Executable Path - Windows Implementation
// ============================================================================

bool platform_get_executable_path(char *exe_path, size_t path_size) {
  if (!exe_path || path_size < 2) {
    return false;
  }

  DWORD cap = path_size > UINT32_MAX ? UINT32_MAX : (DWORD)path_size;
  DWORD len = GetModuleFileNameA(NULL, exe_path, cap);
  if (len == 0 || len >= cap) {
    return false;
  }
  return true;
}

// ============================================================================
// Binary PATH Cache - Windows Implementation
// ============================================================================

#define BIN_SUFFIX ".exe"

/**
 * @brief Check if a file exists and is executable (Windows)
 */
static bool is_executable_file(const char *path) {
  DWORD attrs = GetFileAttributesA(path);
  if (attrs == INVALID_FILE_ATTRIBUTES) {
    return false;
  }
  if (attrs & FILE_ATTRIBUTE_DIRECTORY) {
    return false;
  }
  HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE) {
    return false;
  }
  CloseHandle(h);
  return true;
}

/**
 * @brief Convert Unix-style path to Windows path (for Git Bash compatibility)
 *
 * Converts paths like "/c/foo" to "C:\foo" for compatibility with Git Bash on Windows.
 */
static bool convert_unix_path_to_windows(const char *unix_path, char *win_path, size_t win_path_size) {
  if (!unix_path || !win_path || win_path_size < 4) {
    return false;
  }

  if (unix_path[0] == '/' && unix_path[1] != '\0' && unix_path[2] == '/') {
    char drive_letter = (char)toupper((unsigned char)unix_path[1]);
    snprintf(win_path, win_path_size, "%c:%s", drive_letter, unix_path + 2);
    for (char *p = win_path; *p; p++) {
      if (*p == '/')
        *p = '\\';
    }
    return true;
  }

  (void)platform_strncpy(win_path, win_path_size, unix_path, win_path_size - 1);
  return false;
}

/**
 * @brief Check if binary is in PATH (no caching) - Windows implementation
 */
bool check_binary_in_path_uncached(const char *bin_name) {
  char bin_with_suffix[PLATFORM_WINDOWS_FILESYSTEM_BIN_WITH_SUFFIX_BUFFER_SIZE];
  char full_path[PLATFORM_MAX_PATH_LENGTH];

  if (strstr(bin_name, ".exe") == NULL) {
    snprintf(bin_with_suffix, sizeof(bin_with_suffix), "%s%s", bin_name, BIN_SUFFIX);
  } else {
    (void)platform_strncpy(bin_with_suffix, sizeof(bin_with_suffix), bin_name, sizeof(bin_with_suffix) - 1);
  }

  const char *path_env = platform_getenv("PATH");
  if (!path_env) {
    return false;
  }

  size_t path_len = strlen(path_env);
  char *path_copy = malloc(path_len + 1);
  if (!path_copy) {
    return false;
  }
  (void)platform_strncpy(path_copy, path_len + 1, path_env, path_len);

  bool found = false;
  char *saveptr = NULL;
  const char *separator = (strchr(path_copy, ';') != NULL) ? ";" : ":";

  char *dir = platform_strtok_r(path_copy, separator, &saveptr);

  while (dir != NULL) {
    if (dir[0] == '\0') {
      dir = platform_strtok_r(NULL, separator, &saveptr);
      continue;
    }

    char win_dir[PLATFORM_MAX_PATH_LENGTH];
    convert_unix_path_to_windows(dir, win_dir, sizeof(win_dir));
    snprintf(full_path, sizeof(full_path), "%s\\%s", win_dir, bin_with_suffix);

    if (is_executable_file(full_path)) {
      found = true;
      break;
    }

    dir = platform_strtok_r(NULL, separator, &saveptr);
  }

  free(path_copy);
  return found;
}

/**
 * @brief Synchronize file descriptor to disk
 * @param fd File descriptor to sync
 * @return 0 on success, -1 on failure
 */
int platform_fsync(int fd) {
  // Windows uses _commit for file sync
  return _commit(fd);
}

#endif // _WIN32
