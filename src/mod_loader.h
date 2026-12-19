#pragma once
#include "../include/ufc3/mod_api.h"
#include "../include/ufc3/proportions.h"
#include "mod_reads.h"
#include <utility>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <mutex>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include <shared_mutex>
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")

namespace ufc3_mod {

// Only explicit command-line input can select executable code. Ignore saved cvars.
using Paths = std::vector<std::filesystem::path>;
inline std::optional<Paths> ParsePaths(const wchar_t* command) {
  int count = 0;
  std::unique_ptr<LPWSTR, decltype(&LocalFree)> args(CommandLineToArgvW(command, &count), LocalFree);
  if (!args) return std::nullopt;
  Paths paths;
  constexpr std::wstring_view key = L"--ufc3_mod_plugin=";
  for (int i = 1; i < count; ++i) {
    std::wstring_view arg(args.get()[i]);
    if (!arg.starts_with(L"--ufc3_mod_plugin")) continue;
    if (!arg.starts_with(key) || arg.size() == key.size()) return std::nullopt;
    paths.emplace_back(arg.substr(key.size()));
  }
  return paths;
}

inline bool Valid(const Ufc3ModV2& table) {
  return table.version == 2 && table.size == sizeof(table) &&
         table.on_frame && table.on_poll && table.commit_poll && table.neutral && table.shutdown;
}

// Start and stop on the app thread. UI and game callbacks can overlap.
class Loader {
  struct Module {
    HMODULE handle;
    bool controls = false;
    bool ai = false;
  };
  std::vector<Module> modules_;
  std::vector<Ufc3ControlsV1> controls_;
  Ufc3ModV2 ai_{};
  struct Shapes : Ufc3ProportionsV1 { const Ufc3BodyV1* body; } shapes_{};
  std::atomic<bool> shapes_ready_{};
  Ufc3InputV1 input_{};
  Ufc3InputV2 axes_{};
  Ufc3RightStickFnV1 right_{};
  Ufc3AppliedV2 applied_{};
  Ufc3RoundV1 round_{};
  Ufc3RematchV1 rematch_{};
  Ufc3DebugResetV1 debug_reset_{};
  Ufc3PositionsFnV1 positions_{};
  Ufc3HandsFnV1 hands_{};
  std::atomic<bool> ai_ready_{false};
  std::mutex ai_guard_;
  std::atomic<bool> ready_{false};
  std::shared_mutex lifetime_;

  bool InitAi(FARPROC fn) {
    Ufc3ModV2 table{};
    table.size = sizeof(table);
    if (reinterpret_cast<Ufc3InitV2>(fn)(2, &table) != 1) return false;
    modules_.back().ai = true;
    ai_ = table;  // Include the fixed shutdown prefix even on failed validation.
    return Valid(ai_);
  }

  bool InitControls(FARPROC fn) {
    Ufc3ControlsV1 table{};
    table.size = sizeof(table);
    using Entry = int32_t(__cdecl*)(uint32_t, Ufc3ControlsV1*);
    if (reinterpret_cast<Entry>(fn)(1, &table) != 1 || table.version != 1 ||
        table.size < offsetof(Ufc3ControlsV1, submission_input) || !table.shutdown) return false;
    if (table.size < offsetof(Ufc3ControlsV1, prevent_standup)) table.submission_input = nullptr;
    if (table.size < offsetof(Ufc3ControlsV1, block_transition)) table.prevent_standup = nullptr;
    if (table.size < sizeof(table)) table.block_transition = nullptr;
    modules_.back().controls = true;
    controls_.push_back(table);
    return table.draw && table.block_loss;
  }

 public:
  bool Load(const std::filesystem::path& path) {
    std::string error;
    return LoadAll(path.empty() ? Paths{} : Paths{path}, error);
  }

