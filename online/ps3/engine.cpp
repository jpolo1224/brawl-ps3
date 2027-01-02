// The online service's core on a PS3: what it wants of the game's machine (Engine) and of the program around it (Host), and the
// places in the game's main loop where it is asked. The other half: the port's ps3/src/pack_net.cpp; what they share: online.h.
// Where the program can go back in time (ps3/src/rewind.cpp), nobody waits for the other's controller: a frame that was played
// with a wrong guess is played again. Otherwise the players wait for each other (RingCount 0).
#include "online.h"
#include "signin.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <dirent.h>
#include <unistd.h>

#include "BrawlOnline/Compat.h"
#include "BrawlOnline/Engine.h"
#include "BrawlOnline/Host.h"
#include "BrawlOnline/Online/GameAlive.h"
#include "BrawlOnline/Online/GameBridge.h"
#include "BrawlOnline/Online/OnlineClient.h"
#include "BrawlOnline/Online/OnlineSession.h"
#include "BrawlOnline/Online/Rooms.h"
#include "BrawlOnline/Online/User.h"
#include "BrawlOnline/Rollback/GameplayRollback.h"
#include "BrawlOnline/Rollback/GameplaySession.h"
#include "Common/Logging/Log.h"
#include "Common/Logging/LogManager.h"
#include "Core/Core.h"
#include "Core/Rollback/GameplayOnlineBackend.h"
#include "Core/Rollback/ReplayPlayback.h"
#include "Core/System.h"

#include <net/net.h>
#include <net/netctl.h>
#include <sysmodule/sysmodule.h>

#ifndef BTEST_VERSION
#define BTEST_VERSION "dev"
#endif

namespace
{
OnlineState s_state{};  // of the place where the game has stopped

class Ps3Engine final : public BrawlOnline::Engine
{
public:
  int next = ONLINE_FRAME;
  u32 target = 0;

  BrawlOnline::EngineIdentity Identity() const override { return {"brawl-ps3", BTEST_VERSION}; }

  void ContinueFrame() override { next = ONLINE_FRAME; }
  void SkipFrame() override { next = ONLINE_SKIP; s_state.gpr[25] = 1; }
  void BackToLoopTop() override {}   // the game's own jump does it
  void FinishFrameEnd() override {}  // and its own store
  void CallFromLoopTop(u32 function, std::initializer_list<u32> args) override
  {
    int r = 3;
    for (const u32 a : args)
      s_state.gpr[r++] = a;
    target = function;
    next = ONLINE_CALL;
  }
  u32 Gpr(int index) const override { return s_state.gpr[index]; }
  void SaveGuestRegs(BrawlOnline::GuestRegs* out) const override
  {
    static_assert(sizeof(BrawlOnline::GuestRegs) >= 0x200);
    std::memcpy(static_cast<void*>(out), s_state.all, std::min<size_t>(s_state.size, sizeof *out));
  }
  void RestoreGuestRegs(const BrawlOnline::GuestRegs& in) override
  {
    // all but where it has stopped, which is the last whole number in front of the floats (CpuContext)
    u32 pc;
    std::memcpy(&pc, static_cast<u8*>(s_state.all) + 0x94, 4);
    std::memcpy(s_state.all, static_cast<const void*>(&in), std::min<size_t>(s_state.size, sizeof in));
    std::memcpy(static_cast<u8*>(s_state.all) + 0x94, &pc, 4);
  }
  bool CpuRunning() const override { return true; }

