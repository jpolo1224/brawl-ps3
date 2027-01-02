#!/bin/bash
# fetch.sh: the online core and what it uses, at the commits it is made for, into src/
set -e
C=099f0f2808d8d543eb73318bfe9243228871fb4c; U=https://github.com/sarahkittyy/brawlonline.net.git
one() { git init -q "$3"; git -C "$3" fetch -q --depth 1 "$1" "$2"; git -C "$3" checkout -q FETCH_HEAD; }
git init -q src; cd src; git config remote.origin.url $U; git config remote.origin.promisor true; git config remote.origin.partialclonefilter blob:none
git sparse-checkout set core dolphin/Source/Core/Common dolphin/Source/Core/Core dolphin/Source/Core/InputCommon dolphin/Externals/{enet,picojson,monocypher,fmt,SFML,mbedtls,xxhash,zlib-ng}
git fetch -q --depth 1 --filter=blob:none origin $C; git checkout -q FETCH_HEAD
E=dolphin/Externals
one https://github.com/fmtlib/fmt.git e424e3f2e607da02742f73db84873b8084fc714c $E/fmt/fmt &
one https://github.com/lsalzman/enet.git 2662c0de09e36f2a2030ccc2c528a3e4c9e8138a $E/enet/enet &
one https://github.com/Cyan4973/xxHash.git e626a72bc2321cd320e953a0ccf1584cad60f363 $E/xxhash/xxHash &
one https://github.com/SFML/SFML.git 0fa201c969e48ecc253581c5841ce73f44d42f49 $E/SFML/SFML &
wait
cd ..; python3 patch.py
