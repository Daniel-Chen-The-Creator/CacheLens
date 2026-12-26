#pragma once

#include <cstdint>
#include <iosfwd>
#include <optional>
#include <string_view>

namespace cachelens {

// Require the entire token to represent one unsigned decimal or 0x number.
std::uint64_t parse_number(std::string_view token);
std::optional<std::uint64_t> next_address(std::istream& input, std::uint64_t& line_number);

}  // namespace cachelens
