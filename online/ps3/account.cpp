#include "account.h"
#include <curl/curl.h>
#include <picojson.h>
#include <cstdio>
#include <cstring>
#ifdef __PS3__
#include <sys/socket.h>
#include <net/net.h>
#endif
namespace account {
namespace {
std::string s_folder, s_service, s_token; State s_state; bool s_up;
using Object = picojson::object;
std::string text(const picojson::value& v, const char* key) { if (!v.is<Object>()) return {}; const auto& x = v.get(key); return x.is<std::string>() ? x.get<std::string>() : std::string(); }
bool yes(const picojson::value& v, const char* key) { if (!v.is<Object>()) return false; const auto& x = v.get(key); return x.is<bool>() && x.get<bool>(); }
int number(const picojson::value& v, const char* key) { if (!v.is<Object>()) return 0; const auto& x = v.get(key); return x.is<double>() ? int(x.get<double>()) : 0; }
size_t take(char* p, size_t n, size_t m, void* to) { auto& s = *static_cast<std::string*>(to); if (s.size() + n * m > 1 << 20) return 0; s.append(p, n * m); return n * m; }
bool keep(const std::string& name, const std::string& what) {  // whole or not at all
    const std::string at = s_folder + name, part = at + ".part"; FILE* f = std::fopen(part.c_str(), "wb"); if (!f) return false;
    bool ok = std::fwrite(what.data(), 1, what.size(), f) == what.size(); ok = !std::fclose(f) && ok; if (!ok) { std::remove(part.c_str()); return false; }
    std::remove(at.c_str()); return !std::rename(part.c_str(), at.c_str());
}
std::string kept(const std::string& name) {
    std::string s; if (FILE* f = std::fopen((s_folder + name).c_str(), "rb")) { char b[512]; size_t n; while ((n = std::fread(b, 1, sizeof b, f)) && s.size() < 1 << 16) s.append(b, n); std::fclose(f); } return s;
}
void forget() { s_token.clear(); s_state = State(); std::remove((s_folder + "session.txt").c_str()); std::remove((s_folder + "user.json").c_str()); }
#ifdef __PS3__
int waits_never(void*, curl_socket_t s, curlsocktype) { int on = 1; setsockopt(s, SOL_SOCKET, SO_NBIO, &on, sizeof on); return CURL_SOCKOPT_OK; }  // fcntl does nothing here
#endif
Answer ask(const char* where, const Object* what, picojson::value& out) {
    Answer a; CURL* c = curl_easy_init(); if (!c) { a.code = "network"; a.text = "Not enough memory for the connection."; return a; }
    std::string back, body = what ? picojson::value(*what).serialize() : std::string(); curl_slist* h = nullptr;
    if (what) h = curl_slist_append(h, "Content-Type: application/json");
    if (!s_token.empty()) h = curl_slist_append(h, ("Authorization: Bearer " + s_token).c_str());
    curl_easy_setopt(c, CURLOPT_URL, (s_service + where).c_str()); curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "brawl-ps3/0.1"); curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, long(CURLPROTO_HTTPS)); curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L);  // the password goes nowhere else
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L); curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L); curl_easy_setopt(c, CURLOPT_CAINFO, (s_folder.substr(0, s_folder.rfind('/', s_folder.size() - 2)) + "/Sys/ca.pem").c_str());  // no ".." through a folder that may not be there
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L); curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, take); curl_easy_setopt(c, CURLOPT_WRITEDATA, &back);
#ifdef __PS3__
    curl_easy_setopt(c, CURLOPT_SOCKOPTFUNCTION, waits_never);
