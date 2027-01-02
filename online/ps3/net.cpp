// The network calls and the text conversion that the core uses and a PS3's libraries lack.
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>
#include <net/net.h>
#include <net/poll.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <SFML/Network/Socket.hpp>
#include <SFML/Network/SocketSelector.hpp>
#include <SFML/System/Err.hpp>
#include <SFML/System/Time.hpp>

extern "C" {
// ---- names of computers: IPv4 only
int getaddrinfo(const char* name, const char* service, const addrinfo* want, addrinfo** out) {
    struct Both { addrinfo info; sockaddr_in at; };
    in_addr a{}; if (!name) a.s_addr = want && want->ai_flags & 1 ? INADDR_ANY : htonl(INADDR_LOOPBACK);
    else if (!inet_aton(name, &a)) { static std::mutex one; std::lock_guard<std::mutex> lock(one); hostent* h = gethostbyname(name);
        if (!h || h->h_addrtype != AF_INET || !h->h_addr_list || !h->h_addr_list[0]) return -2; std::memcpy(&a, h->h_addr_list[0], 4); }
    if (want && want->ai_family == AF_INET6) return -2;
    Both* b = static_cast<Both*>(std::calloc(1, sizeof(Both))); if (!b) return -10;
    b->at.sin_len = sizeof(b->at); b->at.sin_family = AF_INET; b->at.sin_addr = a; b->at.sin_port = htons(service ? std::atoi(service) : 0);
    b->info.ai_family = AF_INET; b->info.ai_socktype = want ? want->ai_socktype : 0; b->info.ai_protocol = want ? want->ai_protocol : 0; b->info.ai_addrlen = sizeof(b->at); b->info.ai_addr = reinterpret_cast<sockaddr*>(&b->at);
    *out = &b->info; return 0;
}
void freeaddrinfo(addrinfo* a) { std::free(a); }
int getnameinfo(const sockaddr*, socklen_t, char*, socklen_t, char*, socklen_t, int) { return -2; }

// ---- one message in several pieces
ssize_t sendmsg(int s, const msghdr* m, int flags) {
    if (m->msg_iovlen == 1) return sendto(s, m->msg_iov[0].iov_base, m->msg_iov[0].iov_len, flags, static_cast<sockaddr*>(m->msg_name), m->msg_name ? m->msg_namelen : 0);
    uint8_t all[4608]; size_t n = 0;  // ENet's largest is 4096
    for (int i = 0; i < m->msg_iovlen; i++) { const iovec& v = m->msg_iov[i]; if (n + v.iov_len > sizeof all) { errno = EMSGSIZE; return -1; } std::memcpy(all + n, v.iov_base, v.iov_len); n += v.iov_len; }
    return sendto(s, all, n, flags, static_cast<sockaddr*>(m->msg_name), m->msg_name ? m->msg_namelen : 0);
}
ssize_t recvmsg(int s, msghdr* m, int flags) {
    if (m->msg_iovlen != 1) { errno = EINVAL; return -1; }
    socklen_t n = m->msg_namelen; const ssize_t r = recvfrom(s, m->msg_iov[0].iov_base, m->msg_iov[0].iov_len, flags, static_cast<sockaddr*>(m->msg_name), m->msg_name ? &n : nullptr);
    if (r >= 0 && m->msg_name) m->msg_namelen = n;
    m->msg_flags = 0; return r;
}

// ---- there is one process, and its files are told by whole paths
int pipe(int*) { errno = ENOSYS; return -1; }
int dup2(int, int) { errno = ENOSYS; return -1; }
long sysconf(int) { return 4096; }
int readlink(const char*, char*, size_t) { errno = EINVAL; return -1; }
void flockfile(FILE*) {}
void funlockfile(FILE*) {}
char* dirname(char* p) { char* e = p ? std::strrchr(p, '/') : nullptr; static char dot[] = "."; if (!e) return dot; if (e == p) p[1] = 0; else *e = 0; return p; }

// ---- text: UTF-8, UTF-16, the 4-byte letters of wchar_t, and of Shift-JIS the letters that a name tag can have
struct Conv { int from, to; };
static int kind(const char* n) { if (std::strstr(n, "16LE")) return 1; if (std::strstr(n, "16") || std::strstr(n, "UCS-2")) return 2; if (std::strstr(n, "32") || std::strstr(n, "WCHAR")) return 3; if (std::strstr(n, "JIS") || std::strstr(n, "932")) return 4; return std::strstr(n, "UTF-8") || std::strstr(n, "UTF8") ? 0 : 5; }
static const struct { uint16_t code, last; uint32_t letter; } JIS[] = {{0x8140, 0x8140, 0x3000}, {0x824F, 0x8258, 0xFF10}, {0x8260, 0x8279, 0xFF21}, {0x8281, 0x829A, 0xFF41}, {0x829F, 0x82F1, 0x3041}, {0x8340, 0x837E, 0x30A1}, {0x8380, 0x8396, 0x30E0},
    {0x8141, 0x8142, 0x3001}, {0x8143, 0x8143, 0xFF0C}, {0x8144, 0x8144, 0xFF0E}, {0x8145, 0x8145, 0x30FB}, {0x8146, 0x8147, 0xFF1A}, {0x8148, 0x8148, 0xFF1F}, {0x8149, 0x8149, 0xFF01}, {0x815B, 0x815B, 0x30FC}, {0x815E, 0x815E, 0xFF0F}, {0x8160, 0x8160, 0x301C},
    {0x8169, 0x816A, 0xFF08}, {0x817B, 0x817C, 0xFF0B}, {0x8181, 0x8181, 0xFF1D}, {0x8193, 0x8193, 0xFF05}, {0x8194, 0x8194, 0xFF03}, {0x8195, 0x8195, 0xFF06}, {0x8196, 0x8196, 0xFF0A}, {0x8197, 0x8197, 0xFF20}, {0x8190, 0x8190, 0xFF04}, {0x819A, 0x819A, 0x2605}, {0x8199, 0x8199, 0x2606}};
typedef Conv* iconv_t_;
void* iconv_open(const char* to, const char* from) { return new Conv{kind(from), kind(to)}; }
int iconv_close(void* c) { delete static_cast<Conv*>(c); return 0; }
size_t iconv(void* d, char** in, size_t* left, char** out, size_t* room) {
    const Conv c = *static_cast<Conv*>(d); if (!in || !*in) return 0;
    while (*left) {
        const uint8_t* p = reinterpret_cast<uint8_t*>(*in); uint32_t v = 0; size_t n = 1;
        auto need = [&](size_t k) { n = k; return *left >= k; };
        switch (c.from) {
        case 0: if (p[0] < 0x80) v = p[0]; else { const int k = p[0] >= 0xF0 ? 4 : p[0] >= 0xE0 ? 3 : 2; if (p[0] < 0xC2 || p[0] > 0xF4) { errno = EILSEQ; return size_t(-1); } if (!need(k)) { errno = EINVAL; return size_t(-1); }
            v = p[0] & (0x7F >> k); for (int i = 1; i < k; i++) { if ((p[i] & 0xC0) != 0x80) { errno = EILSEQ; return size_t(-1); } v = v << 6 | (p[i] & 0x3F); } } break;
        case 1: case 2: { auto u = [&](int i) { return uint32_t(c.from == 1 ? p[i] | p[i + 1] << 8 : p[i] << 8 | p[i + 1]); }; if (!need(2)) { errno = EINVAL; return size_t(-1); } v = u(0);
            if (v >= 0xD800 && v < 0xDC00) { if (!need(4)) { errno = EINVAL; return size_t(-1); } v = 0x10000 + ((v - 0xD800) << 10) + (u(2) - 0xDC00); } break; }
        case 3: if (!need(4)) { errno = EINVAL; return size_t(-1); } std::memcpy(&v, p, 4); break;
        case 4: if (p[0] < 0x80) v = p[0]; else if (p[0] >= 0xA1 && p[0] <= 0xDF) v = 0xFF61 + p[0] - 0xA1; else { if (!need(2)) { errno = EINVAL; return size_t(-1); } const uint32_t j = p[0] << 8 | p[1]; v = '?'; for (auto& r : JIS) if (j >= r.code && j <= r.last) v = r.letter + j - r.code; } break;
        default: v = p[0]; }
        uint8_t o[4]; size_t m = 0;
        switch (c.to) {
        case 0: if (v < 0x80) o[m++] = v; else if (v < 0x800) o[m++] = 0xC0 | v >> 6, o[m++] = 0x80 | (v & 63); else if (v < 0x10000) o[m++] = 0xE0 | v >> 12, o[m++] = 0x80 | (v >> 6 & 63), o[m++] = 0x80 | (v & 63);
            else o[m++] = 0xF0 | v >> 18, o[m++] = 0x80 | (v >> 12 & 63), o[m++] = 0x80 | (v >> 6 & 63), o[m++] = 0x80 | (v & 63); break;
        case 1: case 2: { auto put = [&](uint32_t u) { o[m++] = c.to == 1 ? u : u >> 8; o[m++] = c.to == 1 ? u >> 8 : u; }; if (v >= 0x10000) { put(0xD800 + ((v - 0x10000) >> 10)); put(0xDC00 + ((v - 0x10000) & 1023)); } else put(v); break; }
        case 3: std::memcpy(o, &v, m = 4); break;
        case 4: if (v < 0x80) o[m++] = v; else if (v >= 0xFF61 && v <= 0xFF9F) o[m++] = 0xA1 + v - 0xFF61; else { uint32_t j = 0x8148; for (auto& r : JIS) if (v >= r.letter && v <= r.letter + (r.last - r.code)) j = r.code + v - r.letter; o[m++] = j >> 8; o[m++] = j; } break;
        default: o[m++] = v < 256 ? v : '?'; }
        if (*room < m) { errno = E2BIG; return size_t(-1); }
        std::memcpy(*out, o, m); *out += m; *room -= m; *in += n; *left -= n;
    }
    return 0;
}
}

