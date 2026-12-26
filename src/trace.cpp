#include "cachelens/trace.hpp"

#include <charconv>
#include <istream>
#include <stdexcept>
#include <string>
#include <system_error>

namespace cachelens {

std::uint64_t parse_number(std::string_view token) {
    int base = 10;
    if (token.substr(0, 2) == "0x" || token.substr(0, 2) == "0X") {
        base = 16;
        token.remove_prefix(2);
    }
    if (token.empty()) {
        throw std::invalid_argument("expected digits");
    }
    std::uint64_t number = 0;
    const auto* end = token.data() + token.size();
    const auto result = std::from_chars(token.data(), end, number, base);
    if (result.ec == std::errc::result_out_of_range) {
        throw std::invalid_argument("number exceeds the unsigned 64-bit range");
    }
    if (result.ec != std::errc{} || result.ptr != end) {
        throw std::invalid_argument("expected an unsigned decimal or 0x hexadecimal number");
    }
    return number;
}

std::optional<std::uint64_t> next_address(std::istream& input, std::uint64_t& line_number) {
    constexpr std::string_view spaces = " \t\r\n\f\v";
    std::string line;
    while (std::getline(input, line)) {
        ++line_number;
        const auto start = line.find_first_not_of(spaces);
        if (start == std::string::npos) {
            continue;
        }
        const auto length = line.find_last_not_of(spaces) - start + 1;
        try {
            return parse_number(std::string_view(line).substr(start, length));
        } catch (const std::invalid_argument& e) {
            throw std::invalid_argument("trace line " + std::to_string(line_number) + ": " + e.what());
        }
    }
    if (input.bad() || !input.eof()) {
        throw std::runtime_error("failed to read trace");
    }
    return std::nullopt;
}

}  // namespace cachelens
