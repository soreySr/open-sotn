#include "requiem/json.h"

namespace rq {
namespace {

const Json& null_json() {
  static const Json n;
  return n;
}

struct Parser {
  std::string_view t;
  size_t i = 0;
  std::string err;

  int line() const {
    int l = 1;
    for (size_t k = 0; k < i && k < t.size(); ++k) l += t[k] == '\n';
    return l;
  }
  bool fail(const std::string& what) {
    if (err.empty()) err = "line " + std::to_string(line()) + ": " + what;
    return false;
  }
  void ws() {
    while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r')) ++i;
  }
  bool lit(std::string_view w) {
    if (t.substr(i, w.size()) != w) return false;
    i += w.size();
    return true;
  }
  bool str(std::string& out) {
    if (i >= t.size() || t[i] != '"') return fail("expected a string");
    ++i;
    while (i < t.size() && t[i] != '"') {
      char c = t[i++];
      if (c == '\\' && i < t.size()) {
        const char e = t[i++];
        switch (e) {
          case 'n': c = '\n'; break;
          case 't': c = '\t'; break;
          case 'r': c = '\r'; break;
          case 'b': c = '\b'; break;
          case 'f': c = '\f'; break;
          case 'u': {
            if (i + 4 > t.size()) return fail("bad \\u escape");
            const unsigned v = unsigned(std::stoul(std::string(t.substr(i, 4)), nullptr, 16));
            i += 4;
            if (v < 0x80) { out += char(v); continue; }
            out += "\\u" + std::string(t.substr(i - 4, 4));
            continue;
          }
          default: c = e; break;
        }
      }
      out += c;
    }
    if (i >= t.size()) return fail("unterminated string");
    ++i;
    return true;
  }
  bool value(Json& v, int depth) {
    if (depth > 64) return fail("nested too deeply");
    ws();
    if (i >= t.size()) return fail("unexpected end");
    const char c = t[i];
    if (c == '{') {
      v.type = Json::Type::Object;
      ++i;
      ws();
      if (i < t.size() && t[i] == '}') { ++i; return true; }
      while (true) {
        ws();
        std::string key;
        if (!str(key)) return false;
        ws();
        if (i >= t.size() || t[i] != ':') return fail("expected ':'");
        ++i;
        if (!value(v.o[key], depth + 1)) return false;
        ws();
        if (i < t.size() && t[i] == ',') { ++i; continue; }
        if (i < t.size() && t[i] == '}') { ++i; return true; }
        return fail("expected ',' or '}'");
      }
    }
    if (c == '[') {
      v.type = Json::Type::Array;
      ++i;
      ws();
      if (i < t.size() && t[i] == ']') { ++i; return true; }
      while (true) {
        v.a.emplace_back();
        if (!value(v.a.back(), depth + 1)) return false;
        ws();
        if (i < t.size() && t[i] == ',') { ++i; continue; }
        if (i < t.size() && t[i] == ']') { ++i; return true; }
        return fail("expected ',' or ']'");
      }
    }
    if (c == '"') { v.type = Json::Type::String; return str(v.s); }
    if (lit("true")) { v.type = Json::Type::Bool; v.b = true; return true; }
    if (lit("false")) { v.type = Json::Type::Bool; v.b = false; return true; }
    if (lit("null")) { v.type = Json::Type::Null; return true; }
    // Number.
    const size_t start = i;
    if (i < t.size() && (t[i] == '-' || t[i] == '+')) ++i;
    while (i < t.size() && ((t[i] >= '0' && t[i] <= '9') || t[i] == '.' || t[i] == 'e' || t[i] == 'E' ||
                            t[i] == '-' || t[i] == '+'))
      ++i;
    if (i == start) return fail(std::string("unexpected '") + c + "'");
    // Hand-rolled (no locale): integer part, fraction, exponent.
    std::string_view num = t.substr(start, i - start);
    double sign = 1, val = 0, frac = 0.1;
    size_t k = 0;
    if (num[k] == '-' || num[k] == '+') { sign = num[k] == '-' ? -1 : 1; ++k; }
    for (; k < num.size() && num[k] >= '0' && num[k] <= '9'; ++k) val = val * 10 + (num[k] - '0');
    if (k < num.size() && num[k] == '.')
      for (++k; k < num.size() && num[k] >= '0' && num[k] <= '9'; ++k, frac /= 10) val += (num[k] - '0') * frac;
    if (k < num.size() && (num[k] == 'e' || num[k] == 'E')) {
      ++k;
      int es = 1, e = 0;
      if (k < num.size() && (num[k] == '-' || num[k] == '+')) { es = num[k] == '-' ? -1 : 1; ++k; }
      for (; k < num.size() && num[k] >= '0' && num[k] <= '9'; ++k) e = e * 10 + (num[k] - '0');
      for (int q = 0; q < e; ++q) val = es > 0 ? val * 10 : val / 10;
    }
    if (k != num.size()) return fail("bad number");
    v.type = Json::Type::Number;
    v.n = sign * val;
    return true;
  }
};

}  // namespace

const Json& Json::operator[](const std::string& key) const {
  if (type != Type::Object) return null_json();
  const auto it = o.find(key);
  return it == o.end() ? null_json() : it->second;
}

bool parse_json(std::string_view text, Json& out, std::string& error) {
  Parser p;
  p.t = text;
  Json v;
  if (!p.value(v, 0)) { error = p.err; return false; }
  p.ws();
  if (p.i != text.size()) { error = "line " + std::to_string(p.line()) + ": extra text after the value"; return false; }
  out = std::move(v);
  return true;
}

}  // namespace rq