#endif
    if (what) { curl_easy_setopt(c, CURLOPT_POST, 1L); curl_easy_setopt(c, CURLOPT_POSTFIELDS, body.c_str()); curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, long(body.size())); }
    const CURLcode e = curl_easy_perform(c); long http = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &http); curl_slist_free_all(h); curl_easy_cleanup(c);
    if (e) {
        a.code = "network"; a.text = e == CURLE_PEER_FAILED_VERIFICATION ? "The service could not prove who it is. Check the date of this console." : e == CURLE_SSL_CACERT_BADFILE ? "A file that is needed for a safe connection could not be read. Please install the game's package again." : "The service could not be reached. Check the internet connection.";
        a.text += " (" + std::to_string(int(e)) + ")"; return a;
    }
    std::string wrong = back.empty() ? std::string() : picojson::parse(out, back);
    if (http >= 200 && http < 300 && wrong.empty()) { a.ok = true; return a; }
    const picojson::value err = out.is<Object>() ? out.get("error") : picojson::value(); a.code = text(err, "code"); a.text = text(err, "message");
    if (a.code.empty()) a.code = "http"; if (a.text.empty()) a.text = "The service answered with an error (" + std::to_string(http) + ").";
    if (http == 401 && a.code != "bad_credentials") forget();  // signed out elsewhere, or too long ago
    return a;
}
Answer take_user(const picojson::value& me) {
    Answer a; if (text(me, "uid").empty()) { a.code = "answer"; a.text = "The service gave an answer this version does not know."; return a; }
    s_state.in = true; s_state.verified = yes(me, "emailVerified") || !yes(me, "emailVerificationRequired"); s_state.name = text(me, "displayName"); s_state.email = text(me, "email");
    s_state.tag = text(me, "connectCode"); s_state.rules = number(me, "rulesVersion"); s_state.rules_now = number(me, "currentRulesVersion");
    const auto& user = me.get("userJson"); s_state.ready = user.is<Object>() && s_state.rules >= s_state.rules_now;
    if (s_state.ready) { if (!keep("user.json", user.serialize())) { s_state.ready = false; a.code = "disk"; a.text = "The account could not be saved on this console."; return a; } } else std::remove((s_folder + "user.json").c_str());
    a.ok = true; return a;
}
Answer enter(const char* where, const Object& what) {
    picojson::value out; s_token.clear(); Answer a = ask(where, &what, out); if (!a.ok) return a;
    s_token = text(out, "sessionToken"); if (s_token.empty()) { a.ok = false; a.code = "answer"; a.text = "The service gave an answer this version does not know."; return a; }
    keep("session.txt", s_token); return take_user(out.get("user"));
}
Answer change(const char* where, const Object& what) { picojson::value out; Answer a = ask(where, &what, out); return a.ok ? take_user(out) : a; }
}
void start(const std::string& folder, const std::string& service) {
    if (!s_up) s_up = !curl_global_init(CURL_GLOBAL_ALL);
    s_folder = folder; s_service = service; s_state = State(); s_token = kept("session.txt"); while (!s_token.empty() && s_token.back() <= ' ') s_token.pop_back();
    picojson::value v; const std::string u = kept("user.json"); if (s_token.empty() || u.empty() || !picojson::parse(v, u).empty()) return;
    s_state.in = s_state.verified = s_state.ready = true; s_state.name = text(v, "displayName"); s_state.tag = text(v, "connectCode"); s_state.rules = s_state.rules_now;
}
State state() { return s_state; }
Answer sign_in(const std::string& e, const std::string& p) { return enter("/v1/auth/login", {{"email", picojson::value(e)}, {"password", picojson::value(p)}}); }
Answer sign_up(const std::string& e, const std::string& p, const std::string& n) { return enter("/v1/auth/signup", {{"email", picojson::value(e)}, {"password", picojson::value(p)}, {"displayName", picojson::value(n)}}); }
Answer refresh() { picojson::value out; Answer a = ask("/v1/me", nullptr, out); return a.ok ? take_user(out) : a; }
Answer send_mail_again() { picojson::value out; const Object none; return ask("/v1/auth/verify-email/resend", &none, out); }
Answer accept_rules() { return change("/v1/me/accept-rules", {{"num", picojson::value(double(s_state.rules_now))}}); }
Answer choose_tag(const std::string& l) { return change("/v1/me/netplay", {{"codeStart", picojson::value(l)}}); }
Answer sign_out() { picojson::value out; const Object none; Answer a = ask("/v1/auth/logout", &none, out); forget(); return a; }
std::string wrong(const std::string& e, const std::string& p, const std::string* n) {
    const size_t at = e.find('@'); if (at == std::string::npos || !at || e.find('.', at) == std::string::npos || e.back() == '.' || e.find(' ') != std::string::npos) return "That is not a whole email address.";
    if (p.size() < 8) return "The password needs at least 8 characters."; if (p.size() > 256) return "That password is too long.";
    if (n) { if (n->find_first_not_of(' ') == std::string::npos) return "The name is empty."; if (n->size() > 15) return "The name can have at most 15 characters."; for (char c : *n) if (c < ' ' || c > '~' || c == '\\' || c == '`') return "The name has a character the game cannot show."; }
    return {};
}
}