  u64 GetTicks() const override { return online_ticks(); }
  u32 GetTicksPerSecond() const override { return ONLINE_TICKS; }
  u32 GetTicksPerField() const override { return u32(u64(ONLINE_TICKS) * 1001 / 60000); }
  u64 GetFakeTimeBase() const override { return online_ticks(); }
  bool IsRollbackResimulating() const override { return m_again; }
  void SetRollbackResimulating(bool again) override { m_again = again; online_back_again(again); }
  void SetRollbackLoadWait(bool) override {}
  void SetRollbackAudioWaits(bool) override {}
  void AddRollbackAudioPause(s64) override {}
  // The PS3's screen sets the pace, so a player who is ahead of the other shows one picture twice now and then, and one who is
  // behind plays a frame that is not drawn, which takes no time of the screen. Called as every pass of the main loop begins
  void SetRollbackSpeedAdjustment(double factor) override
  {
    using namespace std::chrono;
    const auto now = steady_clock::now();
    const u64 idle = online_idle();
    const double took = m_begun == TimePoint{} ? 0 : duration<double, std::milli>(now - m_begun).count();
    if (m_was_again && took > 0 && took < 50)
      m_replay = m_replay > 0 ? m_replay + (took - m_replay) / 64 : took;
    else if (!m_was_again && took > 0 && took < 50)
      ++m_costs[std::min<size_t>(size_t(std::max(0.0, took - double(idle - m_idle) / 79800.0) * 2), std::size(m_costs) - 1)];
    m_was_again = m_again;
    if (!m_again)
    {
      online_back_unseen(false);
      const double late = m_shown == TimePoint{} ? 0 : duration<double, std::milli>(now - m_shown).count() - FRAME_MS - m_slept;
      m_late = std::max(m_late, late);
      m_shown = now;
      m_slept = 0;
      m_ahead = std::clamp(m_ahead + 1.0 - factor, -4.0, 4.0);
      if (m_ahead >= 1)
      {
        m_ahead -= 1;
        m_slept = FRAME_MS;
        ++m_twice;
        std::this_thread::sleep_for(duration<double, std::milli>(FRAME_MS));
      }
      else if (m_ahead <= -1)
      {
        m_ahead += 1;
        ++m_undrawn;
        online_back_unseen(true);
      }
    }
    m_begun = steady_clock::now();
    m_idle = online_idle();
  }
  void AdvanceThrottle(DT amount) override { m_ahead -= std::chrono::duration<double, std::milli>(amount).count() / FRAME_MS; }
  // One frame more between the button and the fighter where three frames played again do not fit behind a usual one
  int ProfileDelayFrames() const override
  {
    const double usual = Usual(), again = m_replay > 0 ? m_replay : usual * 0.4;
    const int more = usual > 0 && usual + 3 * again < FRAME_MS - 0.7 ? 0 : 1;
    INFO_LOG_FMT(BRAWLBACK, "gprb: a frame takes {:.1f} ms here, one played again {:.1f}: {} more of delay", usual, again, more);
    return more;
  }
  void SetPresentPacing(bool) override {}
  void SetPacedSleepLead(PacedSleepLead) override {}
  void ResetThrottleToNow() override { m_shown = {}; }
  void BeginRollbackBurst() override {}
  DT TakeMaxBehindSchedule() override
  {
    return std::chrono::duration_cast<DT>(std::chrono::duration<double, std::milli>(std::exchange(m_late, 0.0)));
  }
  std::optional<TimePoint> ScheduledHostTime() override { return std::nullopt; }
  void SleepUntil(TimePoint t) override { std::this_thread::sleep_until(t); }

