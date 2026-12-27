/**
 * @file platform/posix/mutex.c
 * @ingroup platform
 * @brief 🔒 POSIX pthread mutex implementation for cross-platform synchronization
 */

#ifndef _WIN32

#include <libplatform/mutex.h>
#include <libplatform/named.h>
#ifdef LIBPLATFORM_STANDALONE
#define mutex_stack_push_pending(...) ((void)0)
#define mutex_stack_mark_locked(...) ((void)0)
#define mutex_stack_pop(...) ((void)0)
#else
#include <libplatform/debug/named.h>
#include <libplatform/debug/mutex.h>
#endif
#include <stddef.h>
#include <stddef.h>
#include <pthread.h>
#include <errno.h>

/**
 * @brief Initialize a mutex with a name
 * @param mutex Pointer to mutex structure to initialize
 * @param name Human-readable name for debugging
 * @return 0 on success, error code on failure
 */
int mutex_init(mutex_t *mutex, const char *name) {
  int err = pthread_mutex_init(&mutex->impl, NULL);
  if (err == 0) {
#if LIBPLATFORM_DEBUG_SYNC
    mutex->last_lock_time_ns = 0;
    mutex->last_unlock_time_ns = 0;
    mutex->currently_held_by_key = 0;
    mutex->lock_count = 0;
    mutex->unlock_count = 0;
    mutex->trylock_count = 0;
    mutex->trylock_success_count = 0;
#endif
    mutex->name = NAMED_REGISTER_MUTEX(mutex, name, NULL);
  }
  return err;
}

/**
 * @brief Destroy a mutex and free its resources
 * @param mutex Pointer to mutex to destroy
 * @return 0 on success, error code on failure
 */
int mutex_destroy(mutex_t *mutex) {
  NAMED_UNREGISTER(mutex);
  return pthread_mutex_destroy(&mutex->impl);
}

/**
 * @brief Lock a mutex (blocking) - implementation function
 * @param mutex Pointer to mutex to lock
 * @return 0 on success, error code on failure
 */
int mutex_lock_impl(mutex_t *mutex) {
  // Track lock attempt on stack
#if LIBPLATFORM_DEBUG_SYNC
  platform_mutex_stack_push_pending((uintptr_t)mutex, mutex->name);
#endif

  int err = pthread_mutex_lock(&mutex->impl);
  if (err == 0) {
    // Mark as successfully locked
#if LIBPLATFORM_DEBUG_SYNC
    platform_mutex_stack_mark_locked((uintptr_t)mutex);
#endif
    mutex_on_lock(mutex);
  } else {
    // Lock failed, remove from stack
#if LIBPLATFORM_DEBUG_SYNC
    platform_mutex_stack_pop((uintptr_t)mutex);
#endif
  }
  return err;
}

/**
 * @brief Try to lock a mutex without blocking - implementation function
 * @param mutex Pointer to mutex to try locking
 * @return 0 on success, EBUSY if already locked, other error code on failure
 */
int mutex_trylock_impl(mutex_t *mutex) {
#if LIBPLATFORM_DEBUG_SYNC
  // Track lock attempt on stack
#endif

  int err = pthread_mutex_trylock(&mutex->impl);
  if (err == 0) {
    // Mark as successfully locked
#if LIBPLATFORM_DEBUG_SYNC
    platform_mutex_stack_push_locked((uintptr_t)mutex, mutex->name);
#endif
    mutex_on_trylock(mutex, true);
  } else {
    // Lock failed, remove from stack
#if LIBPLATFORM_DEBUG_SYNC
#endif
    mutex_on_trylock(mutex, false);
  }
  return err;
}

/**
 * @brief Unlock a mutex - implementation function
 * @param mutex Pointer to mutex to unlock
 * @return 0 on success, error code on failure
 */
int mutex_unlock_impl(mutex_t *mutex) {
  mutex_on_unlock(mutex);
  int err = pthread_mutex_unlock(&mutex->impl);

  // Pop from lock stack after successful unlock
  if (err == 0) {
#if LIBPLATFORM_DEBUG_SYNC
    platform_mutex_stack_pop((uintptr_t)mutex);
#endif
  }

  return err;
}

#endif // !_WIN32
