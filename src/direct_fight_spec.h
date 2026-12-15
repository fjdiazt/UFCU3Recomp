#pragma once
#include <charconv>
#include <optional>
#include <span>
#include <string_view>

namespace ufc3_direct {
struct Spec { int red, blue; };
inline bool Matches(Spec spec, int red, int blue, int a, int b) {
  return spec.red == red && spec.blue == blue && a == -1 && b == -1;
}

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

inline std::optional<Spec> Parse(std::string_view text) {
  Spec spec{};
  auto read = [&](std::string_view prefix, int& id) {
    if (!text.starts_with(prefix)) return false;
    text.remove_prefix(prefix.size());
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), id);
    if (error != std::errc{} || id <= 0 || id >= 1200) return false;
    text.remove_prefix(end - text.data());
    return true;
  };
  if (!read("red:", spec.red) || !read(",blue:", spec.blue) || spec.red == spec.blue ||
      text != ",rules:pride,class:hw,pad:none") return std::nullopt;
  return spec;
}
}  // namespace ufc3_direct
