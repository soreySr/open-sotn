#pragma once
// A small JSON reader for content packs: objects, arrays, strings (with the
// usual escapes; \u escapes kept as-is outside ASCII), numbers, true,
// false, null. No dependencies.
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace rq {

struct Json {
  enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
  bool b = false;
  double n = 0;
  std::string s;
  std::vector<Json> a;
  std::map<std::string, Json> o;

  bool is_object() const { return type == Type::Object; }
  bool is_array() const { return type == Type::Array; }
  bool is_string() const { return type == Type::String; }
  bool is_number() const { return type == Type::Number; }
  // Member of an object (a null value if missing or not an object).
  const Json& operator[](const std::string& key) const;
  bool has(const std::string& key) const { return is_object() && o.count(key); }
  int as_int(int fallback = 0) const { return is_number() ? int(n) : fallback; }
  std::string as_string(const std::string& fallback = "") const { return is_string() ? s : fallback; }
  bool as_bool(bool fallback = false) const { return type == Type::Bool ? b : fallback; }
};

// Parses `text`; false (with a message naming the line) on a syntax error.
bool parse_json(std::string_view text, Json& out, std::string& error);

}  // namespace rq
