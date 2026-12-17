#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>
#include <toml++/toml.hpp>

namespace ufc3_settings_menu {
namespace toml_lines {

// "" = parses; else "line N: description".
inline std::string ParseError(const std::string& text, toml::table& result) {
#if TOML_EXCEPTIONS
  try {
    result = toml::parse(text);
    return {};
  } catch (const toml::parse_error& e) {
    return "line " + std::to_string(e.source().begin.line) + ": " + std::string(e.description());
  }
#else
  auto r = toml::parse(text);
  if (r) { result = std::move(r).table(); return {}; }
  return "line " + std::to_string(r.error().source().begin.line) + ": " +
         std::string(r.error().description());
#endif
}

// A TOML basic string: "..." with \ and " escaped (a raw backslash is an invalid escape).
inline std::string Quote(const std::string& v) {
  std::string out = "\"";
  for (char c : v) {
    if (c == '\\' || c == '"') out += '\\';
    out += c;
  }
  return out + "\"";
}

struct Lines {
  struct Line { std::string text, ending; };
  std::vector<Line> lines;
  bool bom = false;
  std::string eol = "\r\n";  // the launcher writes CRLF
  bool had_file = false;

  bool Load(const std::filesystem::path& path) {
    lines.clear();
    bom = false;
    eol = "\r\n";
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    had_file = in.is_open();
    if (!had_file) {
      std::error_code ec;
      return !std::filesystem::exists(path, ec) && !ec;
    }
    const auto size = in.tellg();
    if (size < 0) return false;
    std::string text(static_cast<size_t>(size), '\0');
    if (!in.seekg(0).read(text.data(), size)) return false;
    bom = text.rfind("\xEF\xBB\xBF", 0) == 0;
    if (text.find('\n') != std::string::npos && text.find("\r\n") == std::string::npos) eol = "\n";
    size_t pos = bom ? 3 : 0;
    while (pos < text.size()) {
      const size_t nl = text.find('\n', pos);
      const bool crlf = nl != std::string::npos && nl > pos && text[nl - 1] == '\r';
      auto line = text.substr(pos, nl - pos - crlf);
      if (line.find('\r') != std::string::npos) return false;
      lines.push_back({std::move(line), nl == std::string::npos ? "" : crlf ? "\r\n" : "\n"});
      if (nl == std::string::npos) break;
      pos = nl + 1;
    }
    return true;
  }

  // Top-level keys only: the line index of "key = ...", stopping at the first [table] header.
  int Find(const std::string& key, int* first_table = nullptr) const {
    if (first_table) *first_table = -1;
    for (int i = 0; i < int(lines.size()); ++i) {
      const std::string& l = lines[i].text;
      size_t s = l.find_first_not_of(" \t");
      if (s == std::string::npos || l[s] == '#') continue;
      if (l[s] == '[') {
        if (first_table) *first_table = i;
        return -1;
      }
      if (l.compare(s, key.size(), key) != 0) continue;
      size_t e = l.find_first_not_of(" \t", s + key.size());
      if (e != std::string::npos && l[e] == '=') return i;
    }
    return -1;
  }

  // The value as text: a "..." string unescaped, anything else with a trailing # comment cut.
  std::optional<std::string> Get(const std::string& key) const {
    int i = Find(key);
    if (i < 0) return std::nullopt;
    std::string v = lines[i].text.substr(lines[i].text.find('=') + 1);
    v.erase(0, v.find_first_not_of(" \t"));
    if (!v.empty() && v[0] == '"') {
      std::string out;
      for (size_t k = 1; k < v.size(); ++k) {
        if (v[k] == '\\' && k + 1 < v.size()) {
          out += v[++k];
        } else if (v[k] == '"') {
          break;
        } else {
          out += v[k];
        }
      }
      return out;
    }
    if (size_t h = v.find('#'); h != std::string::npos) v.erase(h);
    while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
    return v;
  }

