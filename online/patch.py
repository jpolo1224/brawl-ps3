# patch.py: what a PS3 needs changed in the sources that fetch.sh gets. Its bytes are the other way round than a PC's: the game's
# memory needs no swapping, what goes over the network and into the checksums does.
import sys
S = 'src/'; C = S + 'dolphin/Source/Core/Common/'; K = S + 'dolphin/Source/Core/Core/Brawlback/include/gekkonet/GekkoLib/'
def one(path, *pairs):
    s = open(path).read()
    for old, new in pairs:
        if new in s: continue
        if s.count(old) != 1: sys.exit(f'{path}: found {s.count(old)} times: {old[:70]}')
        s = s.replace(old, new)
    open(path, 'w').write(s)
one(C + 'Swap.h', ('#else\n// Slow generic implementation.\ninline u16 swap16(u16 data)\n{\n  return (data >> 8) | (data << 8);\n}\ninline u32 swap32(u32 data)\n{\n  return (swap16(data) << 16) | swap16(data >> 16);\n}\ninline u64 swap64(u64 data)\n{\n  return ((u64)swap32(data) << 32) | swap32(data >> 32);\n}',
    '#else\n// A PS3: everything that calls these goes between the game\'s order of bytes and the computer\'s, which are the same here.\ninline u16 swap16(u16 data)\n{\n  return data;\n}\ninline u32 swap32(u32 data)\n{\n  return data;\n}\ninline u64 swap64(u64 data)\n{\n  return data;\n}'))
R = S + 'core/src/Rollback/'
one(R + 'GameplayRollback.cpp', ('    crc = Common::UpdateCRC32(crc, reinterpret_cast<const u8*>(port.data()), sizeof(port));', '    for (const u32 v : port)\n    {\n      const u32 le = __builtin_bswap32(v);  // as a PC has them\n      crc = Common::UpdateCRC32(crc, reinterpret_cast<const u8*>(&le), 4);\n    }'))
one(R + 'GameplaySession.cpp', ('''  crc = Common::UpdateCRC32(crc, reinterpret_cast<const u8*>(&game_frame), 4);
  crc = Common::UpdateCRC32(crc, reinterpret_cast<const u8*>(rec->rng.data()), 12);
  crc = Common::UpdateCRC32(crc, reinterpret_cast<const u8*>(&rec->fighters_crc), 4);''',
'''  for (const u32 v : {u32(game_frame), u32(rec->rng[0]), u32(rec->rng[1]), u32(rec->rng[2]), u32(rec->fighters_crc)})
  {
    const u32 le = __builtin_bswap32(v);  // as a PC has them
    crc = Common::UpdateCRC32(crc, reinterpret_cast<const u8*>(&le), 4);
  }'''))
# The game's modules, the plug-in too, lie above a Wii's memory here
one(R + 'GameplayRollback.cpp', ('end <= 0x81800000u)', 'end <= 0x82800000u)'))
# How many frames may run on guessed inputs is the port's to say: none where it cannot go back. Keeping a frame costs it next to nothing, so
# every one is kept; and a frame that is played again is not drawn at all, so there are no layers to hide
one(R + 'GameplaySession.cpp', ('  cfg.input_prediction_window = MAX_ROLLBACK_FRAMES;', '  cfg.input_prediction_window = std::min(MAX_ROLLBACK_FRAMES, BrawlOnline::GetEngine().RingCount());'),
    ('bool NeedsSnapshot(s64 frame)\n{\n', 'bool NeedsSnapshot(s64 frame)\n{\n  return true;  // ps3\n'),
    ('    return !v || std::strcmp(v, "0") != 0;\n  }();\n  return enabled;\n}\n\nvoid Restore(', '    return false;  // ps3\n  }();\n  return enabled;\n}\n\nvoid Restore('))
# A replay that is played keeps no places to jump to: 60 MB more than there is
one(R + 'GameplaySession.cpp', ('  s.snd_at_key.clear();\n  s.song_at_key.clear();\n  RegionSetSpec spec;', '  s.snd_at_key.clear();\n  s.song_at_key.clear();\n  return;  // ps3\n  RegionSetSpec spec;'))
# What is free in the game's memory is made the same on both sides in pieces: the largest is megabytes, more than may be left here in one
one(R + 'GameplayRollback.cpp', ('      if (fill.size() < size)\n        fill.resize(size, FILL);\n      memory.CopyToEmu(addr, fill.data(), size);', '      fill.resize(16384, FILL);\n      for (u32 at = 0; at < size; at += 16384)\n        memory.CopyToEmu(addr + at, fill.data(), std::min<u32>(16384, size - at));'))
# The port has to know of a write before it happens
one(S + 'core/compat/include/Core/PowerPC/MMU.h', ('    std::memcpy(p, &v, sizeof(T));\n    BrawlOnline::GetHost().MarkDirty(address, sizeof(T));', '    BrawlOnline::GetHost().MarkDirty(address, sizeof(T));\n    std::memcpy(p, &v, sizeof(T));'))
one(S + 'core/compat/src/Compat.cpp', ('    std::memcpy(p, data, size);\n    BrawlOnline::GetHost().MarkDirty(address, static_cast<u32>(size));', '    BrawlOnline::GetHost().MarkDirty(address, static_cast<u32>(size));\n    std::memcpy(p, data, size);'))
# Its data files lie next to its settings
# The PS3 has no certificates of its own where curl looks: the ones that come with the port
one(C + 'HttpRequest.cpp', ('  curl_easy_setopt(m_curl.get(), CURLOPT_NOSIGNAL, true);\n', '  curl_easy_setopt(m_curl.get(), CURLOPT_NOSIGNAL, true);\n  curl_easy_setopt(m_curl.get(), CURLOPT_CAINFO, (File::GetUserPath(D_USER_IDX) + "Sys/ca.pem").c_str());\n'),
    ('#include "Common/Logging/Log.h"\n', '#include "Common/CommonPaths.h"\n#include "Common/FileUtil.h"\n#include "Common/Logging/Log.h"\n'))
