#!/bin/bash
# licences.sh <out file>: the credits and licences of all that is in the network part, for the package
E=src/dolphin/Externals; G=${GAME_CODE:-../out/bo/game-code}; part() { printf '\n\n======== %s ========\n\n' "$1"; cat "$2"; }
{ part "Playing over the network: Brawl Online by sarahkittyy, https://github.com/sarahkittyy/brawlonline.net, changed for the PS3 (GPL-2.0-or-later), with parts of Dolphin" src/dolphin/COPYING
  part "The plug-in: Brawl Online's fork of brawlback-asm by the Brawlback Team (MIT)" "$G/LICENSE"; part "Its notices" "$G/NOTICE"; part "Syriinge" "$G/lib/Syriinge/LICENSE"
  part "SFML" $E/SFML/SFML/license.md; part "ENet" $E/enet/enet/LICENSE; part "fmt" $E/fmt/fmt/LICENSE; part "picojson" $E/picojson/LICENSE
  part "xxHash" $E/xxhash/xxHash/LICENSE; part "Monocypher" $E/monocypher/LICENCE.md; part "Mbed TLS" $E/mbedtls/LICENSE
  part "curl 7.64.1" licenses/curl.txt; part "zlib 1.2.13" licenses/zlib.txt; } > "$1"; wc -c "$1"
