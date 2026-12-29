// What compat/bits/gthr-default.h asks for, on the PS3's own calls, and the parts of the C++ library that need threads.
// A lock that nobody else holds costs no call. Nothing here keeps an order among those who wait.
#define private public  // the library's own thread state is made here
#include <thread>
#undef private
#include <condition_variable>
#include <cerrno>
#include <cstdlib>
#include <mutex>
#include <system_error>
#include <thread>
#include <sys/sem.h>
#include <sys/thread.h>
#include <sys/time.h>
#include <sys/systime.h>
#include <unistd.h>

#ifndef PS3_NET_PRIORITY
#define PS3_NET_PRIORITY 1100   // a small number goes first: the game's own threads do (1000 and about)
#endif
#define PS3_NET_STACK (256 * 1024)

namespace {
constexpr u64 NEVER = ~0ull;
u32 new_sem() { sys_sem_t s = 0; sys_sem_attr_t a = {}; a.attr_protocol = SYS_SEM_ATTR_PROTOCOL; a.attr_pshared = SYS_SEM_ATTR_PSHARED; if (sysSemCreate(&s, &a, 0, 0x7FFFFFFF)) abort(); return s; }
// waits for the semaphore, up to a time of the clock: false when that came first
bool wait(u32 s, const timespec* until) {
    for (;;) {
        u64 us = 0;  // 0: for good
        if (until) { timeval n; gettimeofday(&n, nullptr); const s64 left = (s64(until->tv_sec) - n.tv_sec) * 1000000 + until->tv_nsec / 1000 - n.tv_usec; if (left <= 0) return sysSemTryWait(s) == 0; us = u64(left); }
        if (!sysSemWait(s, us)) return true;
        if (!until) sysUsleep(100);
    }
}
u32 sem_of(__gthread_mutex_t* m) {
    u32 s = __atomic_load_n(&m->sem, __ATOMIC_ACQUIRE); if (s) return s;
    const u32 n = new_sem(); if (__atomic_compare_exchange_n(&m->sem, &s, n, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return n;
    sysSemDestroy(n); return s;
}
struct Waiter { Waiter* next; u32 sem; bool woken; };
__thread u32 t_sem;                       // what this thread sleeps on
__thread u64 t_id;
constexpr int KEYS = 16; __thread void* t_values[KEYS]; void (*s_ends[KEYS])(void*); int s_keys;
struct Start { void* (*f)(void*); void* a; };
void entry(void* p) {
    Start s = *static_cast<Start*>(p); std::free(p); s.f(s.a);
    for (int i = 0; i < KEYS; i++) if (void* v = t_values[i]) { t_values[i] = nullptr; if (s_ends[i]) s_ends[i](v); }
    if (t_sem) sysSemDestroy(t_sem);
    sysThreadExit(0);
}
}

extern "C" {
void ps3_mutex_wait(__gthread_mutex_t* m) { for (int i = 0; i < 40; i++) { if (!__gthread_mutex_trylock(m)) return; __asm__ volatile("or 27,27,27"); }
    const u32 s = sem_of(m); while (__atomic_exchange_n(&m->state, 2, __ATOMIC_ACQUIRE)) wait(s, nullptr); }
int ps3_mutex_timed(__gthread_mutex_t* m, const __gthread_time_t* t) { const u32 s = sem_of(m); while (__atomic_exchange_n(&m->state, 2, __ATOMIC_ACQUIRE)) if (!wait(s, t)) return ETIMEDOUT; return 0; }
void ps3_mutex_wake(__gthread_mutex_t* m) { sysSemPost(sem_of(m), 1); }
int ps3_mutex_destroy(__gthread_mutex_t* m) { if (m->sem) { sysSemDestroy(m->sem); m->sem = 0; } return 0; }

int ps3_cond_wait(__gthread_cond_t* c, __gthread_mutex_t* m, __gthread_recursive_mutex_t* r, const __gthread_time_t* until) {
    if (!t_sem) t_sem = new_sem();
    Waiter w{nullptr, t_sem, false}; int depth = 0;
    __gthread_mutex_lock(&c->m); (c->last ? static_cast<Waiter*>(c->last)->next : reinterpret_cast<Waiter*&>(c->first)) = &w; c->last = &w; __gthread_mutex_unlock(&c->m);
    if (r) { depth = r->depth; r->depth = 1; __gthread_recursive_mutex_unlock(r); } else __gthread_mutex_unlock(m);
    int rc = 0;
    if (!wait(w.sem, until)) {   // too late: off the list, unless somebody has just taken us from it
        __gthread_mutex_lock(&c->m);
        if (!w.woken) { Waiter* before = nullptr; for (Waiter* q = static_cast<Waiter*>(c->first); q != &w; q = q->next) before = q;
            (before ? before->next : reinterpret_cast<Waiter*&>(c->first)) = w.next; if (c->last == &w) c->last = before; rc = ETIMEDOUT; }
        __gthread_mutex_unlock(&c->m);
        if (!rc) wait(w.sem, nullptr);
    }
    if (r) { __gthread_recursive_mutex_lock(r); r->depth = depth; } else __gthread_mutex_lock(m);
    return rc;
}
int ps3_cond_wake(__gthread_cond_t* c, int all) {
    if (!__atomic_load_n(&c->first, __ATOMIC_ACQUIRE)) return 0;
    __gthread_mutex_lock(&c->m);
    do { Waiter* w = static_cast<Waiter*>(c->first); if (!w) break; c->first = w->next; if (!w->next) c->last = nullptr; const u32 s = w->sem; w->woken = true; sysSemPost(s, 1); } while (all);  // *w may be gone once it is posted
    __gthread_mutex_unlock(&c->m); return 0;
}
int ps3_once(__gthread_once_t* o, void (*f)(void)) { int n = 0;
    if (__atomic_compare_exchange_n(o, &n, 1, false, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)) { f(); __atomic_store_n(o, 2, __ATOMIC_RELEASE); return 0; }
    while (__atomic_load_n(o, __ATOMIC_ACQUIRE) != 2) sysUsleep(50);
    return 0; }
__gthread_t ps3_self(void) { if (!t_id) { sys_ppu_thread_t t = 0; sysThreadGetId(&t); t_id = t; } return t_id; }
int ps3_join(__gthread_t t, void**) { u64 v; return sysThreadJoin(t, &v) ? EINVAL : 0; }
int ps3_detach(__gthread_t t) { return sysThreadDetach(t) ? EINVAL : 0; }
int ps3_yield(void) { sysThreadYield(); return 0; }
int ps3_thread(__gthread_t* t, void* (*f)(void*), void* a) {
    Start* s = static_cast<Start*>(std::malloc(sizeof(Start))); if (!s) return EAGAIN; *s = {f, a}; sys_ppu_thread_t id = 0; static char name[] = "net";
    if (sysThreadCreate(&id, entry, s, PS3_NET_PRIORITY, PS3_NET_STACK, THREAD_JOINABLE, name)) { std::free(s); return EAGAIN; }
    *t = id; return 0; }
int ps3_key(__gthread_key_t* k, void (*d)(void*)) { const int n = __atomic_fetch_add(&s_keys, 1, __ATOMIC_ACQ_REL); if (n >= KEYS) return EAGAIN; s_ends[n] = d; *k = unsigned(n); return 0; }
void* ps3_get(__gthread_key_t k) { return t_values[k]; }
int ps3_set(__gthread_key_t k, const void* p) { t_values[k] = const_cast<void*>(p); return 0; }
}

namespace std {
thread::_State::~_State() = default;
static void* run(void* p) { thread::_State_ptr s{static_cast<thread::_State*>(p)}; s->_M_run(); return nullptr; }
void thread::_M_start_thread(_State_ptr s, void (*)()) { if (int e = __gthread_create(&_M_id._M_thread, run, s.get())) __throw_system_error(e); s.release(); }
void thread::join() { int e = EINVAL; if (_M_id != id()) e = __gthread_join(_M_id._M_thread, nullptr); if (e) __throw_system_error(e); _M_id = id(); }
void thread::detach() { int e = EINVAL; if (_M_id != id()) e = __gthread_detach(_M_id._M_thread); if (e) __throw_system_error(e); _M_id = id(); }
unsigned thread::hardware_concurrency() noexcept { return 2; }
void this_thread::__sleep_for(chrono::seconds s, chrono::nanoseconds n) { sysUsleep(u64(s.count()) * 1000000 + u64(n.count() + 999) / 1000); }
condition_variable::condition_variable() noexcept = default;
condition_variable::~condition_variable() noexcept = default;
void condition_variable::wait(unique_lock<mutex>& l) { _M_cond.wait(*l.mutex()); }
void condition_variable::notify_one() noexcept { _M_cond.notify_one(); }
void condition_variable::notify_all() noexcept { _M_cond.notify_all(); }
#ifdef _GLIBCXX_HAVE_TLS
__thread void* __once_callable; __thread void (*__once_call)();
#else
void* __once_callable; void (*__once_call)();
#endif
extern "C" void __once_proxy() { __once_call(); }
}
