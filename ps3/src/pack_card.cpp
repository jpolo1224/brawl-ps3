// The pack's memory card. The game reads one through a file system of its own (the FA... functions, 803EBE20 on), and that
// through a driver for the Wii's slot. Here those functions are ours, over the folder "pack" beside the program. A card does
// not tell large letters from small ones, a PS3's disk does: so every name is looked up in a list made at the start, which
// also answers at once what is not there, and the game asks that for every file it opens.
#include "ps3_runtime.h"
#include "menu.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <map>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#define CARD PS3_USRDIR "/pack"
extern "C" void dirty_mark(uint32_t, uint32_t);
namespace {
struct Entry { std::string name; uint32_t size; bool folder; };  // name: as on the disk, from the card's root
std::map<std::string, Entry> s_card;                               // by its name in small letters
struct Open { FILE* f = nullptr; std::string key; bool writes = false; } s_open[32];
struct Search { std::vector<std::string> names; size_t next = 0; }; std::map<uint32_t, Search> s_search;
uint32_t s_error; uint64_t s_bytes, s_time; unsigned s_reads;
// What a file is known by to the game. A list's code looks for the size in it itself: at 612 from what the third word points to
constexpr uint32_t HANDLE = 0x80002C00u, SIZES = 0x80002E00u;

std::string text(uint32_t a) { return inRam(a, 1) ? std::string(reinterpret_cast<const char*>(ram(a)), strnlen(reinterpret_cast<const char*>(ram(a)), 512)) : std::string(); }
// "A:/x//y/" is "/x/y"
std::string clean(std::string p) {
    if (p.size() > 1 && p[1] == ':') p.erase(0, 2);
    std::string o; for (char c : p) { if (c == '\\') c = '/'; if (c == '/' && !o.empty() && o.back() == '/') continue; if (o.empty() && c != '/') o = "/"; o += c; }
    while (o.size() > 1 && o.back() == '/') o.pop_back(); return o;
}
std::string key(std::string p) { for (char& c : p) if (c >= 'A' && c <= 'Z') c = char(c + 32); return p; }
// Where a new one goes: beside what is there already
std::string placed(const std::string& p) {
    const size_t q = p.rfind('/'); if (q == std::string::npos || !q) return p;
    const auto d = s_card.find(key(p.substr(0, q))); return (d == s_card.end() ? p.substr(0, q) : d->second.name) + p.substr(q);
}
void look(const std::string& at_) {
    std::vector<std::string> in; DIR* d = opendir((CARD + at_).c_str()); if (!d) return;
    while (dirent* e = readdir(d)) if (e->d_name[0] != '.') in.push_back(e->d_name);
    closedir(d);
    for (auto& n : in) { const std::string p = at_ + "/" + n; struct stat st; if (stat((CARD + p).c_str(), &st)) continue; const bool dir = S_ISDIR(st.st_mode); s_card[key(p)] = {p, uint32_t(st.st_size), dir}; if (dir) look(p); }
}
int32_t fails(uint32_t e) { s_error = e; return -1; }
Open* open_(uint32_t h) { const uint32_t i = (h - HANDLE) / 16; return i < 32 && !(h & 15) && s_open[i].f ? &s_open[i] : nullptr; }
int32_t search(uint32_t dta) {
    auto s = s_search.find(dta); if (s == s_search.end()) return fails(2);
    if (s->second.next >= s->second.names.size()) { s_search.erase(s); return fails(2); }
    const Entry& e = s_card[s->second.names[s->second.next++]]; const std::string n = e.name.substr(e.name.rfind('/') + 1);
    at<uint8_t>(dta + 557) = 0; std::memcpy(ram(dta + 570), n.c_str(), std::min<size_t>(n.size() + 1, 256)); at<uint8_t>(dta + 570 + 255) = 0; s_error = 0; return 0;
}
bool like(const char* n, const char* m) { for (; *m; m++, n++) { if (*m == '*') { while (*m == '*') m++; if (!*m) return true; for (; *n; n++) if (like(n, m)) return true; return false; } if (!*n || (*m != '?' && *m != *n)) return false; } return !*n; }
}
void pack_card_start() {
    const uint64_t t = ticks(); look(""); unsigned files = 0; uint64_t bytes = 0; for (auto& e : s_card) if (!e.second.folder) files++, bytes += e.second.size;
    ps3_log("[card] %u files, %llu bytes, listed in %.2f s\n", files, (unsigned long long)bytes, double(ticks() - t) / double(TICKS));
}
// A file by the end of its name, wherever on the card
FILE* pack_card_file(const char* name) {
    const size_t n = std::strlen(name); for (auto& e : s_card) if (!e.second.folder && e.first.size() >= n && !e.first.compare(e.first.size() - n, n, name)) return fopen((CARD + e.second.name).c_str(), "rb");
    return nullptr;
}
// Puts a file beside another one, unless it is there and the same
bool pack_card_put(const char* beside, const char* name, const std::vector<uint8_t>& data) {
    const uint32_t size = uint32_t(data.size());
    const size_t n = std::strlen(beside); std::string at_;
    for (auto& e : s_card) if (!e.second.folder && e.first.size() >= n && !e.first.compare(e.first.size() - n, n, beside)) { at_ = e.second.name.substr(0, e.second.name.rfind('/')); break; }
    const std::string p = at_ + name, on = CARD + p; std::vector<uint8_t> is(size + 1);
    if (FILE* f = fopen(on.c_str(), "rb")) { const bool same = fread(is.data(), 1, size + 1, f) == size && !std::memcmp(is.data(), data.data(), size); fclose(f); if (same) return true; }
    FILE* f = fopen(on.c_str(), "wb"); if (!f) return false;
    const bool whole = fwrite(data.data(), 1, size, f) == size; if (fclose(f) || !whole) { remove(on.c_str()); return false; }
    s_card[key(p)] = {p, size, false}; ps3_log("[card] %s made, %u bytes\n", p.c_str(), unsigned(size)); return true;
}
GAME_FUNCTION(0x803EC154, CardStart) { c.gpr[3] = 0; return false; }
GAME_FUNCTION(0x803EBFCC, CardSetUp) { c.gpr[3] = 0; return false; }
GAME_FUNCTION(0x803EC094, CardThere) { c.gpr[3] = 1; return false; }
GAME_FUNCTION(0x803EBC54, CardAttach) { at<uint8_t>(c.gpr[6] + 9) |= 0x10; c.gpr[3] = 0; return false; }  // there is one in the slot
GAME_FUNCTION(0x803EC0F8, CardMount) { c.gpr[3] = 0; return false; }
GAME_FUNCTION(0x803EC22C, CardLetGo) { c.gpr[3] = 0; return false; }
GAME_FUNCTION(0x803EBE4C, CardError) { c.gpr[3] = s_error; return false; }
GAME_FUNCTION(0x803EBEB8, CardOpen) {
    const std::string p = clean(text(c.gpr[3])), k = key(p), mode = text(c.gpr[4]); const bool writes = mode.find_first_of("wa+") != std::string::npos; c.gpr[3] = 0;
    auto e = s_card.find(k); if (e != s_card.end() && e->second.folder) { s_error = 2; return false; }
    if (e == s_card.end() && (mode.empty() || mode[0] == 'r')) { s_error = 2; return false; }
    for (uint32_t i = 0; i < 32; i++) if (!s_open[i].f) {
        const std::string name = e == s_card.end() ? placed(p) : e->second.name; FILE* f = fopen((CARD + name).c_str(), mode[0] == 'w' ? (mode.find('+') != std::string::npos ? "w+b" : "wb") : mode[0] == 'a' ? "ab" : writes ? "r+b" : "rb");
        if (!f) { ps3_log("[card] cannot open %s\n", name.c_str()); s_error = 2; return false; }
        setvbuf(f, nullptr, _IONBF, 0); if (e == s_card.end()) s_card[k] = {name, 0, false};
        s_open[i] = {f, k, writes}; const uint32_t h = c.gpr[3] = HANDLE + 16 * i; at(h) = at(h + 4) = at(h + 12) = 0; at(h + 8) = SIZES + 4 * i - 612; at(SIZES + 4 * i) = s_card[k].size; s_error = 0;
        static unsigned said; if (said++ < 400) ps3_log("[card] %s s: %s\n", ps3_seconds(), name.c_str());
        return false;
    }
    ps3_log("[card] too many open files\n"); s_error = 24; return false;
}
GAME_FUNCTION(0x803EBE8C, CardClose) {
    Open* o = open_(c.gpr[3]); if (!o) { c.gpr[3] = fails(9); return false; }
    if (o->writes) { fseek(o->f, 0, SEEK_END); s_card[o->key].size = uint32_t(ftell(o->f)); }
    fclose(o->f); *o = {}; c.gpr[3] = 0; return false;
}
// debug/broken.txt: a file of this name stops being readable in its middle, and with a 1 behind the name only once: for tests
size_t readsUp(Open& o, void* to, size_t n) {
    static int asks = -1; static char name[128]; static int times; if (asks < 0) { asks = 0; times = 1 << 30; if (FILE* f = fopen(PS3_USRDIR "/debug/broken.txt", "r")) { asks = fscanf(f, "%127s %d", name, &times) >= 1; fclose(f); } }
    if (asks && times > 0 && o.key.size() >= std::strlen(name) && !o.key.compare(o.key.size() - std::strlen(name), std::string::npos, name)) {
        const long half = long(s_card[o.key].size / 2), from = ftell(o.f); if (from + long(n) > half) { times--; return from < half ? fread(to, 1, size_t(half - from), o.f) : 0; }
    }
    return fread(to, 1, n, o.f);
}
// A read that ended early. The end of the file is no fault; before it the disk could not read on: the file is opened anew and
// read from there, four times. Without the rest the game mostly falls over, so whoever plays is told which file it is.
size_t again(Open& o, void* to, size_t n, size_t got) {
    int e = errno; const Entry& in = s_card[o.key]; const long from = ftell(o.f) - long(got); const size_t whole = from < 0 || uint32_t(from) >= in.size ? 0 : std::min<size_t>(n, in.size - uint32_t(from));
    if (from >= 0 && got >= whole) { static unsigned said; if (got < n && said++ < 20) ps3_log("[card] %s ends at %u: %u asked for at %ld, %u there\n", in.name.c_str(), unsigned(in.size), unsigned(n), from, unsigned(got)); return got; }
    if (from < 0) { ps3_log("[card] %s: lost its place, error %d\n", in.name.c_str(), e); return got; }
    const size_t first = got; unsigned tries = 0;
    while (got < whole && tries < 4) {
        tries++; usleep(100000 * tries); FILE* f = fopen((CARD + in.name).c_str(), "rb"); if (!f) { e = errno; continue; }
        setvbuf(f, nullptr, _IONBF, 0); fclose(o.f); o.f = f; if (fseek(f, from + long(got), SEEK_SET)) { e = errno; continue; }
        while (got < whole) { errno = 0; const size_t k = readsUp(o, static_cast<uint8_t*>(to) + got, std::min<size_t>(whole - got, 65536)); if (!k) { e = errno; break; } got += k; }
    }
    ps3_log("[card] %s, %u bytes: at %ld wanted %u, came %u, after %u more tries %u, error %d\n", in.name.c_str(), unsigned(in.size), from, unsigned(whole), unsigned(first), tries, unsigned(got), e);
    static bool told; if (got < whole && !told) {
        told = true; const std::string says = "This Project + file is damaged or cannot be read:\n\n" + in.name + "\n\nPlease copy Project + to your PS3 again. The game may close now.";
        if (menu_tell(says.c_str())) for (int i = 0; i < 600 && menu_asking; i++) usleep(100000);   // a minute at the most
    }
    return got;
}
GAME_FUNCTION(0x803EBEE4, CardRead) {
    const uint32_t to = c.gpr[3], size = c.gpr[4], count = c.gpr[5]; Open* o = open_(c.gpr[6]); const uint64_t n = uint64_t(size) * count; c.gpr[3] = 0;
    if (!o || !n || n > 0x4000000u || !inRam(to, uint32_t(n))) { if (n) { s_error = 9; ps3_log("[card] a read that cannot be: %08x, %u times %u\n", unsigned(to), unsigned(size), unsigned(count)); } return false; }
    note_file(to, uint32_t(n)); const uint64_t t = ticks(); size_t got = readsUp(*o, ram(to), size_t(n)); if (got < n && !o->writes) got = again(*o, ram(to), size_t(n), got); dirty_mark(to, uint32_t(got)); pack_was_read(to, uint32_t(got)); pad_file_came(to, uint32_t(got));
    const uint64_t took = ticks() - t; s_time += took; s_bytes += got; if (++s_reads % 500 == 0) ps3_log("[card] %u reads, %llu KB, %.2f ms each\n", s_reads, (unsigned long long)(s_bytes >> 10), double(s_time) / s_reads / 79800.0);
    c.gpr[3] = uint32_t(got / size); return false;
}
GAME_FUNCTION(0x803EBF98, CardWrite) {
    const uint32_t from = c.gpr[3], size = c.gpr[4], count = c.gpr[5]; Open* o = open_(c.gpr[6]); const uint64_t n = uint64_t(size) * count; c.gpr[3] = 0;
    if (!o || !n || !inRam(from, uint32_t(n))) return false;
    c.gpr[3] = uint32_t(fwrite(ram(from), 1, size_t(n), o->f) / size); return false;
}
GAME_FUNCTION(0x803EBEE8, CardSeek) { Open* o = open_(c.gpr[3]); c.gpr[3] = o && !fseek(o->f, long(int32_t(c.gpr[4])), int(c.gpr[5])) ? 0 : fails(22); return false; }
GAME_FUNCTION(0x803EBF6C, CardStat) {
    auto e = s_card.find(key(clean(text(c.gpr[3])))); if (e == s_card.end()) { c.gpr[3] = fails(2); return false; }
    at(c.gpr[4]) = e->second.size; c.gpr[3] = 0; s_error = 0; return false;
}
GAME_FUNCTION(0x803EBF14, CardFirst) {
    const std::string p = key(clean(text(c.gpr[3]))); const uint32_t dta = c.gpr[5]; const size_t q = p.rfind('/'); std::string in = p.substr(0, q + 1), m = p.substr(q + 1); if (m == "*.*") m = "*";
    Search s; for (auto e = s_card.lower_bound(in); e != s_card.end() && !e->first.compare(0, in.size(), in); ++e) if (!e->second.folder && e->first.find('/', in.size()) == std::string::npos && like(e->first.c_str() + in.size(), m.c_str())) s.names.push_back(e->first);
    s_search[dta] = std::move(s); c.gpr[3] = search(dta); return false;
}
GAME_FUNCTION(0x803EBF40, CardNext) { c.gpr[3] = search(c.gpr[3]); return false; }
GAME_FUNCTION(0x803EC0CC, CardMakeFolder) {
    const std::string p = clean(text(c.gpr[3])), k = key(p); if (s_card.count(k)) { c.gpr[3] = fails(17); return false; }
    const std::string n = placed(p); if (mkdir((CARD + n).c_str(), 0777)) { c.gpr[3] = fails(2); return false; }
    s_card[k] = {n, 0, true}; c.gpr[3] = 0; return false;
}
GAME_FUNCTION(0x803EC200, CardRemove) {
    auto e = s_card.find(key(clean(text(c.gpr[3])))); if (e == s_card.end() || e->second.folder || unlink((CARD + e->second.name).c_str())) { c.gpr[3] = fails(2); return false; }
    s_card.erase(e); c.gpr[3] = 0; return false;
}
GAME_FUNCTION(0x803EC128, CardOpenFolder) { auto e = s_card.find(key(clean(text(c.gpr[3])))); const bool is = e != s_card.end() && e->second.folder; if (!is) s_error = 2; c.gpr[3] = is ? SIZES + 0x80 : 0; return false; }
GAME_FUNCTION(0x803EBE20, CardCloseFolder) { c.gpr[3] = 0; return false; }
