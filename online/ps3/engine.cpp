// The online service's core on a PS3: what it wants of the game's machine (Engine) and of the program around it (Host), and the
// places in the game's main loop where it is asked. The other half: the port's ps3/src/pack_net.cpp; what they share: online.h.
// A PS3 plays without going back in time, so what the core keeps and puts back of the game's memory is nothing here: the players
// wait for each other's controllers (RollbackMax 0), and no picture is played twice.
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
  void SetRollbackResimulating(bool again) override { m_again = again; }
  void SetRollbackLoadWait(bool) override {}
  void SetRollbackAudioWaits(bool) override {}
  void AddRollbackAudioPause(s64) override {}
  // The PS3's screen sets the pace: the session's own means are its waits at the loop's head
  void SetRollbackSpeedAdjustment(double) override {}
  void AdvanceThrottle(DT) override {}
  void SetPresentPacing(bool) override {}
  void SetPacedSleepLead(PacedSleepLead) override {}
  void ResetThrottleToNow() override {}
  void BeginRollbackBurst() override {}
  DT TakeMaxBehindSchedule() override { return DT::zero(); }
  std::optional<TimePoint> ScheduledHostTime() override { return std::nullopt; }
  void SleepUntil(TimePoint t) override { std::this_thread::sleep_until(t); }

  void BeginRegionMode(const Ranges&, const Ranges&) override { m_saves = 0; }
  void EndRegionMode() override { m_saves = 0; }
  void ToggleFrameSave() override {}
  void SaveFrame(s64) override { ++m_saves; }
  bool LoadFrame(int) override { return false; }
  int SlotsBackForTag(s64) const override { return -1; }
  int RingCount() const override { return 0; }
  std::optional<PhysRange> MailboxRegion() const override { return m_mailbox; }
  void SetMailboxRegion(u32 a, u32 n) override
  {
    if (n)
      m_mailbox = PhysRange{a & 0x1FFFFFFF, (a & 0x1FFFFFFF) + n};
    else
      m_mailbox.reset();
  }
  std::vector<std::pair<std::string, double>> SnapshotStats() const override { return {{"save_count", double(m_saves)}}; }
  std::vector<std::pair<u32, u64>> PartialGranuleSkips() const override { return {}; }

private:
  bool m_again = false;
  u64 m_saves = 0;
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
  void MarkDirty(u32, u32) override {}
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

bool online_start(const char* folder)
{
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
void online_frame_end(const OnlineState& s)
{
  s_state = s;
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