  void Set(const std::string& key, const std::string& raw) {
    int table = -1;
    int i = Find(key, &table);
    std::string line = key + " = " + raw;
    if (i >= 0) {
      lines[i].text = line;
    } else if (table >= 0) {
      lines.insert(lines.begin() + table, Line{line, eol});
    } else {
      if (!lines.empty() && lines.back().ending.empty()) lines.back().ending = eol;
      lines.push_back({line, eol});
    }
  }

  std::string Text() const {
    std::string text = bom ? "\xEF\xBB\xBF" : "";
    if (!had_file) text = "# Undisputed Ultimate Edition settings (the launcher's Settings tab and F4 in game)" + eol;
    for (const auto& l : lines) text += l.text + l.ending;
    return text;
  }

  bool Save(const std::filesystem::path& path, std::string* error,
            const std::string& key = {}, uint32_t expected = 0) const {
    const auto text = Text();
    toml::table result;
    if (std::string e = ParseError(text, result); !e.empty()) {
      *error = "not saved, the result would not parse (" + e + ")";
      return false;
    }
    if (!key.empty() && result[key].value_exact<int64_t>() != expected) return false;
    auto tmp = path;
    tmp += ".tmp";
    {
      std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
      if (!out) {
        *error = "could not write " + tmp.string();
        return false;
      }
      out << text;
      if (!out.flush()) {
        *error = "could not write " + tmp.string();
        return false;
      }
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);  // replaces (MoveFileEx REPLACE_EXISTING)
    if (ec) {
      std::filesystem::remove(tmp, ec);
      *error = "could not replace ufc3.toml (open in another program?)";
      return false;
    }
    return true;
  }
};

inline std::string PreferenceKey(const char* suffix) {
  if (!suffix || *suffix < 'a' || *suffix > 'z') return {};
  for (size_t i = 1; suffix[i]; ++i) {
    const char c = suffix[i];
    if (i >= 64 || !(('a' <= c && c <= 'z') || ('0' <= c && c <= '9') || c == '_')) return {};
  }
  return std::string("ufc3_plugin_") + suffix;
}

}  // namespace toml_lines

inline int32_t ReadPreference(const std::filesystem::path& path, const char* suffix,
                              uint32_t* out) noexcept try {
  if (!out) return 0;
  *out = 0;
  const auto key = toml_lines::PreferenceKey(suffix);
  toml_lines::Lines file;
  toml::table parsed;
  if (key.empty() || !file.Load(path) || !file.had_file ||
      !toml_lines::ParseError(file.Text(), parsed).empty()) return 0;
  const auto value = parsed[key].value_exact<int64_t>();
  if (!value || *value < 0 || *value > UINT32_MAX) return 0;
  *out = static_cast<uint32_t>(*value);
  return 1;
} catch (...) { return 0; }

inline int32_t WritePreference(const std::filesystem::path& path, const char* suffix,
                               uint32_t value) noexcept try {
  const auto key = toml_lines::PreferenceKey(suffix);
  toml_lines::Lines file;
  toml::table parsed;
  if (key.empty() || !file.Load(path) || !toml_lines::ParseError(file.Text(), parsed).empty()) return 0;
  // A line resembling a key inside a multiline string is not an assignment.
  auto raw = std::to_string(value);
  const int line = file.Find(key);
  if (auto node = parsed.get(key)) {
    const auto& source = node->source();
    if (line < 0 || source.begin.line != line + 1 || source.end.line != source.begin.line) return 0;
    const auto& previous = file.lines[line].text;
    const auto hash = previous.find('#', source.end.column - 1);
    if (hash != std::string::npos) raw += " " + previous.substr(hash);
  } else if (line >= 0) {
    return 0;
  }
  file.Set(key, raw);
  std::string error;
  return file.Save(path, &error, key, value);
} catch (...) { return 0; }

}  // namespace ufc3_settings_menu