  // The port knows the same memory by itself (rewind.cpp) and keeps what a frame changes instead of a copy of all of it
  void BeginRegionMode(const Ranges&, const Ranges&) override
  {
    m_saves = m_loads = 0;
    online_back_open(m_mailbox ? m_mailbox->phys_start | 0x80000000u : 0, m_mailbox ? m_mailbox->phys_end - m_mailbox->phys_start : 0);
  }
  void EndRegionMode() override
  {
    online_back_unseen(false);
    online_back_close();
    if (m_saves)
      INFO_LOG_FMT(BRAWLBACK, "gprb: {} frames kept, back {} times, {} times the frame was gone; a frame takes {:.1f} ms, one played again {:.1f}; {} shown twice, {} not drawn", m_saves, m_loads, m_gone, Usual(), m_replay, m_twice, m_undrawn);
    m_ahead = m_late = 0;
    m_shown = m_begun = {};
    m_twice = m_undrawn = m_gone = 0;
  }
  void ToggleFrameSave() override {}
  void SaveFrame(s64 tag) override { ++m_saves; online_back_keep(tag); }
  bool LoadFrame(int kept) override { ++m_loads; const bool there = online_back_to(kept); m_gone += !there; return there; }
  int SlotsBackForTag(s64 tag) const override { const int n = online_back_find(tag); m_gone += n < 0; return n; }
  int RingCount() const override { return online_back_most(); }
  std::optional<PhysRange> MailboxRegion() const override { return m_mailbox; }
  void SetMailboxRegion(u32 a, u32 n) override
  {
    if (n)
      m_mailbox = PhysRange{a & 0x1FFFFFFF, (a & 0x1FFFFFFF) + n};
    else
      m_mailbox.reset();
  }
  std::vector<std::pair<std::string, double>> SnapshotStats() const override { return {{"save_count", double(m_saves)}, {"load_count", double(m_loads)}}; }
  std::vector<std::pair<u32, u64>> PartialGranuleSkips() const override { return {}; }

private:
  static constexpr double FRAME_MS = 1001.0 / 60;
  double Usual() const  // the middle one of what the frames took, without the waiting
  {
    u64 all = 0, n = 0;
    for (u32 c : m_costs) all += c;
    for (size_t i = 0; i < std::size(m_costs); ++i)
      if ((n += m_costs[i]) * 2 > all)
        return (double(i) + 0.5) / 2;
    return 0;
  }
  bool m_again = false, m_was_again = false;
  double m_ahead = 0, m_late = 0, m_slept = 0, m_replay = 0;
  TimePoint m_shown{}, m_begun{};
  u64 m_idle = 0, m_twice = 0, m_undrawn = 0;
  mutable u64 m_gone = 0;
  u32 m_costs[80] = {};
  u64 m_saves = 0, m_loads = 0;
  std::optional<PhysRange> m_mailbox;
};

// A controller as the SDK hands it out (PADStatus, twelve bytes) and as the core knows it
GCPadStatus FromRecord(const u8* r)
{
  GCPadStatus s{};
  s.isConnected = r[10] != 0xFF;
  s.button = u16(r[0] << 8 | r[1]);
  s.stickX = u8(128 + s8(r[2]));
  s.stickY = u8(128 + s8(r[3]));
  s.substickX = u8(128 + s8(r[4]));
  s.substickY = u8(128 + s8(r[5]));
  s.triggerLeft = r[6];
  s.triggerRight = r[7];
  s.analogA = r[8];
  s.analogB = r[9];
  return s;
}
void ToRecord(const GCPadStatus& s, u8* r)
{
  std::memset(r, 0, 12);
  if (!s.isConnected)
  {
    r[10] = 0xFF;
    return;
  }
  r[0] = u8(s.button >> 8);
  r[1] = u8(s.button);
  r[2] = u8(int(s.stickX) - 128);
  r[3] = u8(int(s.stickY) - 128);
  r[4] = u8(int(s.substickX) - 128);
  r[5] = u8(int(s.substickY) - 128);
  r[6] = s.triggerLeft;
  r[7] = s.triggerRight;
  r[8] = s.analogA;
  r[9] = s.analogB;
}

class Ps3Host final : public BrawlOnline::Host
{
public:
  u8* GuestPointer(u32 a, u32 n) override { return online_ram(a, n); }
  u8* Mem1() override { return online_ram(0x80000000u, 4); }
  u32 Mem1Size() const override { return 0x01800000u; }
  u8* Mem2() override { return online_ram(0x90000000u, 4); }
  u32 Mem2Size() const override { return 0x04000000u; }
  void MarkDirty(u32 a, u32 n) override { online_note(a, n); }  // patch.py: in front of the write
  void OnScreenMessage(std::string_view text, u32 ms, u32 colour) override { online_message(std::string(text).c_str(), ms, colour); }
  GCPadStatus LocalPad(int channel) override
  {
    u8 r[12];
    online_local_pad(channel, r);
    return FromRecord(r);
  }
  void StopGame() override { online_quit("the game was asked to stop"); }
  void QueueHostJob(std::function<void()> job) override { std::thread(std::move(job)).detach(); }
  int Revision() const override { return 2; }
};

class ToGame final : public Common::Log::LogListener
{
public:
  void Log(Common::Log::LogLevel, const char* text) override { online_say(text); }
};

Ps3Engine s_engine;
Ps3Host s_host;

const Core::CPUThreadGuard& Guard()
{
  static Core::CPUThreadGuard guard(Core::System::GetInstance());
  return guard;
}
}  // namespace

