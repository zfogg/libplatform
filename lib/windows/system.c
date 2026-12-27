#ifdef _WIN32

#include <libplatform/system.h>
#include <libplatform/time.h>
#include <libplatform/filesystem.h>
#include <libplatform/socket.h>
#include <libplatform/terminal.h>
#include <windows.h>
#include <wincrypt.h>
#include <psapi.h>
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <stdarg.h>
#include <stdlib.h>
#include <signal.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <errno.h>
#include <sys/stat.h>
#include <direct.h>
#include <process.h>

#pragma comment(lib, "crypt32.lib")

const char *platform_getenv(const char *name) {
  if (!name || !name[0]) {
    return NULL;
  }

  // Return a pointer directly into the CRT environment table so consecutive
  // lookups for different variables do not overwrite each other, matching POSIX.
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
  const char *value = getenv(name);
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
  return value;
}

int platform_open(const char *name, const char *pathname, int flags, ...) {
  (void)name;
  if (!pathname)
    return -1;
  int mode = 0;
  if (flags & _O_CREAT) {
    va_list args;
    va_start(args, flags);
    mode = va_arg(args, int);
    va_end(args);
  }
  if (!(flags & _O_TEXT))
    flags |= _O_BINARY;
  int fd = -1;
  return _sopen_s(&fd, pathname, flags, _SH_DENYNO, mode) == 0 ? fd : -1;
}

int get_binary_file_address_offsets(const void *addr, platform_binary_match_t *matches, int max_matches) {
  HANDLE proc = GetCurrentProcess();
  HMODULE modules[512];
  DWORD needed = 0;
  int count = 0;
  uintptr_t addr_int = (uintptr_t)addr;

  if (!EnumProcessModules(proc, modules, sizeof(modules), &needed)) {
    return 0;
  }

  DWORD module_count = needed / sizeof(HMODULE);
  if (module_count > 512) {
    module_count = 512; // Cap at our array size
  }

  for (DWORD i = 0; i < module_count && count < max_matches; i++) {
    MODULEINFO mod_info;
    char mod_path[PLATFORM_MAX_PATH_LENGTH];

    if (!GetModuleInformation(proc, modules[i], &mod_info, sizeof(mod_info))) {
      continue;
    }

    if (!GetModuleFileNameA(modules[i], mod_path, sizeof(mod_path))) {
      continue;
    }

    // Check if address falls within this module
    uintptr_t base = (uintptr_t)mod_info.lpBaseOfDll;
    uintptr_t end = base + mod_info.SizeOfImage;

    if (addr_int >= base && addr_int < end) {
      strncpy_s(matches[count].path, PLATFORM_MAX_PATH_LENGTH, mod_path, PLATFORM_MAX_PATH_LENGTH - 1);
      matches[count].path[PLATFORM_MAX_PATH_LENGTH - 1] = '\0';
      matches[count].symbolizer_address = addr_int - base;
      matches[count].relative_address = true;

      count++;
    }
  }

  return count;
}