  bool LoadAll(const Paths& paths, std::string& error, const Ufc3SettingsV1* settings = nullptr) {
    error.clear();
    if (!modules_.empty()) {
      error = "plugins already loaded";
      return false;
    }
    auto reject = [&](const std::filesystem::path& path, const std::string& reason) {
      auto utf8 = path.u8string();
      error = std::string(utf8.begin(), utf8.end()) + ": " + reason;
      Stop();
      return false;
    };
    for (size_t i = 0; i < paths.size(); ++i) {
      const auto& path = paths[i];
      std::error_code ec;
      if (!path.is_absolute() || path.native().starts_with(L"\\") ||
          path.extension() != L".dll" || !std::filesystem::is_regular_file(path, ec))
        return reject(path, "expected an absolute local DLL path");
      for (size_t j = 0; j < i; ++j) {
        if (std::filesystem::equivalent(paths[j], path, ec) || ec)
          return reject(path, "duplicate or inaccessible plugin");
      }
    }

    // No callback is published until every interface has negotiated successfully.
    modules_.reserve(paths.size());
    controls_.reserve(paths.size());
    for (const auto& path : paths) {
      auto handle = LoadLibraryExW(path.c_str(), nullptr,
          LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
      if (!handle) return reject(path, "LoadLibraryEx failed " + std::to_string(GetLastError()));
      modules_.push_back({handle});
      auto controls = GetProcAddress(handle, "ufc3_mod_controls_v1");
      auto ai = GetProcAddress(handle, "ufc3_mod_init_v2");
      if (!controls && !ai) return reject(path, "no supported exports");
      if (ai && ai_.shutdown) return reject(path, "only one AI provider is allowed");
      if (controls && !InitControls(controls)) return reject(path, "invalid Controls v1 interface");
      if (ai && !InitAi(ai)) return reject(path, "invalid AI v2 interface");
      if (auto fn=GetProcAddress(handle, "ufc3_mod_proportions_v1")) {
        if (!controls || shapes_.bind) return reject(path, "one Controls provider may supply proportions");
        shapes_.size=sizeof(Ufc3ProportionsV1);
        if (reinterpret_cast<Ufc3ProportionsInitV1>(fn)(1,&shapes_)!=1 ||
            shapes_.size!=sizeof(Ufc3ProportionsV1) || shapes_.version!=1 ||
            !shapes_.bind || !shapes_.edit || !shapes_.patch)
          return reject(path, "invalid proportions v1 interface");
        if (auto init=GetProcAddress(handle,"ufc3_mod_body_v1")) {
          auto body=reinterpret_cast<Ufc3BodyInitV1>(init)();
          if (!body || body->size!=sizeof(*body) || body->version!=1 ||
              !body->edit || !body->group || !body->patch)
            return reject(path,"invalid body v1 interface");
          shapes_.body=body;
        }
      }
      if (ai) {
        input_ = reinterpret_cast<Ufc3InputV1>(GetProcAddress(handle, "ufc3_mod_input_v1"));
        axes_ = reinterpret_cast<Ufc3InputV2>(GetProcAddress(handle, "ufc3_mod_input_v2"));
        right_ = reinterpret_cast<Ufc3RightStickFnV1>(GetProcAddress(handle, "ufc3_mod_right_stick_v1"));
        applied_ = reinterpret_cast<Ufc3AppliedV2>(GetProcAddress(handle, "ufc3_mod_input_applied_v2"));
        if (auto bindReads = reinterpret_cast<Ufc3BindReadsV1>(GetProcAddress(handle, "ufc3_mod_reads_v1")))
          bindReads(&reads);
        debug_reset_ = reinterpret_cast<Ufc3DebugResetV1>(GetProcAddress(handle, "ufc3_mod_debug_reset_v1"));
        rematch_ = reinterpret_cast<Ufc3RematchV1>(GetProcAddress(handle, "ufc3_mod_rematch_v1"));
        round_ = reinterpret_cast<Ufc3RoundV1>(GetProcAddress(handle, "ufc3_mod_round_v1"));
        positions_ = reinterpret_cast<Ufc3PositionsFnV1>(GetProcAddress(handle, "ufc3_mod_positions_v1"));
        hands_ = reinterpret_cast<Ufc3HandsFnV1>(GetProcAddress(handle, "ufc3_mod_hands_v1"));
      }
    }
    if (settings) {
      for (const auto& module : modules_) {
        if (!module.controls) continue;
        auto bind = GetProcAddress(module.handle, "ufc3_mod_settings_v1");
        if (bind) reinterpret_cast<Ufc3BindSettingsV1>(bind)(settings);
      }
    }
    ai_ready_.store(ai_.shutdown != nullptr);
    ready_.store(!controls_.empty());
    shapes_ready_.store(shapes_.bind!=nullptr);
    return true;
  }

  bool Ready() const { return ready_.load(); }
  bool HasProportions() const { return shapes_ready_.load(); }
  template<class F> bool VisitProportions(F fn) {
    if (!HasProportions()) return false;
    std::shared_lock lock(lifetime_);
    if (!HasProportions()) return false;
    fn(std::as_const(shapes_));
    return true;
  }

  template<class F> bool Visit(F fn) {
    return VisitIndexed([&](size_t, const auto& table) { fn(table); });
  }

  template<class F> bool VisitIndexed(F fn) {
    return WithControls([&](auto tables) {
      for (size_t i = 0; i < tables.size(); ++i) fn(i, tables[i]);
    });
  }

  template<class F> bool WithControls(F fn) {
    if (!Ready()) return false;
    std::shared_lock lock(lifetime_);
    if (!Ready()) return false;
    fn(std::span<const Ufc3ControlsV1>(controls_));
    return true;
  }

  bool AiReady() const { return ai_ready_.load(); }

  // Called only within VisitAi, under the provider lifetime lock.
  int32_t ReadInput(const Ufc3FrameV1& frame, int side, Ufc3CpuInputV1& input) {
    return input_ ? input_(&frame, side, &input) : 0;
  }

  int32_t Propose(const Ufc3FrameV1& frame, int side, Ufc3CpuInputV2& out) {
    if (axes_) return axes_(&frame,side,&out);
    Ufc3CpuInputV1 legacy{};
    auto result = ReadInput(frame,side,legacy);
    out = {legacy.buttons,legacy.leftX,0};
    return result;
  }
  void Applied(const Ufc3FrameV1& frame, int side, const Ufc3CpuInputV2& out) {
    if (axes_ && applied_) applied_(&frame,side,&out);
  }
  bool RightStick(const Ufc3FrameV1& frame, int side, Ufc3RightStickV1& out) {
    return !axes_ || !right_ || (right_(&frame,side,&out)==1 && out.x!=INT16_MIN && out.y!=INT16_MIN);
  }
  bool Positions(const Ufc3FrameV1& frame, const Ufc3PositionsV1& coords) {
    return positions_ && positions_(&frame,&coords) == 1;
  }
  bool WantsHands() const { return hands_!=nullptr; }
  bool Hands(const Ufc3FrameV1& frame,uint32_t side,int facing,const Ufc3HandsV1* hands) {
    return hands_ && hands_(&frame,side,facing,hands)==1;
  }
  Ufc3DebugResetV1 DebugReset() const { return debug_reset_; }
  bool Rematch(uint64_t id, bool allowed) {
    return rematch_ && rematch_(id,allowed)==1 && allowed;
  }
  bool Round(uint32_t n, uint32_t phase) {
    return round_ && round_(n,phase) == 1;
  }

  // AI callbacks are serialized and cannot wait behind Settings or file I/O.
  template<class F> bool VisitAi(F fn) {
    std::unique_lock lock(ai_guard_, std::try_to_lock);
    return lock && AiReady() && fn(ai_);
  }

  void DrawProvider(const Ufc3UiV1& ui, const Ufc3FightV1& frame) {
    Visit([&](const auto& api) { api.draw(&ui, &frame); });
  }

  void Stop() {
    shapes_ready_.store(false);
    ready_.store(false);
    ai_ready_.store(false);
    std::scoped_lock lock(lifetime_, ai_guard_);
    shapes_={};
    while (!modules_.empty()) {
      auto module = modules_.back();
      if (module.ai && ai_.shutdown) ai_.shutdown();
      if (module.controls) {
        controls_.back().shutdown();
        controls_.pop_back();
      }
      FreeLibrary(module.handle);
      modules_.pop_back();
    }
    ai_ = {};
    input_ = nullptr;
    axes_ = nullptr;
    right_ = nullptr;
    applied_ = nullptr;
    round_ = nullptr;
    rematch_ = nullptr;
    debug_reset_ = nullptr;
    positions_ = nullptr;
    hands_ = nullptr;
  }
};

struct RoundClock {
  uint64_t match{}, raw{}, active{};
  uint32_t round{}, state{};

