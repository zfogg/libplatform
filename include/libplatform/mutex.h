#pragma once
#include <libplatform/api.h>

/**
 * @file platform/mutex.h
 * @brief Cross-platform mutex interface for application
 * @ingroup platform
 * @addtogroup platform
 * @{
 *
 * This header provides a unified mutex interface that abstracts platform-specific
 * implementations (Windows Critical Sections vs POSIX pthread mutexes).
 *
 * The interface provides:
 * - Mutex initialization and destruction
 * - Locking and unlocking operations
 * - Try-lock for non-blocking acquisition
 * - Debug-enabled macros with lock tracking (in debug builds)
 *
 * @note On Windows, uses CRITICAL_SECTION for lightweight synchronization.
 *       On POSIX systems, uses pthread_mutex_t.
 *
 * @note In debug builds, mutex_lock() and mutex_unlock() macros use lock debugging
 *       if enabled. In release builds, they call the implementation directly for zero overhead.
 *
 * @author Zachary Fogg <me@zfo.gg>
 * @date September 2025
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
#include <atomic>
#define LIBPLATFORM_ATOMIC(type) std::atomic<type>
#else
#include <stdatomic.h>
#define LIBPLATFORM_ATOMIC(type) _Atomic(type)
#endif

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
/**
 * @brief Mutex type (POSIX: pthread_mutex_t with debug tracking)
 * @brief Mutex type (Windows: CRITICAL_SECTION with debug tracking)
 * @ingroup platform
 */
typedef struct {
  CRITICAL_SECTION impl; ///< Underlying Windows critical section
  const char *name;      ///< Human-readable name for named registry (all builds)
#if LIBPLATFORM_DEBUG_SYNC
  LIBPLATFORM_ATOMIC(uint64_t) last_lock_time_ns;      ///< Timestamp of last lock acquisition (nanoseconds)
  LIBPLATFORM_ATOMIC(uint64_t) last_unlock_time_ns;    ///< Timestamp of last unlock (nanoseconds)
  LIBPLATFORM_ATOMIC(uintptr_t) currently_held_by_key; ///< Registry key of thread holding the lock (0 if free)
  LIBPLATFORM_ATOMIC(uint64_t) lock_count;             ///< Total lock acquisitions
  LIBPLATFORM_ATOMIC(uint64_t) unlock_count;           ///< Total unlocks
  LIBPLATFORM_ATOMIC(uint64_t) trylock_count;          ///< Total trylock attempts
  LIBPLATFORM_ATOMIC(uint64_t) trylock_success_count;  ///< Successful trylocks
#endif
} mutex_t;
#else
#include <pthread.h>
/**
 * @brief Mutex type (POSIX: pthread_mutex_t with debug tracking)
 * @ingroup platform
 */
typedef struct {
  pthread_mutex_t impl; ///< Underlying POSIX mutex
  const char *name;     ///< Human-readable name for named registry (all builds)
#if LIBPLATFORM_DEBUG_SYNC
  LIBPLATFORM_ATOMIC(uint64_t) last_lock_time_ns;      ///< Timestamp of last lock acquisition (nanoseconds)
  LIBPLATFORM_ATOMIC(uint64_t) last_unlock_time_ns;    ///< Timestamp of last unlock (nanoseconds)
  LIBPLATFORM_ATOMIC(uintptr_t) currently_held_by_key; ///< Registry key of thread holding the lock (0 if free)
  LIBPLATFORM_ATOMIC(uint64_t) lock_count;             ///< Total lock acquisitions
  LIBPLATFORM_ATOMIC(uint64_t) unlock_count;           ///< Total unlocks
  LIBPLATFORM_ATOMIC(uint64_t) trylock_count;          ///< Total trylock attempts
  LIBPLATFORM_ATOMIC(uint64_t) trylock_success_count;  ///< Successful trylocks
#endif
} mutex_t;
#endif

