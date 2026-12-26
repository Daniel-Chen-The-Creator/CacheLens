#include "cachelens/matrix.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace cachelens {

const char* name(Order order) noexcept {
    if (order == Order::row) return "row";
    return order == Order::column ? "column" : "blocked";
}

std::vector<std::uint64_t> matrix_addresses(std::uint64_t ld, Order order, std::uint64_t tile) {
    constexpr auto max_index = std::numeric_limits<std::uint64_t>::max() / element_bytes;
    if (ld < side || ld > (max_index - (side - 1)) / (side - 1)) {
        throw std::invalid_argument("LD must be at least 64 and fit all byte addresses in uint64");
    }

    std::vector<std::uint64_t> addresses;
    addresses.reserve(side * side);
    if (order == Order::blocked) {
        if (!tile || tile > side) throw std::invalid_argument("tile must be between 1 and 64");
        // Visit tiles in row order, then traverse each tile by columns.
        for (std::uint64_t r = 0; r < side; r += tile) {
            for (std::uint64_t c = 0; c < side; c += tile) {
                for (auto j = c; j < std::min(c + tile, side); ++j) {
                    for (auto i = r; i < std::min(r + tile, side); ++i) {
                        addresses.push_back(element_bytes * (i * ld + j));
                    }
                }
            }
        }
        return addresses;
    }
    for (std::uint64_t outer = 0; outer < side; ++outer) {
        for (std::uint64_t inner = 0; inner < side; ++inner) {
            const auto i = order == Order::row ? outer : inner;
            const auto j = order == Order::row ? inner : outer;
            addresses.push_back(element_bytes * (i * ld + j));
        }
    }
    return addresses;
}

}  // namespace cachelens
