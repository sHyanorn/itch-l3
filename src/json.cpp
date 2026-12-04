#include "itchl3/json.hpp"

namespace itchl3 {

namespace {

// Length of the well-formed UTF-8 sequence that starts at s[i] (RFC 3629, section 4), or 0.
std::size_t utf8_length(std::string_view s, std::size_t i) {
  const auto at = [&](std::size_t k) { return static_cast<unsigned char>(s[i + k]); };
  const unsigned char b = at(0);
  std::size_t n = 0;
  unsigned char lo = 0x80, hi = 0xBF;  // allowed range of the second byte
  if (b >= 0xC2 && b <= 0xDF) {
    n = 2;
  } else if (b >= 0xE0 && b <= 0xEF) {
    n = 3;
    if (b == 0xE0) lo = 0xA0;  // no overlong forms
    if (b == 0xED) hi = 0x9F;  // no surrogates
  } else if (b >= 0xF0 && b <= 0xF4) {
    n = 4;
    if (b == 0xF0) lo = 0x90;
    if (b == 0xF4) hi = 0x8F;  // nothing above U+10FFFF
  } else {
    return 0;
  }
  if (i + n > s.size() || at(1) < lo || at(1) > hi) return 0;
  for (std::size_t k = 2; k < n; ++k) {
    if (at(k) < 0x80 || at(k) > 0xBF) return 0;
  }
  return n;
}

}  // namespace

std::string json_escape(std::string_view s) {
  constexpr char kHex[] = "0123456789abcdef";
  std::string r = "\"";
  for (std::size_t i = 0; i < s.size();) {
    const char c = s[i];
    const auto u = static_cast<unsigned char>(c);
    if (c == '"' || c == '\\') {
      r += '\\';
      r += c;
    } else if (u < 0x20) {  // JSON requires these escaped
      r += "\\u00";
      r += kHex[u >> 4];
      r += kHex[u & 0xF];
    } else if (u < 0x80) {
      r += c;
    } else if (const std::size_t n = utf8_length(s, i); n > 0) {
      r.append(s.substr(i, n));
      i += n;
      continue;
    } else {
      r += "\\ufffd";  // a byte that is not part of well-formed UTF-8
    }
    ++i;
  }
  return r + "\"";
}

void Json::key(std::string_view k) {
  if (!first_.empty()) {
    if (!first_.back()) out_ += ',';
    first_.back() = false;
  }
  if (!k.empty()) {
    out_ += json_escape(k);
    out_ += ':';
  }
}

Json& Json::begin_object(std::string_view k) {
  key(k);
  out_ += '{';
  first_.push_back(true);
  return *this;
}

Json& Json::end_object() {
  out_ += '}';
  first_.pop_back();
  return *this;
}

Json& Json::begin_array(std::string_view k) {
  key(k);
  out_ += '[';
  first_.push_back(true);
  return *this;
}

Json& Json::end_array() {
  out_ += ']';
  first_.pop_back();
  return *this;
}

Json& Json::value(std::string_view k, std::string_view s) {
  key(k);
  out_ += json_escape(s);
  return *this;
}

Json& Json::value(std::string_view k, std::uint64_t n) {
  key(k);
  out_ += std::to_string(n);
  return *this;
}

Json& Json::value(std::string_view k, bool b) {
  key(k);
  out_ += b ? "true" : "false";
  return *this;
}

Json& Json::null(std::string_view k) {
  key(k);
  out_ += "null";
  return *this;
}

}  // namespace itchl3