int platform_get_last_error(void) {
  return (int)GetLastError();
}
int platform_init(void) {
  return socket_init() == 0 ? 0 : -1;
}
void platform_destroy(void) {
  socket_cleanup();
  platform_cleanup_binary_path_cache();
}
int platform_restore_timer_resolution(void) {
  return 0;
}
static console_ctrl_handler_t g_console_ctrl_handler = NULL;
static BOOL WINAPI platform_console_ctrl_handler(DWORD control_type) {
  if (!g_console_ctrl_handler)
    return FALSE;
  switch (control_type) {
  case CTRL_C_EVENT:
    return g_console_ctrl_handler(CONSOLE_CTRL_C) ? TRUE : FALSE;
  case CTRL_BREAK_EVENT:
    return g_console_ctrl_handler(CONSOLE_CTRL_BREAK) ? TRUE : FALSE;
  case CTRL_CLOSE_EVENT:
  case CTRL_LOGOFF_EVENT:
  case CTRL_SHUTDOWN_EVENT:
    return g_console_ctrl_handler(CONSOLE_CLOSE) ? TRUE : FALSE;
  default:
    return FALSE;
  }
}
bool platform_set_console_ctrl_handler(console_ctrl_handler_t handler) {
  if (handler) {
    g_console_ctrl_handler = handler;
    if (!SetConsoleCtrlHandler(platform_console_ctrl_handler, TRUE)) {
      g_console_ctrl_handler = NULL;
      return false;
    }
    return true;
  }
  g_console_ctrl_handler = NULL;
  return SetConsoleCtrlHandler(platform_console_ctrl_handler, FALSE) != 0;
}
uint64_t platform_get_monotonic_time_us(void) {
  return time_get_ns() / 1000ULL;
}
void platform_sleep_ms(unsigned int ms) {
  Sleep(ms);
}
void platform_sleep_us(unsigned int us) {
  Sleep((us + 999U) / 1000U);
}
void platform_sleep_ns(uint64_t ns) {
  if (ns != 0) {
    // Sleep's millisecond rounding can cross an additional scheduler tick.
    // Use a relative waitable timer without changing process-wide resolution.
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE);
    if (!timer && GetLastError() == ERROR_INVALID_PARAMETER)
      timer = CreateWaitableTimerExW(NULL, NULL, 0, TIMER_MODIFY_STATE | SYNCHRONIZE);
    if (timer) {
      LARGE_INTEGER due;
      due.QuadPart = -(LONGLONG)(ns / 100ULL + (ns % 100ULL != 0));
      DWORD result = WAIT_FAILED;
      if (SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE))
        result = WaitForSingleObject(timer, INFINITE);
      CloseHandle(timer);
      if (result == WAIT_OBJECT_0)
        return;
    }
  }
  Sleep((DWORD)((ns + 999999ULL) / 1000000ULL));
}
int platform_memcpy(void *dest, size_t dest_size, const void *src, size_t count) {
  return (!dest || !src || count > dest_size) ? -1 : (memcpy(dest, src, count), 0);
}
int platform_memset(void *dest, size_t dest_size, int value, size_t count) {
  if (!dest || count > dest_size)
    return -1;
  memset(dest, value, count);
  return 0;
}
int platform_access(const char *path, int mode) {
  return path ? _access(path, mode) : -1;
}
ssize_t platform_read(int fd, void *buf, size_t count) {
  return _read(fd, buf, (unsigned int)count);
}
ssize_t platform_write(int fd, const void *buf, size_t count) {
  // ConPTY output is a byte stream containing VT sequences. Ensure retained
  // descriptors used by the presentation thread do not apply CRT CRLF
  // translation before writing to Alacritty.
  (void)_setmode(fd, _O_BINARY);
  return _write(fd, buf, (unsigned int)count);
}
FILE *platform_tmpfile(void) {
  FILE *stream = NULL;
  return tmpfile_s(&stream) == 0 ? stream : NULL;
}
void platform_force_exit(int exit_code) {
  ExitProcess((UINT)exit_code);
}
void platform_raise_fd_limit(unsigned int limit) {
  (void)limit;
}
signal_handler_t platform_signal(int sig, signal_handler_t handler) {
  return signal(sig, handler);
}
platform_stderr_redirect_handle_t platform_stderr_redirect_to_null(void) {
  return (platform_stderr_redirect_handle_t){-1, -1};
}
void platform_stderr_restore(platform_stderr_redirect_handle_t handle) {
  (void)handle;
}
platform_stderr_redirect_handle_t platform_stdout_stderr_redirect_to_null(void) {
  return (platform_stderr_redirect_handle_t){-1, -1};
}
void platform_stdout_stderr_restore(platform_stderr_redirect_handle_t handle) {
  (void)handle;
}
FILE *platform_fopen(const char *name, const char *filename, const char *mode) {
  (void)name;
  FILE *stream = NULL;
  return filename && mode && fopen_s(&stream, filename, mode) == 0 ? stream : NULL;
}
FILE *platform_fdopen(const char *name, int fd, const char *mode) {
  (void)name;
  return mode ? _fdopen(fd, mode) : NULL;
}
int platform_close(int fd) {
  return _close(fd);
}
int platform_unlink(const char *pathname) {
  return pathname ? _unlink(pathname) : -1;
}
int platform_chmod(const char *pathname, int mode) {
  return pathname ? _chmod(pathname, mode) : -1;
}
int platform_localtime(const time_t *timer, struct tm *result) {
  return timer && result ? localtime_s(result, timer) : EINVAL;
}
int platform_gtime(const time_t *timer, struct tm *result) {
  return timer && result ? gmtime_s(result, timer) : EINVAL;
}
int platform_setenv(const char *name, const char *value) {
  return name && value ? _putenv_s(name, value) : -1;
}
int platform_unsetenv(const char *name) {
  return name ? _putenv_s(name, "") : -1;
}
const char *platform_strerror(int errnum) {
  static _Thread_local char buffer[256];
  return strerror_s(buffer, sizeof(buffer), errnum) == 0 ? buffer : "unknown error";
}
bool platform_get_cwd(char *cwd, size_t path_size) {
  return cwd && path_size && _getcwd(cwd, (int)path_size) != NULL;
}
bool platform_get_temp_dir(char *temp_dir, size_t path_size) {
  if (!temp_dir || !path_size)
    return false;
  /* GetTempPathA documents a maximum return length of MAX_PATH + 1. */
  DWORD capacity = (DWORD)(path_size < MAX_PATH + 1 ? path_size : MAX_PATH + 1);
  DWORD length = GetTempPathA(capacity, temp_dir);
  return length != 0 && length < capacity;
}
int platform_execute_subprocess(const char *executable, const char **argv, char *output_buffer, size_t output_size,
                                bool (*cancel)(void *), void *data) {
  if (!executable || !*executable || !argv || !argv[0]) {
    return -1;
  }

  if (output_buffer && output_size)
    output_buffer[0] = '\0';
  if (cancel && cancel(data))
    return -1;

  char executable_path[PLATFORM_MAX_PATH_LENGTH];
  DWORD path_length = SearchPathA(NULL, executable, ".exe", sizeof(executable_path), executable_path, NULL);
  if (!path_length || path_length >= sizeof(executable_path))
    return -1;

  // Quote every argument using the Windows CRT backslash/quote rules. This
  // passes shell metacharacters and empty arguments directly to CreateProcess.
  size_t cmd_len = 1;
  for (size_t i = 0; argv[i]; ++i) {
    size_t len = strlen(argv[i]);
    if (cmd_len > SIZE_MAX - 3 || len > (SIZE_MAX - cmd_len - 3) / 2) {
      return -1;
    }
    cmd_len += 2 * len + 3;
  }
  char *command_line = malloc(cmd_len);
  if (!command_line)
    return -1;

  size_t pos = 0;
  for (size_t i = 0; argv[i]; ++i) {
    if (i)
      command_line[pos++] = ' ';
    command_line[pos++] = '"';
    const char *arg = argv[i];
    while (*arg) {
      size_t slashes = 0;
      while (*arg == '\\') {
        ++slashes;
        ++arg;
      }
      if (*arg == '"' || !*arg) {
        for (size_t j = 0; j < slashes * 2; ++j)
          command_line[pos++] = '\\';
        if (*arg == '"') {
          command_line[pos++] = '\\';
          command_line[pos++] = *arg++;
        }
      } else {
        for (size_t j = 0; j < slashes; ++j)
          command_line[pos++] = '\\';
        command_line[pos++] = *arg++;
      }
    }
    command_line[pos++] = '"';
  }
  command_line[pos] = '\0';

  // Set up pipes for output capture if requested
  HANDLE stdout_read = NULL;
  HANDLE stdout_write = NULL;
  bool capture_output = (output_buffer && output_size > 0);

  if (capture_output) {
    SECURITY_ATTRIBUTES sa = {
        .nLength = sizeof(SECURITY_ATTRIBUTES), .bInheritHandle = TRUE, .lpSecurityDescriptor = NULL};
    if (!CreatePipe(&stdout_read, &stdout_write, &sa, 0)) {
      free(command_line);
      return -1;
    }
    // The read end should not be inherited by the child
    SetHandleInformation(stdout_read, HANDLE_FLAG_INHERIT, 0);
  }

  // Create process
  STARTUPINFOA startup_info;
  PROCESS_INFORMATION process_info;
  ZeroMemory(&startup_info, sizeof(startup_info));
  startup_info.cb = sizeof(startup_info);
  ZeroMemory(&process_info, sizeof(process_info));

  if (capture_output) {
    startup_info.hStdOutput = stdout_write;
    startup_info.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    startup_info.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup_info.dwFlags |= STARTF_USESTDHANDLES;
  }

  BOOL success = CreateProcessA(executable_path,
                                command_line,                  // lpCommandLine - full command line
                                NULL,                          // lpProcessAttributes
                                NULL,                          // lpThreadAttributes
                                capture_output,                // bInheritHandles - only when capturing output
                                cancel ? CREATE_SUSPENDED : 0, // Assign cancellable processes to a job first
                                NULL,                          // lpEnvironment
                                NULL,                          // lpCurrentDirectory
                                &startup_info,                 // lpStartupInfo
                                &process_info                  // lpProcessInformation
  );

  free(command_line);

  if (!success) {
    if (stdout_read)
      CloseHandle(stdout_read);
    if (stdout_write)
      CloseHandle(stdout_write);
    return -1;
  }

  HANDLE job = NULL;
  if (cancel) {
    job = CreateJobObjectA(NULL, NULL);
    if (!job || !AssignProcessToJobObject(job, process_info.hProcess)) {
      if (job)
        CloseHandle(job);
      TerminateProcess(process_info.hProcess, 1);
      WaitForSingleObject(process_info.hProcess, INFINITE);
      CloseHandle(process_info.hProcess);
      CloseHandle(process_info.hThread);
      if (stdout_read)
        CloseHandle(stdout_read);
      if (stdout_write)
        CloseHandle(stdout_write);
      return -1;
    }
    if (ResumeThread(process_info.hThread) == (DWORD)-1) {
      TerminateJobObject(job, 1);
      WaitForSingleObject(process_info.hProcess, INFINITE);
      CloseHandle(job);
      CloseHandle(process_info.hProcess);
      CloseHandle(process_info.hThread);
      if (stdout_read)
        CloseHandle(stdout_read);
      if (stdout_write)
        CloseHandle(stdout_write);
      return -1;
    }
  }

  // Close the write end of the pipe in the parent so ReadFile can detect EOF
  if (stdout_write) {
    CloseHandle(stdout_write);
    stdout_write = NULL;
  }

  size_t total_read = 0;
  bool capture_failed = false;
  bool cancelled = false;
  DWORD wait_result = WAIT_TIMEOUT;
  bool exited = false;
  bool pipe_closed = !capture_output;
  for (;;) {
    if (cancel && cancel(data)) {
      cancelled = true;
      if (job)
        TerminateJobObject(job, 1);
      wait_result = WaitForSingleObject(process_info.hProcess, INFINITE);
      break;
    }
    if (capture_output && stdout_read) {
      DWORD available = 0;
      BOOL peeked = PeekNamedPipe(stdout_read, NULL, 0, NULL, &available, NULL);
      if (!peeked) {
        pipe_closed = true;
        if (GetLastError() != ERROR_BROKEN_PIPE)
          capture_failed = true;
      } else if (available) {
        char chunk[4096];
        DWORD bytes_read = 0;
        DWORD request = available < sizeof(chunk) ? available : sizeof(chunk);
        if (ReadFile(stdout_read, chunk, request, &bytes_read, NULL) && bytes_read) {
          size_t remaining = output_size - 1 - total_read;
          size_t copied = bytes_read < remaining ? bytes_read : remaining;
          memcpy(output_buffer + total_read, chunk, copied);
          total_read += copied;
          if (copied < bytes_read)
            capture_failed = true;
          continue;
        }
      }
    }
    if (exited) {
      if (pipe_closed)
        break;
      Sleep(50);
      continue;
    }
    wait_result = WaitForSingleObject(process_info.hProcess, 50);
    if (wait_result == WAIT_OBJECT_0)
      exited = true;
    else if (wait_result != WAIT_TIMEOUT)
      break;
  }
  if (capture_output)
    output_buffer[total_read] = '\0';
  DWORD exit_code = 0;
  BOOL got_code = GetExitCodeProcess(process_info.hProcess, &exit_code);

  // Clean up handles
  CloseHandle(process_info.hProcess);
  CloseHandle(process_info.hThread);
  if (job)
    CloseHandle(job);
  if (stdout_read)
    CloseHandle(stdout_read);

  return wait_result == WAIT_OBJECT_0 && got_code && !cancelled && !capture_failed
             ? (int)exit_code
             : -1;
}

