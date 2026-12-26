#pragma once

#include <cstdint>
#include <vector>

namespace cachelens {

constexpr std::uint64_t side = 64;
constexpr std::uint64_t element_bytes = 4;

enum class Order { row, column, blocked };
const char* name(Order order) noexcept;

// LD is the physical row length in elements. Padding is never loaded.
std::vector<std::uint64_t> matrix_addresses(std::uint64_t ld, Order order,
                                             std::uint64_t tile = 4);

}  // namespace cachelens
