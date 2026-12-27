#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <libplatform/atomic.h>
#include <libplatform/cond.h>
#include <libplatform/mutex.h>
#include <libplatform/rwlock.h>

#ifdef LIBPLATFORM_TEST_EXPECT_CONSUMER_NDEBUG
#  if LIBPLATFORM_TEST_EXPECT_CONSUMER_NDEBUG == 0
#    ifdef NDEBUG
#      error "Expected Debug consumer without NDEBUG against Release libplatform"
#    endif
static_assert(LIBPLATFORM_DEBUG_SYNC == 0,
              "Release libplatform must freeze LIBPLATFORM_DEBUG_SYNC=0 for Debug consumers");
#  else
#    ifndef NDEBUG
#      error "Expected Release consumer with NDEBUG against Debug libplatform"
#    endif
static_assert(LIBPLATFORM_DEBUG_SYNC == 1,
              "Debug libplatform must freeze LIBPLATFORM_DEBUG_SYNC=1 for Release consumers");
#  endif
#endif

namespace {

constexpr uint64_t kGuardMagic = 0xDEADBEEFCAFEBABEULL;

struct AdjacentMutexes {
  mutex_t first;
  mutex_t second;
};

struct StaticMutexLayout {
  mutex_t mutex;
  volatile int initialized;
};

struct MutexFollowedByPid {
  mutex_t mutex;
  uint64_t pad0;
  uint64_t pad1;
  int sentinel_pid;
};

struct AdjacentRwlock {
  rwlock_t lock;
  uint64_t guard;
};

struct AdjacentCond {
  cond_t cond;
  uint64_t guard;
};

struct AdjacentAtomic {
  atomic_t value;
  uint64_t guard;
};

struct AdjacentAtomicPtr {
  atomic_ptr_t ptr;
  uint64_t guard;
};

} // namespace

TEST_CASE("mutex operations preserve adjacent struct fields across NDEBUG ABI") {
  AdjacentMutexes adj = {};
  REQUIRE(mutex_init(&adj.first, "first") == 0);
  REQUIRE(mutex_init(&adj.second, "second") == 0);
  for (int i = 0; i < 8; ++i) {
    REQUIRE(mutex_lock(&adj.first) == 0);
    REQUIRE(mutex_unlock(&adj.first) == 0);
  }
  REQUIRE(mutex_destroy(&adj.second) == 0);
  REQUIRE(mutex_destroy(&adj.first) == 0);

  StaticMutexLayout sm = {};
  sm.initialized = 2;
  REQUIRE(mutex_init(&sm.mutex, "static_like") == 0);
  REQUIRE(mutex_lock(&sm.mutex) == 0);
  REQUIRE(sm.initialized == 2);
  REQUIRE(mutex_unlock(&sm.mutex) == 0);
  REQUIRE(sm.initialized == 2);
  REQUIRE(mutex_destroy(&sm.mutex) == 0);

  MutexFollowedByPid mp = {};
  mp.pad0 = 1;
  mp.pad1 = 2;
  mp.sentinel_pid = -1;
  REQUIRE(mutex_init(&mp.mutex, "colorscheme_like") == 0);
  REQUIRE(mutex_lock(&mp.mutex) == 0);
  REQUIRE(mutex_unlock(&mp.mutex) == 0);
  REQUIRE(mp.pad0 == 1);
  REQUIRE(mp.pad1 == 2);
  REQUIRE(mp.sentinel_pid == -1);
  REQUIRE(mutex_destroy(&mp.mutex) == 0);
}

TEST_CASE("rwlock, cond, and atomic operations preserve adjacent struct fields across NDEBUG ABI") {
  AdjacentRwlock arw = {};
  arw.guard = kGuardMagic;
  REQUIRE(rwlock_init(&arw.lock, "rwlock_abi") == 0);
  REQUIRE(rwlock_rdlock(&arw.lock) == 0);
  REQUIRE(rwlock_rdunlock(&arw.lock) == 0);
  REQUIRE(rwlock_wrlock(&arw.lock) == 0);
  REQUIRE(rwlock_wrunlock(&arw.lock) == 0);
  REQUIRE(arw.guard == kGuardMagic);
  REQUIRE(rwlock_destroy(&arw.lock) == 0);

  AdjacentCond ac = {};
  ac.guard = kGuardMagic;
  REQUIRE(cond_init(&ac.cond, "cond_abi") == 0);
  REQUIRE(cond_signal(&ac.cond) == 0);
  REQUIRE(cond_broadcast(&ac.cond) == 0);
  REQUIRE(ac.guard == kGuardMagic);
  REQUIRE(cond_destroy(&ac.cond) == 0);

  AdjacentAtomic aa = {};
  aa.guard = kGuardMagic;
  atomic_store_u64(&aa.value, 42);
  REQUIRE(atomic_load_u64(&aa.value) == 42);
  REQUIRE(aa.guard == kGuardMagic);

  int target = 7;
  AdjacentAtomicPtr aap = {};
  aap.guard = kGuardMagic;
  atomic_ptr_store(&aap.ptr, &target);
  REQUIRE(atomic_ptr_load(&aap.ptr) == &target);
  REQUIRE(aap.guard == kGuardMagic);
}