// Every match is recorded (under 1 MB each): only the newest KEPT stay. Their names begin with the day and the time
static void TrimReplays(const std::string& root)
{
  constexpr size_t KEPT = 40;
  std::vector<std::string> months, all;
  const auto list = [](const std::string& dir, std::vector<std::string>* to, const char* ending) {
    DIR* d = opendir(dir.c_str());
    if (!d)
      return;
    const size_t n = strlen(ending);
    while (const dirent* e = readdir(d))
    {
      const std::string name = e->d_name;
      if (name[0] != '.' && name.size() > n && !name.compare(name.size() - n, n, ending))
        to->push_back(dir + "/" + name);
    }
    closedir(d);
  };
  list(root, &months, "");
  for (const auto& m : months)
    list(m, &all, ".brep");
  std::sort(all.begin(), all.end());
  for (size_t i = 0; i + KEPT < all.size(); ++i)
    unlink(all[i].c_str());
}

static std::string s_folder;
static bool s_tests;
bool online_start(const char* folder)
{
  s_folder = folder;
  s_tests = !access((s_folder + "/../debug").c_str(), F_OK);
  online_network();
  BrawlOnline::SetEngine(&s_engine);
  BrawlOnline::SetHost(&s_host);
  online_say("the core: its folders and settings");
  BrawlOnline::InitCompat(folder);
  TrimReplays(std::string(folder) + "/Replays");
  online_say("the core: its log");
  Common::Log::LogManager::Init();
  auto* logs = Common::Log::LogManager::GetInstance();
  logs->RegisterListener(Common::Log::LogListener::LOG_WINDOW_LISTENER, std::make_unique<ToGame>());
  logs->EnableListener(Common::Log::LogListener::LOG_WINDOW_LISTENER, true);
  for (const auto other : {Common::Log::LogListener::FILE_LISTENER, Common::Log::LogListener::CONSOLE_LISTENER})
    logs->EnableListener(other, false);  // the port's log is the one
  logs->SetConfigLogLevel(Common::Log::LogLevel::LINFO);
  for (const auto type : {Common::Log::LogType::BRAWLBACK, Common::Log::LogType::NETPLAY})
    logs->SetEnable(type, true);
  Gprb::RegisterOnlineBackend();
  Online::Session::SelectConfigured();
  Online::GameBridge::Reset();
  // A test without a network: every frame is played again, as many back as the file says
  if (FILE* f = std::fopen((std::string(folder) + "/../debug/selftest.txt").c_str(), "r"))
  {
    Gprb::Session::SyncTestOptions test;
    unsigned ports = 1;
    int all = 0;  // 1: also a number for all of the memory after every frame, which takes a PS3 most of a second
    if (std::fscanf(f, "%d %u %d", &test.distance, &ports, &all) >= 1)
    {
      test.ports = ports;
      test.hash_regions = all;
      const auto wrong = Gprb::Session::ArmSyncTest(test);
      online_say(wrong ? wrong->c_str() : "the test of going back is on");
    }
    std::fclose(f);
  }
  online_say("the core has started");
  return true;
}

