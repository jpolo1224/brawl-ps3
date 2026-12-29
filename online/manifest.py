#!/usr/bin/env python3
# manifest.py <v1.2.3> <the pack's linked program> <package> <folder>: manifest-ps3.json, a file of every release. The online service reads from it
# which of its releases the port's newest build is made from ("brawlOnline"), as it does for its Android app, and holds the PS3's players to that.
import hashlib, json, os, re, sys
H = os.path.dirname(os.path.abspath(__file__)); version, program, package, folder = sys.argv[1:]
if not re.fullmatch(r'v\d{1,9}\.\d{1,9}\.\d{1,9}', version): sys.exit('the version has to look like v1.2.3')
core = re.search(r'APP_VERSION\[\] = "(\d+\.\d+\.\d+)";  // ps3', open(H + '/patch.py').read())[1]
b = open(program, 'rb').read()
for what in (core, 'ps3', 'platform'):  # what it says is what the program sends
    if b'\0' + what.encode() + b'\0' not in b: sys.exit(f'the program does not have "{what}": link it anew first')
netcode = int(re.search(r'NETCODE_VERSION = (\d+)', open(H + '/src/core/include/BrawlOnline/Engine.h').read())[1])
p = open(package, 'rb').read()
m = {'version': version, 'brawlOnline': core, 'netcode': netcode, 'commit': re.search(r'^C=([0-9a-f]{40})', open(H + '/fetch.sh').read(), re.M)[1], 'package': os.path.basename(package), 'bytes': len(p), 'sha256': hashlib.sha256(p).hexdigest()}
with open(folder + '/manifest-ps3.json', 'w') as f: json.dump(m, f, indent=2); f.write('\n')
print(json.dumps(m, indent=2))
