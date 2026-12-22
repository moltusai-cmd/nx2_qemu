// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <sstream>
#include <string>
#include <string_view>

namespace fmt {

inline void FormatNext(std::ostringstream& os, std::string_view& sv) {
    os << sv;
    sv = {};
}

template <typename T, typename... Rest>
inline void FormatNext(std::ostringstream& os, std::string_view& sv, T&& val, Rest&&... rest) {
    const std::size_t pos = sv.find("{}");
    if (pos == std::string_view::npos) {
        os << sv;
        sv = {};
        return;
    }
    os << sv.substr(0, pos) << std::forward<T>(val);
    sv.remove_prefix(pos + 2);
    FormatNext(os, sv, std::forward<Rest>(rest)...);
}

template <typename... Args>
inline std::string format(std::string_view fmt_str, Args&&... args) {
    std::ostringstream os;
    std::string_view sv = fmt_str;
    FormatNext(os, sv, std::forward<Args>(args)...);
    return os.str();
}

} // namespace fmt