int online_top(const OnlineState& s, uint32_t* target)
{
  s_state = s;
  auto& system = Core::System::GetInstance();
  s_engine.next = ONLINE_FRAME;
  Online::GameAlive::Beat();
  Gprb::PadsOnLoopTop(system);
  Gprb::PadsWatchdog(Guard());
  if (!Gprb::Session::OnLoopTop(Guard()))
    return ONLINE_FRAME;
  *target = s_engine.target;
  return s_engine.next;
}
// Without an account the game's menu refuses its two buttons for playing online, and counts that (PPOM's debug.scratch[7],
// from 0x100 on). A PC has its launcher for the account; here the port asks right then
static void AskForAccount(std::optional<BrawlOnline::Engine::PhysRange> mailbox)
{
  static u32 seen, block;
  if (!mailbox)
    return;
  const u32 at = mailbox->phys_start;
  const auto word = [](u32 a) { const u8* p = online_ram(a, 4); return p ? u32(p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]) : 0; };
  if (!block)
  {
    for (u32 k = 1; k < 9 && !block; ++k)
      if (word(at - 0x24 * k) == 0x50504F4Du && word(at - 0x24 * k + 8) >> 16 == 0x24 * k)
        block = at - 0x24 * k;
    if (!block)
      return;
    seen = word(block + (word(block + 0x14) >> 16) + 0x34) >> 8;
  }
  const u32 now = word(block + (word(block + 0x14) >> 16) + 0x34) >> 8;
  if (now == seen)
    return;
  seen = now;
  if (Online::Client::GetUser().GetAppState() == Online::AppState::LoggedOut)
    online_need_account("Playing online needs a free Brawl Online account.\n\nSet it up now? The game restarts for this.");
}
// A test: debug/replay.txt names a recorded match, which the game then plays again; the core's log says where it differs
static void PlayAgain()
{
  static int wait;
  static std::string name, path;
  if (name.empty())
    name = std::string(s_folder) + "/../debug/replay.txt";
  if (++wait % 60 || !s_tests)
    return;
  FILE* f = std::fopen(name.c_str(), "r");
  if (!f)
    return;
  char text[256] = "";
  if (std::fgets(text, sizeof text, f))
    text[std::strcspn(text, "\r\n")] = 0;
  std::fclose(f);
  unlink(name.c_str());
  const auto wrong = Gprb::Replay::Playback::PlayFile(text, true, false);
  online_say(wrong ? wrong->c_str() : "plays a recorded match again");
}
void online_frame_end(const OnlineState& s)
{
  s_state = s;
  PlayAgain();
  if (Gprb::Session::OnFrameEnd(Guard()))
    return;
  Online::GameBridge::OnFrameEnd(Guard());
  AskForAccount(s_engine.MailboxRegion());
}
void online_loop_end(const OnlineState& s)
{
  s_state = s;
  Gprb::Session::OnLoopEnd(Guard());
}
bool online_drives()
{
  return Gprb::Session::DrivesLoop();
}
const char* online_where(int* players, int* most)
{
  const auto mode = Online::Client::SearchMode();
  const auto view = Online::Rooms::GetSnapshot().view;
  int in = 0, open = 0;
  if (view)
    for (const auto& slot : view->slots)
    {
      in += slot.player.has_value();
      open += slot.open || slot.player;
    }
  if (Gprb::Session::DrivesLoop())
  {
    using Mode = Online::Matchmaking::Mode;
    const int here = Gprb::Session::GetLobby().num_players;
    const bool room = view && !view->twos;
    const bool four = !room && mode && (*mode == Mode::Twos || *mode == Mode::Party);
    *most = std::max(room ? open : four ? 4 : 2, here);
    *players = std::max(here, 1);
    if (room)
      return "In a room match";
    if (four)
      return "In a 2v2 match";
    return !mode                    ? "In an online match" :
           *mode == Mode::Ranked   ? "In a Ranked match" :
           *mode == Mode::Unranked ? "In an Unranked match" :
           *mode == Mode::Direct   ? "In a Direct match" :
                                     "In an online match";
  }
  if (!view || !in)
    return nullptr;
  *players = in;
  *most = std::max(open, in);
  return view->twos ? "In a 2v2 party" : "In a room";
}
void online_match_made(const OnlineState& s)
{
  s_state = s;
  Gprb::Session::OnStageCreate(Guard());
}
void online_stage_file(const OnlineState& s)
{
  s_state = s;
  Gprb::Session::OnStageFileLoad(Guard());
}
void online_pads_read(const OnlineState& s)
{
  s_state = s;
  Gprb::PadsOnPadRead();
}
void online_pads_done(const OnlineState& s)
{
  s_state = s;
  Gprb::PadsOnPadThreadUpdated(Core::System::GetInstance());
}
void online_pad(int channel, uint8_t* r)
{
  ToRecord(Gprb::EngineHostPadRead(Core::System::GetInstance(), channel, Gprb::HostPadSource::Mapped, FromRecord(r)), r);
}
int online_motor(int channel)
{
  return Gprb::MotorPadOf(channel);
}
void online_stop()
{
  BrawlOnline::NotifyStopping();
  Online::Client::Shutdown();
}