namespace sf {
std::ostream& err() { return std::cerr; }
// A PS3's sockets have numbers beyond what select() takes, so this waits with poll()
struct SocketSelector::SocketSelectorImpl { std::vector<pollfd> all; };
SocketSelector::SocketSelector() : m_impl(std::make_unique<SocketSelectorImpl>()) {}
SocketSelector::~SocketSelector() = default;
void SocketSelector::add(Socket& s) { remove(s); const auto h = s.getNativeHandle(); if (h >= 0) m_impl->all.push_back({h, POLLIN, 0}); }
void SocketSelector::remove(Socket& s) { const auto h = s.getNativeHandle(); std::erase_if(m_impl->all, [&](const pollfd& p) { return p.fd == h; }); }
void SocketSelector::clear() { m_impl->all.clear(); }
bool SocketSelector::wait(Time t) { for (auto& p : m_impl->all) p.revents = 0; return poll(m_impl->all.data(), m_impl->all.size(), t == Time::Zero ? -1 : int(t.asMilliseconds())) > 0; }
bool SocketSelector::isReady(Socket& s) const { const auto h = s.getNativeHandle(); for (auto& p : m_impl->all) if (p.fd == h) return p.revents & POLLIN; return false; }
}

// A player with several network adapters can choose the one a match goes out of. A PS3 has one.
#include "Common/NetworkAdapter.h"
namespace Common::NetworkAdapter {
std::optional<Adapter> Find(const std::string&) { return std::nullopt; }
bool SendFrom(NativeSocket, const Adapter&, bool) { return false; }
}
