#pragma once

#include <algorithm>
#include <charconv>
#include <optional>
#include <span>
#include <string_view>

namespace ufc3_direct {

constexpr bool IsCaf(int id) { return id >= 1200 && id < 1240; }

struct Candidate { int id, cls; };

inline bool UniquePick(std::span<const Candidate> rows, int id, int cls) {
  bool found = false;
  for (auto row : rows) {
    if (row.id != id) continue;
    if (found || row.cls != cls) return false;
    found = true;
  }
  return found;
}

struct Spec {
  int red = 0, blue = 0, cls = 0;
  bool pride = false, practice = false;
  int red_pad = -1, blue_pad = -1;

  void SwapCorners() {
    std::swap(red, blue);
    std::swap(red_pad, blue_pad);
  }
};

inline bool Matches(const Spec& spec, int red, int blue, int a, int b) {
  return spec.red == red && spec.blue == blue && spec.red_pad == a && spec.blue_pad == b;
}

inline std::optional<Spec> Parse(std::string_view text) {
  constexpr std::string_view classes[] = {"hw", "lhw", "mw", "ww", "lw", "fw", "bw"};
  Spec s;
  bool has_class = false, has_rules = false, has_pad = false, has_mode = false;
  for (;;) {
    const auto comma = text.find(',');
    const auto item = text.substr(0, comma);
    const auto colon = item.find(':');
    if (colon == item.npos) return {};
    const auto key = item.substr(0, colon), value = item.substr(colon + 1);
    if (key == "red" || key == "blue") {
      int& id = key == "red" ? s.red : s.blue;
      if (id) return {};
      const auto end = value.data() + value.size();
      auto result = std::from_chars(value.data(), end, id);
      if (result.ec != std::errc{} || result.ptr != end || id <= 0 ||
          id >= 1240) return {};
    } else if (key == "class" && !has_class) {
      has_class = true;
      const auto it = std::ranges::find(classes, value);
      if (it == std::end(classes)) return {};
      s.cls = int(it - classes);
    } else if (key == "rules" && !has_rules) {
      has_rules = true;
      if (value != "ufc" && value != "pride") return {};
      s.pride = value == "pride";
    } else if (key == "mode" && !has_mode) {
      has_mode = true;
      if (value != "exhibition" && value != "practice") return {};
      s.practice = value == "practice";
    } else if (key == "pad" && !has_pad) {
      has_pad = true;
      if (value == "red") s.red_pad = 0;
      else if (value == "blue") s.blue_pad = 0;
      else if (value == "both") { s.red_pad = 0; s.blue_pad = 1; }
      else if (value != "none") return {};
    } else {
      return {};
    }
    if (comma == text.npos) break;
    text.remove_prefix(comma + 1);
  }
  if (!s.red || !s.blue || s.red == s.blue) return {};
  if (s.pride && (s.cls == 1 || s.cls > 4)) return {};
  return s;
}

}  // namespace ufc3_direct
