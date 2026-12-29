// The player's account with the online service: made, signed in to and kept here. Each call waits for the service's answer.
// All of it runs before the game does, while there is memory for a secure connection. Neither the password nor what stands for
// it is ever written to the log; the password is not kept at all.
#pragma once
#include <string>
namespace account {
struct Answer { bool ok = false; std::string code, text; };  // code: the service's own word for what is wrong; "network" when it was not reached
struct State { bool in = false, verified = false, ready = false; int rules = 0, rules_now = 1; std::string name, tag, email; };  // ready: may play
void start(const std::string& folder, const std::string& service);  // reads who is signed in; `folder` ends in a slash
State state();
Answer sign_in(const std::string& email, const std::string& password);
Answer sign_up(const std::string& email, const std::string& password, const std::string& name);
Answer refresh();                          // asks again who we are: once the link in the mail was followed, `verified`
Answer send_mail_again();
Answer accept_rules();                     // only after the player has read them and agreed
Answer choose_tag(const std::string& letters);
Answer sign_out();
std::string wrong(const std::string& email, const std::string& password, const std::string* name);  // what is wrong with what was typed, "" if nothing
}
