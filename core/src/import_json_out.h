#pragma once
// Writing JSON for the importer the way Python's json.dump(..., indent=N)
// lays it out (fields in the order added, ASCII only), so imported files
// can be compared byte for byte with the reference converters in tools/.
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace rq {

struct JsonOut {
  enum Kind { kInt, kText, kList, kRecord } kind = kInt;
  long long n = 0;
  std::string s;
  std::vector<JsonOut> list;
  std::vector<std::pair<std::string, JsonOut>> fields;

  static JsonOut of(long long v) { JsonOut d; d.n = v; return d; }
  static JsonOut of(const std::string& v) { JsonOut d; d.kind = kText; d.s = v; return d; }
  static JsonOut record() { JsonOut d; d.kind = kRecord; return d; }
  static JsonOut array() { JsonOut d; d.kind = kList; return d; }
  JsonOut& add(const std::string& k, JsonOut v) { fields.emplace_back(k, std::move(v)); return *this; }
};

inline void json_quote(std::string& out, const std::string& s) {
  out += '"';
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { out += '\\'; out += char(c); }
    else if (c < 0x20 || c > 0x7E) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); out += b; }
    else out += char(c);
  }
  out += '"';
}

inline void json_emit(std::string& out, const JsonOut& d, int depth, int indent) {
  const std::string pad(size_t((depth + 1) * indent), ' '), end(size_t(depth * indent), ' ');
  switch (d.kind) {
    case JsonOut::kInt: out += std::to_string(d.n); break;
    case JsonOut::kText: json_quote(out, d.s); break;
    case JsonOut::kList:
      if (d.list.empty()) { out += "[]"; break; }
      out += "[\n";
      for (size_t i = 0; i < d.list.size(); ++i) {
        out += pad;
        json_emit(out, d.list[i], depth + 1, indent);
        out += i + 1 < d.list.size() ? ",\n" : "\n";
      }
      out += end + "]";
      break;
    case JsonOut::kRecord:
      if (d.fields.empty()) { out += "{}"; break; }
      out += "{\n";
      for (size_t i = 0; i < d.fields.size(); ++i) {
        out += pad;
        json_quote(out, d.fields[i].first);
        out += ": ";
        json_emit(out, d.fields[i].second, depth + 1, indent);
        out += i + 1 < d.fields.size() ? ",\n" : "\n";
      }
      out += end + "}";
      break;
  }
}

}  // namespace rq