// Debug hooks are supplied by consumers that enable lock diagnostics.
#ifdef __cplusplus
extern "C" {
#endif

#if LIBPLATFORM_DEBUG_SYNC
// Only declare these when not in release mode
// The actual implementations are in lib/debug/lock.c when DEBUG_LOCKS is enabled
PLATFORM_API int debug_sync_mutex_lock(mutex_t *mutex, const char *file_name, int line_number, const char *function_name);
PLATFORM_API int debug_sync_mutex_trylock(mutex_t *mutex, const char *file_name, int line_number, const char *function_name);
PLATFORM_API int debug_sync_mutex_unlock(mutex_t *mutex, const char *file_name, int line_number, const char *function_name);
PLATFORM_API bool debug_sync_is_initialized(void);
#endif

// ============================================================================
// Mutex Functions
// ============================================================================

/**
 * @brief Initialize a mutex with a name
 * @param mutex Pointer to mutex to initialize
 * @param name Human-readable name for debugging (e.g., "recv_mutex")
 * @return 0 on success, non-zero on error
 *
 * Initializes the mutex for use. Must be called before any other mutex operations.
 * The name is stored for debugging and automatically suffixed with a unique counter.
 *
 * @ingroup platform
 */
PLATFORM_API int mutex_init(mutex_t *mutex, const char *name);

/**
 * @brief Destroy a mutex
 * @param mutex Pointer to mutex to destroy
 * @return 0 on success, non-zero on error
 *
 * Destroys the mutex and frees any associated resources.
 * The mutex must not be locked when this is called.
 *
 * @ingroup platform
 */
PLATFORM_API int mutex_destroy(mutex_t *mutex);

typedef struct {
  void (*push_pending)(uintptr_t mutex_key, const char *mutex_name);
  void (*push_locked)(uintptr_t mutex_key, const char *mutex_name);
  void (*mark_locked)(uintptr_t mutex_key);
  void (*pop)(uintptr_t mutex_key);
} platform_mutex_stack_callbacks_t;

PLATFORM_API void
platform_mutex_stack_set_callbacks(const platform_mutex_stack_callbacks_t *callbacks);
#if LIBPLATFORM_DEBUG_SYNC
PLATFORM_API void platform_mutex_stack_push_pending(uintptr_t mutex_key, const char *mutex_name);
PLATFORM_API void platform_mutex_stack_push_locked(uintptr_t mutex_key, const char *mutex_name);
PLATFORM_API void platform_mutex_stack_mark_locked(uintptr_t mutex_key);
PLATFORM_API void platform_mutex_stack_pop(uintptr_t mutex_key);
#endif

/**
 * @brief Hook called when a mutex is successfully locked
 * @param mutex Pointer to the mutex that was locked
 *
 * Called by platform-specific implementations after lock acquisition.
 * Records timing and other diagnostic data (debug builds only).
 *
 * @ingroup platform
 */
#if LIBPLATFORM_DEBUG_SYNC
PLATFORM_API void mutex_on_lock(mutex_t *mutex);
#else
#define mutex_on_lock(mutex) ((void)0)
#endif

/**
 * @brief Hook called when a mutex is unlocked
 * @param mutex Pointer to the mutex that was unlocked
 *
 * Called by platform-specific implementations before lock release.
 * Records timing and other diagnostic data (debug builds only).
 *
 * @ingroup platform
 */
#if LIBPLATFORM_DEBUG_SYNC
PLATFORM_API void mutex_on_unlock(mutex_t *mutex);
#else
#define mutex_on_unlock(mutex) ((void)0)
#endif

/**
 * @brief Hook called when a mutex trylock is attempted
 * @param mutex Pointer to the mutex
 * @param success Whether the trylock succeeded
 *
 * Called by platform-specific implementations after trylock attempt.
 * Records timing and success/failure statistics (debug builds only).
 *
 * @ingroup platform
 */
#if LIBPLATFORM_DEBUG_SYNC
PLATFORM_API void mutex_on_trylock(mutex_t *mutex, bool success);
#else
#define mutex_on_trylock(mutex, success) ((void)0)
#endif

/**
 * @brief Format and log the current state of a mutex
 * @param mutex Pointer to the mutex
 * @param file Source file of the caller
 * @param line Source line of the caller
 * @param func Source function of the caller
 *
 * Logs detailed state information about the mutex (timing, counts, held-by info)
 * at the specified location. Debug builds only; no-op in release builds.
 *
 * @ingroup platform
 */
#if LIBPLATFORM_DEBUG_SYNC
/** Format diagnostic state into a caller-owned buffer. */
PLATFORM_API int mutex_format_state(const mutex_t *value, char *buffer, size_t size);
PLATFORM_API void mutex_log_state(const mutex_t *mutex, const char *file, int line, const char *func);
#define LOG_MUTEX_STATE(mutex) mutex_log_state(mutex, __FILE__, __LINE__, __func__)
#else
#define LOG_MUTEX_STATE(mutex) ((void)0)
#endif

/**
 * @brief Lock a mutex (implementation function)
 * @param mutex Pointer to mutex to lock
 * @return 0 on success, non-zero on error
 *
 * @note This is the implementation function. Use mutex_lock() macro instead,
 *       which includes debug tracking in debug builds.
 *
 * @ingroup platform
 */
PLATFORM_API int mutex_lock_impl(mutex_t *mutex);

/**
 * @brief Try to lock a mutex without blocking (implementation function)
 * @param mutex Pointer to mutex to try to lock
 * @return 0 if lock was acquired, non-zero if mutex was already locked
 *
 * Attempts to acquire the mutex lock without blocking. Returns immediately
 * whether the lock was acquired or not.
 *
 * @note This is the implementation function. Use mutex_trylock() macro instead,
 *       which includes debug tracking in debug builds.
 *
 * @ingroup platform
 */
PLATFORM_API int mutex_trylock_impl(mutex_t *mutex);

/**
 * @brief Unlock a mutex (implementation function)
 * @param mutex Pointer to mutex to unlock
 * @return 0 on success, non-zero on error
 *
 * @note This is the implementation function. Use mutex_unlock() macro instead,
 *       which includes debug tracking in debug builds.
 *
 * @ingroup platform
 */
PLATFORM_API int mutex_unlock_impl(mutex_t *mutex);

/**
 * @name Mutex Locking Macros
 * @{
 */

/**
 * @brief Lock a mutex (with debug tracking in debug builds)
 * @param mutex Pointer to mutex to lock
 *
 * Locks the mutex, blocking if necessary until the lock is acquired.
 *
 * @note In debug builds, this macro includes lock debugging if initialized.
 *       In release builds, calls the implementation directly for zero overhead.
 *
 * @ingroup platform
 */
#if !LIBPLATFORM_DEBUG_SYNC
#define mutex_lock(mutex) mutex_lock_impl(mutex)
#else
#define mutex_lock(mutex)                                                                                              \
  (debug_sync_is_initialized() ? debug_sync_mutex_lock(mutex, __FILE__, __LINE__, __func__) : mutex_lock_impl(mutex))
#endif

/**
 * @brief Try to lock a mutex without blocking (with debug tracking in debug builds)
 * @param mutex Pointer to mutex to try to lock
 * @return 0 if lock was acquired, non-zero if mutex was already locked
 *
 * @note In debug builds, this macro includes lock debugging if initialized.
 *       In release builds, calls the implementation directly for zero overhead.
 *
 * @ingroup platform
 */
#if !LIBPLATFORM_DEBUG_SYNC
#define mutex_trylock(mutex) mutex_trylock_impl(mutex)
#else
#define mutex_trylock(mutex)                                                                                           \
  (debug_sync_is_initialized() ? debug_sync_mutex_trylock(mutex, __FILE__, __LINE__, __func__)                         \
                               : mutex_trylock_impl(mutex))
#endif

/**
 * @brief Unlock a mutex (with debug tracking in debug builds)
 * @param mutex Pointer to mutex to unlock
 *
 * Unlocks the mutex. The mutex must be locked by the current thread.
 *
 * @note In debug builds, this macro includes lock debugging if initialized.
 *       In release builds, calls the implementation directly for zero overhead.
 *
 * @ingroup platform
 */
#if !LIBPLATFORM_DEBUG_SYNC
#define mutex_unlock(mutex) mutex_unlock_impl(mutex)
#else
#define mutex_unlock(mutex)                                                                                            \
  (debug_sync_is_initialized() ? debug_sync_mutex_unlock(mutex, __FILE__, __LINE__, __func__)                          \
                               : mutex_unlock_impl(mutex))
#endif

/** @} */ /* Mutex Locking Macros */

#ifdef __cplusplus
}
#endif

/** @} */ /* platform */
