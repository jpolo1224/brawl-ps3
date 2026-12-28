#pragma once
// The player's own files. Makes sure the game's are on the console, taking them from a USB drive if they are not.
// false: there is no game and the player gave up. To be called before gx::start().
bool import_files();

// What can be chosen at the start (menu.cpp), from USRDIR/versions.txt, a line for each: "program|its list of files|name|what it
// is". The first is the game itself, in this program. The others are packs: programs of their own (USRDIR/<program>) that need a
// pack's own files in USRDIR/pack, which the list has as "path|size|check number".
#include <string>
#include <vector>
struct Version { std::string program, list, name, about; bool here = false; };
std::vector<Version> import_versions();  // also takes a pack's files from a USB drive, if the player wants that