one(C + 'FileUtil.cpp', ('  static const std::string sys_directory = CreateSysDirectoryPath();\n', '  static const std::string sys_directory = GetUserPath(D_USER_IDX) + "Sys/";\n'))
L = 'zpp::bits::endian::little{}'
one(K + 'src/backend.cpp', ('zpp::bits::in in(_bin_buffer, zpp::bits::alloc_limit<MAX_PACKET_SIZE>{});', f'zpp::bits::in in(_bin_buffer, zpp::bits::alloc_limit<MAX_PACKET_SIZE>{{}}, {L});'),
    ('zpp::bits::out body_out(body_buffer);', f'zpp::bits::out body_out(body_buffer, {L});'),
    ('            zpp::bits::out out(_bin_buffer);\n', f'            zpp::bits::out out(_bin_buffer, {L});\n'),
    ('\n    zpp::bits::out out(_bin_buffer);\n', f'\n    zpp::bits::out out(_bin_buffer, {L});\n'))
one(K + 'src/replay.cpp', ('zpp::bits::out out(_bin_buffer);', f'zpp::bits::out out(_bin_buffer, {L});'), ('zpp::bits::in in(_bin_buffer);', f'zpp::bits::in in(_bin_buffer, {L});'))
# A PS3's sockets take no notice of fcntl: one that should never wait has its own setting. Without it the thread that listens to the
# others sleeps for good once they are silent, and leaving waits for that thread
one(S + 'dolphin/Externals/SFML/SFML/src/SFML/Network/Unix/SocketImpl.cpp', ('    const int status = fcntl(sock, F_GETFL);\n    if (block)\n', '    int on = !block;\n    if (setsockopt(sock, SOL_SOCKET, SO_NBIO, &on, sizeof(on)) == -1)\n        err() << "Failed to set whether a socket waits: " << errno << std::endl;\n    return;\n    const int status = 0;\n    if (block)\n'))
# SFML asks a web site of its own for our address, with a client the core does not use, and its packets take a kind of text of its own
import re
p = S + 'dolphin/Externals/SFML/SFML/src/SFML/Network/IpAddress.cpp'; s = open(p).read(); i = s.find('std::optional<IpAddress> IpAddress::getPublicAddress')
if i > 0 and 'return std::nullopt; // ps3' not in s: j = s.index('\n}\n', i); s = s[:s.index('{', i)] + '{ return std::nullopt; // ps3' + s[j:]; open(p, 'w').write(s)
p = S + 'dolphin/Externals/SFML/SFML/src/SFML/Network/Packet.cpp'; s = open(p).read()
s2 = re.sub(r'\nPacket& Packet::operator(<<|>>)\((const )?String& data\)\n\{.*?\n\}\n', '\n', s, flags=re.S); open(p, 'w').write(s2)
# A mod may have more of the first memory than a console has: the host knows how far it goes. A replay takes the plug-in's state from there
one(S + 'core/compat/src/Compat.cpp', ("""    return {host.Mem2() + (phys - 0x10000000), host.Mem2Size() - (phys - 0x10000000)};
  return {};
""", """    return {host.Mem2() + (phys - 0x10000000), host.Mem2Size() - (phys - 0x10000000)};
  constexpr u32 MORE_END = 0x02800000;
  if (phys < MORE_END)
    if (u8* const p = host.GuestPointer(0x80000000 | phys, MORE_END - phys))
      return {p, MORE_END - phys};
  return {};
"""))
# Who we are to the service: the release this core is from (as every game made with it says), and a platform of its own
one(S + 'core/include/BrawlOnline/Online/User.h', ('constexpr char APP_VERSION[] = "0.1.0";', 'constexpr char APP_VERSION[] = "0.2.83";  // ps3: the release of fetch.sh\'s commit'),
    ('#if defined(_WIN32)\nconstexpr char APP_PLATFORM[] = "win";', '#if defined(__PS3__)\nconstexpr char APP_PLATFORM[] = "ps3";\n#elif defined(_WIN32)\nconstexpr char APP_PLATFORM[] = "win";'))
# Off on a PS3 for someone without settings of their own: its toolkit has no IPv6 and no UPnP, and sending a match out to watchers costs time
one(S + 'core/src/Config/OnlineSettings.cpp', *[('"%s"}, true};' % n, '"%s"}, false};' % n) for n in ('UPnP', 'IPv6', 'StreamGames')])
