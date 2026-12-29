// The threads of the C++ library, for a PS3 (ps3/threads.cpp). The toolkit's own C++ library is made without any.
#pragma once
#define __GTHREADS 1
#define __GTHREADS_CXX0X 1
#define __GTHREAD_HAS_COND 1
#include <time.h>
typedef unsigned long long __gthread_t;
typedef unsigned __gthread_key_t;
typedef int __gthread_once_t;
typedef struct { int state; unsigned sem; } __gthread_mutex_t;                                     // 0 free, 1 taken, 2 taken and waited for
typedef struct { __gthread_mutex_t m; unsigned long long owner; int depth; } __gthread_recursive_mutex_t;
typedef struct { __gthread_mutex_t m; void *first, *last; } __gthread_cond_t;
typedef struct timespec __gthread_time_t;
#define __GTHREAD_ONCE_INIT 0
#define __GTHREAD_MUTEX_INIT {0, 0}
#define __GTHREAD_RECURSIVE_MUTEX_INIT {{0, 0}, 0, 0}
#define __GTHREAD_COND_INIT {{0, 0}, 0, 0}
#ifdef __cplusplus
extern "C" {
#endif
int ps3_mutex_destroy(__gthread_mutex_t*); void ps3_mutex_wait(__gthread_mutex_t*); void ps3_mutex_wake(__gthread_mutex_t*); int ps3_mutex_timed(__gthread_mutex_t*, const __gthread_time_t*);
int ps3_cond_wait(__gthread_cond_t*, __gthread_mutex_t*, __gthread_recursive_mutex_t*, const __gthread_time_t*); int ps3_cond_wake(__gthread_cond_t*, int all);
int ps3_once(__gthread_once_t*, void (*)(void)); __gthread_t ps3_self(void); int ps3_join(__gthread_t, void**); int ps3_detach(__gthread_t); int ps3_yield(void);
int ps3_thread(__gthread_t*, void* (*)(void*), void*);
int ps3_key(__gthread_key_t*, void (*)(void*)); void* ps3_get(__gthread_key_t); int ps3_set(__gthread_key_t, const void*);
#ifdef __cplusplus
}
#endif
#define G static inline __attribute__((unused, always_inline))
G int __gthread_active_p(void) { return 1; }
G int __gthread_create(__gthread_t* t, void* (*f)(void*), void* a) { return ps3_thread(t, f, a); }
G int __gthread_join(__gthread_t t, void** r) { return ps3_join(t, r); }
G int __gthread_detach(__gthread_t t) { return ps3_detach(t); }
G int __gthread_equal(__gthread_t a, __gthread_t b) { return a == b; }
G __gthread_t __gthread_self(void) { return ps3_self(); }
G int __gthread_yield(void) { return ps3_yield(); }
G int __gthread_once(__gthread_once_t* o, void (*f)(void)) { return __atomic_load_n(o, __ATOMIC_ACQUIRE) == 2 ? 0 : ps3_once(o, f); }
G int __gthread_key_create(__gthread_key_t* k, void (*d)(void*)) { return ps3_key(k, d); }
G int __gthread_key_delete(__gthread_key_t k) { return 0; }
G void* __gthread_getspecific(__gthread_key_t k) { return ps3_get(k); }
G int __gthread_setspecific(__gthread_key_t k, const void* p) { return ps3_set(k, p); }
G void __gthread_mutex_init_function(__gthread_mutex_t* m) { m->state = 0; m->sem = 0; }
G int __gthread_mutex_destroy(__gthread_mutex_t* m) { return ps3_mutex_destroy(m); }
G int __gthread_mutex_trylock(__gthread_mutex_t* m) { int n = 0; return !__atomic_compare_exchange_n(&m->state, &n, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED); }
G int __gthread_mutex_lock(__gthread_mutex_t* m) { if (__gthread_mutex_trylock(m)) ps3_mutex_wait(m); return 0; }
G int __gthread_mutex_timedlock(__gthread_mutex_t* m, const __gthread_time_t* t) { return __gthread_mutex_trylock(m) ? ps3_mutex_timed(m, t) : 0; }
G int __gthread_mutex_unlock(__gthread_mutex_t* m) { if (__atomic_exchange_n(&m->state, 0, __ATOMIC_RELEASE) == 2) ps3_mutex_wake(m); return 0; }
G void __gthread_recursive_mutex_init_function(__gthread_recursive_mutex_t* m) { __gthread_mutex_init_function(&m->m); m->owner = 0; m->depth = 0; }
G int __gthread_recursive_mutex_destroy(__gthread_recursive_mutex_t* m) { return ps3_mutex_destroy(&m->m); }
#define PS3_AGAIN(m) const __gthread_t me = ps3_self(); if (__atomic_load_n(&m->owner, __ATOMIC_RELAXED) == me) { m->depth++; return 0; }
#define PS3_MINE(m) __atomic_store_n(&m->owner, me, __ATOMIC_RELAXED); m->depth = 1; return 0
G int __gthread_recursive_mutex_lock(__gthread_recursive_mutex_t* m) { PS3_AGAIN(m) __gthread_mutex_lock(&m->m); PS3_MINE(m); }
G int __gthread_recursive_mutex_trylock(__gthread_recursive_mutex_t* m) { PS3_AGAIN(m) if (__gthread_mutex_trylock(&m->m)) return 1; PS3_MINE(m); }
G int __gthread_recursive_mutex_timedlock(__gthread_recursive_mutex_t* m, const __gthread_time_t* t) { PS3_AGAIN(m) if (__gthread_mutex_timedlock(&m->m, t)) return 1; PS3_MINE(m); }
G int __gthread_recursive_mutex_unlock(__gthread_recursive_mutex_t* m) { if (--m->depth) return 0; __atomic_store_n(&m->owner, 0ull, __ATOMIC_RELAXED); return __gthread_mutex_unlock(&m->m); }
G void __gthread_cond_init_function(__gthread_cond_t* c) { __gthread_mutex_init_function(&c->m); c->first = c->last = 0; }
G int __gthread_cond_broadcast(__gthread_cond_t* c) { return ps3_cond_wake(c, 1); }
G int __gthread_cond_signal(__gthread_cond_t* c) { return ps3_cond_wake(c, 0); }
G int __gthread_cond_wait(__gthread_cond_t* c, __gthread_mutex_t* m) { return ps3_cond_wait(c, m, 0, 0); }
G int __gthread_cond_timedwait(__gthread_cond_t* c, __gthread_mutex_t* m, const __gthread_time_t* t) { return ps3_cond_wait(c, m, 0, t); }
G int __gthread_cond_wait_recursive(__gthread_cond_t* c, __gthread_recursive_mutex_t* m) { return ps3_cond_wait(c, 0, m, 0); }
G int __gthread_cond_destroy(__gthread_cond_t* c) { return ps3_mutex_destroy(&c->m); }
#undef G
#undef PS3_AGAIN
#undef PS3_MINE