  bool rematch(uint64_t id, uint32_t n, uint64_t t, uint32_t phase) const {
    return id && match == id && n == 1 && phase == UFC3_ROUND_LIVE &&
           t == 0 && (round > 1 || raw > 0);
  }

  std::optional<uint64_t> update(uint64_t id, uint32_t n, uint64_t t, uint32_t phase) {
    if (!id || !n) return {};
    if (id != match) {
      if (n != 1) return {};
      *this = {id,t,t,n,phase};
      return active;
    }
    if (n < round || n > round+1 || state == UFC3_ROUND_FINISHED) return {};
    if (n == round && phase == UFC3_ROUND_LIVE && state != UFC3_ROUND_BREAK) {
      if (t < raw) return {};
      if (state == UFC3_ROUND_LIVE) active += t-raw;
    }
    raw = t;
    round = n;
    state = phase;
    return active;
  }
};

inline Loader provider;
inline std::atomic<uint32_t> bound{};
inline std::atomic<uint64_t> generation{};
inline bool GeneratorInput(uint32_t lr, uint32_t stack, uint32_t buttons, uint32_t axes) {
  return lr == 0x82BC130C && buttons == stack + 80 && axes == stack + 112;
}
void ClearInput(uint8_t* base, uint32_t brain, uint32_t buttons, uint32_t axes);
bool Poll(uint8_t* base, double selector, int& result);
inline double PollValue(double selector, bool sent, int value) {
  return sent ? double(value) : selector==6300 ? 0.5 : 0.0;
}

inline bool Enabled() { return provider.AiReady(); }

inline int Side(int corner) { return 1 - corner; }

inline bool Eligible(const Ufc3FrameV1& frame, int corner, int id) {
  return frame.generation && frame.phase == UFC3_LIVE && (corner == 0 || corner == 1) &&
         id > 0 && frame.fighters[Side(corner)].cpu && frame.fighters[Side(corner)].id == id &&
         frame.fighters[corner].id > 0 && frame.fighters[corner].id != id;
}

template<class Call, class Refresh, class Commit = std::nullptr_t>
bool Checked(const Ufc3FrameV1& frame, int corner, int id, Call call, Refresh refresh,
             bool poll = false, Commit commit = nullptr) {
  if (!Eligible(frame, corner, id)) return false;
  return provider.VisitAi([&](const auto& api) {
    if (call(api, Side(corner)) != 1) return false;
    auto now = refresh();
    if (!Enabled() || !Eligible(now, corner, id) || frame.generation != now.generation ||
        frame.linked != now.linked || frame.tick != now.tick) return false;
    for (int i : {0, 1}) {
      auto a = frame.fighters[i], b = now.fighters[i];
      if (a.id != b.id || a.cpu != b.cpu || a.position != b.position) return false;
    }
    if (poll) api.commit_poll();
    if constexpr (!std::is_same_v<Commit,std::nullptr_t>) commit();
    return true;
  });
}

inline std::optional<int16_t> StickX(Ufc3CpuInputV1 input, float facing) {
  if (!input.leftX) return 0;
  if (input.leftX == INT16_MIN || (facing != 1.f && facing != -1.f)) return std::nullopt;
  return int16_t(input.leftX * int(facing));
}

template<class Write, class Refresh, class Sample = std::nullptr_t>
bool ApplyInput(const Ufc3FrameV1& frame, int corner, int id, float facing, Write write, Refresh refresh,
                Sample sample = nullptr) {
  Ufc3CpuInputV2 proposed{};
  Ufc3RightStickV1 right{};
  std::optional<int16_t> x;
  auto read = [&](const auto&, int side) {
    if constexpr (!std::is_same_v<Sample,std::nullptr_t>) {
      if (provider.WantsHands()) {
        Ufc3HandsV1 pose{};
        provider.Hands(frame,side,facing==1.f ? 1 : facing==-1.f ? -1 : 0,sample(side,pose) ? &pose : nullptr);
      }
    }
    if (provider.Propose(frame,side,proposed) != 1 || proposed.leftY == INT16_MIN) return 0;
    if (!provider.RightStick(frame,side,right)) return 0;
    x = StickX({proposed.buttons,proposed.leftX},facing);
    return x ? 1 : 0;
  };
  return Checked(frame,corner,id,read,refresh,false,[&] {
    write(proposed.buttons,*x,proposed.leftY,right);
    provider.Applied(frame,Side(corner),proposed);
  });
}

template<class Refresh>
bool Input(const Ufc3FrameV1& frame, int corner, int id, Ufc3CpuInputV1& mask, Refresh refresh) {
  Ufc3CpuInputV1 proposed{};
  auto read = [&](const auto&, int side) { return provider.ReadInput(frame, side, proposed); };
  if (!Checked(frame, corner, id, read, refresh)) return false;
  mask = proposed;
  return true;
}

template<class Refresh>
bool Neutral(const Ufc3FrameV1& frame, int corner, int id, Refresh refresh) {
  return Checked(frame, corner, id, [&](const auto& api, int side) { return api.neutral(&frame, side); }, refresh);
}

template<class Refresh>
bool Dispatch(const Ufc3FrameV1& frame, int corner, int id, int script, double selector,
              int& result, Refresh refresh) {
  if (script < 0 || !std::isfinite(selector) || selector < INT32_MIN ||
      selector > INT32_MAX || std::trunc(selector) != selector) return false;
  int32_t value{};
  auto poll = [&](const auto& api, int side) { return api.on_poll(&frame, side, script, int32_t(selector), &value); };
  if (!Checked(frame, corner, id, poll, refresh, true)) return false;
  result = value;
  return true;
}

}  // namespace ufc3_mod
