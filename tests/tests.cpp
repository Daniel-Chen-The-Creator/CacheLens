#include "cachelens/cache.hpp"
#include "cachelens/matrix.hpp"
#include "cachelens/trace.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace cachelens;
using U64 = std::uint64_t;
constexpr U64 max_address = std::numeric_limits<U64>::max();

void check(bool ok, const char* expression, int line) {
    if (!ok) {
        throw std::runtime_error("line " + std::to_string(line) + " failed: " + expression);
    }
}

#define CHECK(expr) check(static_cast<bool>(expr), #expr, __LINE__)

template <class Function>
void expect_invalid(Function f) {
    try {
        f();
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("invalid input was accepted");
}

Stats run(Config config, const std::vector<U64>& addresses) {
    Cache cache(config);
    for (const auto value : addresses) cache.access(value);
    return cache.stats();
}

void conflicts() {
    const std::vector<U64> addresses{0, 64, 0, 64, 4, 68};
    const auto direct = run({64, 16, 1}, addresses);
    const auto two_way = run({64, 16, 2}, addresses);
    CHECK(direct.misses == 6 && direct.evictions == 5 && direct.hits == 0);
    CHECK(two_way.misses == 2 && two_way.evictions == 0 && two_way.hits == 4);
}

void lru_on_hit() {
    Cache cache({64, 16, 2});
    CHECK(!cache.access(0).hit);
    CHECK(!cache.access(32).hit);
    CHECK(cache.access(0).hit);
    const auto fourth = cache.access(64);
    CHECK(!fourth.hit && fourth.evicted_block == 2);
    const auto fifth = cache.access(32);
    CHECK(!fifth.hit && fifth.evicted_block == 0);
    CHECK(cache.stats().accesses == 5 && cache.stats().misses == 4);
}

void line_boundaries() {
    Cache cache({64, 16, 1});
    const auto zero = cache.access(0);
    CHECK(!zero.hit && zero.tag == 0 && !zero.evicted_block);
    CHECK(cache.access(15).hit);
    const auto next = cache.access(16);
    CHECK(!next.hit && next.block == 1 && next.set == 1 && next.tag == 0);
    CHECK(cache.stats().misses == 2);
}

void fully_associative() {
    Cache cache({64, 16, 4});
    CHECK(cache.num_sets() == 1);
    for (U64 a : {0U, 64U, 128U, 192U}) CHECK(!cache.access(a).hit);
    CHECK(cache.access(4).hit);
    CHECK(cache.access(256).evicted_block == 4);
    CHECK(cache.access(0).hit);
}

void mapping() {
    Cache cache({90, 10, 3});  // Neither a power-of-two line nor a power-of-two set count.
    const auto a = cache.access(359);
    CHECK(a.address == 359 && a.block == 35 && a.set == 2 && a.tag == 11);
    CHECK(cache.access(350).hit);
    CHECK(!cache.access(360).hit);
}

void high_addresses() {
    Cache cache({64, 16, 1});
    cache.access(0);
    CHECK(cache.access(1ULL << 32).evicted_block == 0);
    CHECK(cache.access(1ULL << 63).evicted_block == (1ULL << 28));
    const auto high = cache.access(max_address);
    CHECK(high.block == max_address / 16 && high.set == 3 && high.tag == max_address / 64);
    CHECK(cache.access(max_address - 15).hit);
    CHECK(cache.access(48).evicted_block == max_address / 16);
    Cache byte({1, 1, 1});
    CHECK(byte.access(max_address).tag == max_address);
    CHECK(byte.access(0).evicted_block == max_address);
}

void empty_and_reset() {
    Cache cache({32, 16, 1});
    CHECK(cache.stats().accesses == 0 && cache.stats().miss_rate() == 0);
    cache.access(0);
    cache.access(0);
    CHECK(cache.stats().miss_rate() == 0.5);
    cache.access(32);
    cache.reset();
    const auto& s = cache.stats();
    CHECK(s.accesses == 0 && s.hits == 0 && s.misses == 0 && s.evictions == 0);
    const auto first = cache.access(32);
    CHECK(!first.hit && !first.evicted_block);
}

void invalid_config() {
    for (const Config c : std::vector<Config>{{0, 1, 1}, {1, 0, 1}, {1, 1, 0},
             {65, 16, 1}, {64, 16, 3}, {64, 16, 8}, {8, 16, 1},
             {max_address, 1, 1}, {max_address, max_address, 2}, {64, 2, 1ULL << 63}}) {
        expect_invalid([&] { Cache bad(c); });
    }
    Cache giant_line({max_address, max_address, 1});
    CHECK(!giant_line.access(max_address - 1).hit);
    CHECK(giant_line.access(max_address).evicted_block == 0);
}

void number_format() {
    CHECK(parse_number("010") == 10);
    CHECK(parse_number("0XfF") == 255);
    CHECK(parse_number("0xffffffffffffffff") == max_address);
    CHECK(parse_number("18446744073709551615") == max_address);
    for (const auto* token : {"", "-", "-1", "+1", "0x", "0x-1", " 1", "1 ", "1,2",
                             "12x", "0b10", "0x10000000000000000", "18446744073709551616"}) {
        expect_invalid([&] { parse_number(token); });
    }
}

void trace_stream() {
    std::istringstream in("\t \r\n 0X2a \r\n\n0009");
    U64 line = 0;
    CHECK(next_address(in, line) == 42 && line == 2);
    CHECK(next_address(in, line) == 9 && line == 4);
    CHECK(!next_address(in, line));
    std::istringstream bad("0\n1 2\n");
    line = 0;
    CHECK(next_address(bad, line) == 0);
    expect_invalid([&] { next_address(bad, line); });
    CHECK(line == 2);
}

// The oracle stores full block numbers in MRU order, with no tags or timestamps.
void randomized_oracle() {
    std::mt19937_64 random(0xcac4e);
    for (U64 trial = 0; trial < 300; ++trial) {
        const auto sets = 1 + random() % 9;
        const auto ways = 1 + random() % 5;
        const auto bytes = 1 + random() % 23;
        Cache cache({sets * ways * bytes, bytes, ways});
        std::vector<std::vector<U64>> mru(sets);
        U64 hits = 0, evictions = 0;
        for (U64 step = 0; step < 128; ++step) {
            const auto address = (random() % 7 == 0) ? random() : random() % (sets * ways * bytes * 2);
            const auto block = address / bytes;
            auto& bucket = mru[block % sets];
            const auto found = std::find(bucket.begin(), bucket.end(), block);
            const bool hit = found != bucket.end();
            std::optional<U64> evicted;
            if (hit) {
                ++hits;
                bucket.erase(found);
            } else if (bucket.size() == ways) {
                ++evictions;
                evicted = bucket.back();
                bucket.pop_back();
            }
            bucket.insert(bucket.begin(), block);
            const auto actual = cache.access(address);
            CHECK(actual.hit == hit && actual.evicted_block == evicted);
            CHECK(actual.set == block % sets && actual.tag == block / sets);
            const auto& s = cache.stats();
            CHECK(s.accesses == step + 1 && s.hits == hits && s.misses == step + 1 - hits);
            CHECK(s.evictions == evictions);
        }
    }
}

void matrix_layout() {
    for (const U64 ld : {64U, 65U, 68U, 80U}) {
        const auto rows = matrix_addresses(ld, Order::row);
        const auto cols = matrix_addresses(ld, Order::column);
        CHECK(rows.size() == 4096 && cols.size() == 4096);
        for (U64 i = 0; i < 64; ++i) {
            for (U64 j = 0; j < 64; ++j) {
                CHECK(rows[64 * i + j] == 4 * (i * ld + j));
                CHECK(rows[64 * i + j] == cols[64 * j + i]);
            }
        }
    }
    expect_invalid([] { matrix_addresses(63, Order::row); });
    const U64 largest_ld = (max_address / 4 - 63) / 63;
    CHECK(matrix_addresses(largest_ld, Order::row).back() == 4 * (63 * largest_ld + 63));
    expect_invalid([&] { matrix_addresses(largest_ld + 1, Order::column); });
}

void blocking() {
    const auto rows = matrix_addresses(64, Order::row);
    CHECK(matrix_addresses(64, Order::blocked, 1) == rows);
    CHECK(matrix_addresses(64, Order::blocked, 64) == matrix_addresses(64, Order::column));
    CHECK(run({}, matrix_addresses(64, Order::blocked, 4)).misses == 1024);
    CHECK(run({}, matrix_addresses(64, Order::blocked, 8)).misses == 4096);
    for (U64 tile = 1; tile <= 64; ++tile) {
        auto addresses = matrix_addresses(67, Order::blocked, tile);
        std::sort(addresses.begin(), addresses.end());
        CHECK(addresses == matrix_addresses(67, Order::row));
    }
    expect_invalid([] { matrix_addresses(64, Order::blocked, 0); });
    expect_invalid([] { matrix_addresses(64, Order::blocked, 65); });
}

void baseline() {
    CHECK(run({}, matrix_addresses(64, Order::row)).misses == 1024);
    CHECK(run({}, matrix_addresses(64, Order::column)).misses == 4096);
    CHECK(run({}, matrix_addresses(68, Order::row)).misses == 1024);
    CHECK(run({}, matrix_addresses(68, Order::column)).misses == 1024);
    for (const auto ways : {1U, 2U, 4U}) {
        CHECK(run({1024, 16, ways}, matrix_addresses(72, Order::column)).misses == 4096);
    }
}

void set_prefix() {
    constexpr std::array<U64, 16> expected{0, 17, 34, 51, 4, 21, 38, 55, 8, 25, 42, 59, 12, 29, 46, 63};
    const auto original = matrix_addresses(64, Order::column);
    const auto padded = matrix_addresses(68, Order::column);
    Cache a({}), b({});
    for (U64 i = 0; i < 16; ++i) {
        CHECK(a.access(original[i]).set == (i % 4) * 16);
        CHECK(b.access(padded[i]).set == expected[i]);
    }
}
}  // namespace

int main() {
    struct Test { const char* name; void (*run)(); };
    const Test cases[] = {
        {"direct vs two-way conflicts", conflicts}, {"LRU refresh on hit", lru_on_hit},
        {"byte boundaries and cold tag 0", line_boundaries}, {"fully associative", fully_associative},
        {"integer mapping", mapping}, {"addresses through UINT64_MAX", high_addresses},
        {"empty and reset", empty_and_reset}, {"invalid cache geometry", invalid_config},
        {"number parser", number_format}, {"trace input", trace_stream},
        {"MRU oracle (300 x 128 accesses)", randomized_oracle}, {"matrix layout", matrix_layout},
        {"matrix controls", baseline}, {"first 16 column sets", set_prefix},
        {"blocked traversal and partial tiles", blocking}
    };
    int passed = 0, failed = 0;
    for (const auto& test : cases) {
        try {
            test.run();
            ++passed;
            std::cout << "PASS " << test.name << '\n';
        } catch (const std::exception& e) {
            ++failed;
            std::cerr << "FAIL " << test.name << ": " << e.what() << '\n';
        }
    }
    std::cout << "C++ tests: " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