int platform_load_system_ca_certs(char **pem_data_out, size_t *pem_size_out) {
  if (!pem_data_out || !pem_size_out)
    return -1;
  *pem_data_out = NULL;
  *pem_size_out = 0;

  HCERTSTORE store = CertOpenSystemStoreA((HCRYPTPROV_LEGACY)0, "ROOT");
  if (!store)
    return -1;

  size_t total = 0;
  PCCERT_CONTEXT cert = NULL;
  while ((cert = CertEnumCertificatesInStore(store, cert)) != NULL) {
    DWORD needed = 0;
    if (!CryptBinaryToStringA(cert->pbCertEncoded, cert->cbCertEncoded, CRYPT_STRING_BASE64HEADER, NULL, &needed))
      continue;
    total += (size_t)needed;
  }
  if (total == 0) {
    CertCloseStore(store, 0);
    return -1;
  }

  char *pem = malloc(total + 1);
  if (!pem) {
    CertCloseStore(store, 0);
    return -1;
  }
  size_t written = 0;
  cert = NULL;
  while ((cert = CertEnumCertificatesInStore(store, cert)) != NULL) {
    DWORD needed = (DWORD)(total - written);
    if (CryptBinaryToStringA(cert->pbCertEncoded, cert->cbCertEncoded, CRYPT_STRING_BASE64HEADER, pem + written, &needed))
      written += (size_t)needed;
  }
  CertCloseStore(store, 0);
  pem[written] = '\0';
  *pem_data_out = pem;
  *pem_size_out = written;
  return 0;
}

int platform_resolve_hostname_to_ipv4(const char *hostname, char *ipv4_out, size_t ipv4_out_size) {
  (void)hostname;
  if (ipv4_out && ipv4_out_size)
    ipv4_out[0] = '\0';
  return -1;
}

#endif
