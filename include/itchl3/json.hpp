#pragma once

// A minimal JSON writer for the reports: objects, arrays, strings and unsigned integers.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace itchl3 {

class Json {
 public:
  Json& begin_object(std::string_view key = {});
  Json& end_object();
  Json& begin_array(std::string_view key = {});
  Json& end_array();
  Json& value(std::string_view key, std::string_view s);
  Json& value(std::string_view key, const char* s) { return value(key, std::string_view(s)); }
  Json& value(std::string_view key, std::uint64_t n);
  Json& value(std::string_view key, bool b);
  Json& null(std::string_view key);
  const std::string& str() const noexcept { return out_; }

 private:
  void key(std::string_view k);
  std::string out_;
  std::vector<bool> first_;  // per open container: no element written yet
};

std::string json_escape(std::string_view s);

}  // namespace itchl3
