#pragma once

#include <string_view>

namespace twrp {

// The first record is usually "action@path". Only visit complete KEY=VALUE records.
template <typename Visitor>
void ForEachUeventField(std::string_view message, Visitor&& visit) {
  for (auto end = message.find('\0'); end != std::string_view::npos;
       end = message.find('\0')) {
    const auto field = message.substr(0, end);
    message.remove_prefix(end + 1);
    const auto separator = field.find('=');
    if (separator != std::string_view::npos && separator != 0) {
      visit(field.substr(0, separator), field.substr(separator + 1));
    }
  }
}

}  // namespace twrp
