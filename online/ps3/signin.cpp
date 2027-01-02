// The player's account, set up on the console itself before the game starts: windows and the keyboard of the system, asked for
// through online.h. Only the link in the mail is opened elsewhere.
#include "signin.h"
#include "account.h"
#include "online.h"
#include <cstdio>
#include <stdio.h>
#include <cstring>
#include <functional>
#include <string>
#include <net/net.h>
#include <net/netctl.h>
#include <sysmodule/sysmodule.h>

#define SERVICE "https://brawlonline.net"
using account::Answer;
void online_network() {
    static bool done; if (done) return; done = true;
    const int module = sysModuleLoad(SYSMODULE_NET), sockets = netInitialize(), info = netCtlInit();
    char t[96]; snprintf(t, sizeof t, "the console's network: module %x, sockets %x, info %x", unsigned(module), unsigned(sockets), unsigned(info)); online_say(t);
}
namespace {
bool there(const std::string& p) { FILE* f = std::fopen(p.c_str(), "rb"); if (f) std::fclose(f); return f != nullptr; }
bool yes(const std::string& t) { return online_ask(t.c_str(), true); }
void tell(const std::string& t) { online_ask(t.c_str(), false); }
Answer wait(const char* text, std::function<Answer()> does) {
    struct Both { std::function<Answer()>* does; Answer a; } b{&does, {}};
    online_wait(text, [](void* p) { auto& b = *static_cast<Both*>(p); b.a = (*b.does)(); }, &b);
    if (!b.a.ok) online_say(("the account: " + b.a.code).c_str());
    return b.a;
}
bool type(const char* title, std::string& s, unsigned most, bool secret) {
    char t[260]; snprintf(t, sizeof t, "%s", s.c_str()); const bool ok = online_type(title, t, most + 1 < sizeof t ? most + 1 : sizeof t, secret); if (ok) s = t;
    std::memset(t, 0, sizeof t); return ok;
}
void wipe(std::string& s) { s.assign(s.size(), '\0'); s.clear(); }
bool connected() { s32 at = 0; return !netCtlGetState(&at) && at == 3; }  // it has an address

// Signs in, or makes the account
bool enter() {
    std::string email, name, password;
    const bool have = yes("Do you already have a Brawl Online account?\n\nYes: sign in with it.\nNo: make a free one now.");
    for (;;) {
        if (!type("Your email address", email, 200, false)) return false;
        if (!have && !type("The name other players see (up to 15 letters)", name, 15, false)) return false;
        if (!type(have ? "Your password" : "A new password (at least 8 letters)", password, 256, true)) return false;
        std::string wrong = account::wrong(email, password, have ? nullptr : &name);
        if (wrong.empty() && !have) { std::string again; if (!type("The same password again", again, 256, true)) { wipe(password); return false; } if (again != password) wrong = "The two passwords are not the same."; wipe(again); }
        if (wrong.empty()) {
            const Answer a = wait(have ? "Signing in..." : "Making your account...", [&] { return have ? account::sign_in(email, password) : account::sign_up(email, password, name); });
            wipe(password); if (a.ok) return true; wrong = a.text;
        }
        wipe(password); if (!yes(wrong + "\n\nTry again?")) return false;
    }
}
// What is still missing for an account that is signed in, a thing at a time
bool finish() {
    while (!account::state().ready) {
        const account::State s = account::state(); Answer a;
        if (!s.in) return false;
        if (s.rules < s.rules_now) {
            if (!yes("Brawl Online has rules for playing fair and being kind to others. They are on brawlonline.net.\n\nHave you read them, and do you agree to them?")) return false;
            a = wait("One moment...", [] { return account::accept_rules(); });
        } else if (!s.verified) {
            if (yes("A mail was sent to " + s.email + ".\n\nOpen the link in it on a phone or a computer, then choose Yes here.\n\nNo: more choices.")) {
                a = wait("One moment...", [] { return account::refresh(); });
                if (a.ok && !account::state().verified) tell("The link in the mail has not been opened yet. Look in the spam folder too.");
            } else if (yes("Send the mail again?")) { a = wait("One moment...", [] { return account::send_mail_again(); }); if (a.ok) tell("It is on its way."); }
            else if (yes("Is " + s.email + " the wrong address?\n\nYes: sign out, and sign in or make an account with another one.")) {
                wait("Signing out...", [] { return account::sign_out(); }); if (!enter()) return false;     // signed out here even when the service could not be told
                continue;
            } else { if (yes("Go on without online play for now?\n\nYou can finish this at the next start.")) return false; continue; }
        } else if (s.tag.empty()) {
            std::string l; if (!type("2 to 4 letters for your player code, such as ABCD", l, 4, false)) return false;
            for (char& c : l) if (c >= 'a' && c <= 'z') c = char(c - 32);
            a = wait("One moment...", [&] { return account::choose_tag(l); });
        } else {
            a = wait("One moment...", [] { return account::refresh(); });
            if (a.ok && !account::state().ready) { tell("The service does not let this account play right now. More about it is on brawlonline.net."); return false; }
        }
        if (!a.ok && !yes(a.text + "\n\nTry again?")) return false;
    }
    return true;
}
}
// `open`: the player asked for it; else it only speaks up once, or when something was left unfinished
void online_account(const char* folder, bool open) {
    const std::string at = std::string(folder) + "/Online/", asked = at + "asked.txt"; std::string service = SERVICE;
    if (FILE* f = std::fopen((at + "test-service.txt").c_str(), "r")) { char t[128] = {}; if (std::fscanf(f, "%127s", t) == 1) service = t; std::fclose(f); }  // for tests at home; its proof has to be in ca.pem all the same
    const bool signed_in = there(at + "session.txt"), ready = there(at + "user.json");
    if (!open && (ready || (!signed_in && there(asked)))) return;
    if (!open && !signed_in && !yes("Playing online needs a free Brawl Online account.\n\nSet it up now? It takes a few minutes, and you can always do it later from the version menu.")) { if (FILE* f = std::fopen(asked.c_str(), "w")) std::fclose(f); return; }
    online_network();
    while (!connected()) if (!yes("This console is not connected to the internet.\n\nConnect it in its network settings.\n\nLook again?")) return;
    account::start(at, service);
    if (open && account::state().in && account::state().ready) {
        const account::State s = account::state();
        if (!yes("You are signed in as " + s.name + " (" + s.tag + ").\n\nSign out?")) return;
        wait("Signing out...", [] { return account::sign_out(); }); if (!yes("You are signed out.\n\nSign in with another account?")) return;
    }
    if (signed_in && !account::state().ready) wait("One moment...", [] { return account::refresh(); });
    if (!account::state().in && !enter()) return;
    if (finish()) tell("You are ready to play online, " + account::state().name + ".\n\nYour player code is " + account::state().tag + ". Friends can use it to find you.");
}
