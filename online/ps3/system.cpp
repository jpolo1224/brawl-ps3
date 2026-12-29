// The rest of what the core asks of a computer: clocks, a name, and Dolphin's Common/Thread.cpp for a PS3.
#include <cstring>
#include <sys/systime.h>
#include <sys/thread.h>
#include "Common/Thread.h"
#undef clock_gettime
extern "C" int ps3_clock(int id, timespec* t) {
    if (id == CLOCK_REALTIME) { timeval n; gettimeofday(&n, nullptr); t->tv_sec = n.tv_sec; t->tv_nsec = n.tv_usec * 1000; return 0; }
    u64 v; do __asm__ volatile("mftb %0" : "=r"(v)); while (!u32(v));  // the low half reads as 0 now and then on a real console
    constexpr u64 HZ = 79800000; t->tv_sec = time_t(v / HZ); t->tv_nsec = long(v % HZ * 1000000000ull / HZ); return 0;
}
extern "C" int ps3_hostname(char* to, unsigned long room) { if (room) { std::strncpy(to, "ps3", room); to[room - 1] = 0; } return 0; }
namespace Common {
int CurrentThreadId() { sys_ppu_thread_t t = 0; sysThreadGetId(&t); return int(t); }
void SetThreadAffinity(std::thread::native_handle_type, u32) {}
void SetCurrentThreadAffinity(u32) {}
void SleepCurrentThread(int ms) { sysUsleep(u64(ms) * 1000); }
void SwitchCurrentThread() { sysThreadYield(); }
void SetCurrentThreadName(const char* name) { sys_ppu_thread_t t = 0; sysThreadGetId(&t); sysThreadRename(t, name); }
void SetCurrentThreadBackgroundPriority() { sys_ppu_thread_t t = 0; sysThreadGetId(&t); sysThreadSetPriority(t, 2000); }
std::tuple<void*, size_t> GetCurrentThreadStack() { sys_ppu_thread_stack_t s{}; sysThreadGetStackInformation(&s); return {reinterpret_cast<void*>(u64(u32(u64(s.addr)))), s.size}; }
}

// What the C library of the toolkit leaves out
#include <sys/file.h>
#include <sys/types.h>
extern "C" {
int chmod(const char*, mode_t) { return 0; }
int dup(int) { return -1; }
int fsync(int fd) { return sysLv2FsFsync(fd) ? -1 : 0; }
int ftruncate(int fd, off_t n) { return sysLv2FsFtruncate(fd, n) ? -1 : 0; }
}
