#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace cachelens {

struct Config {
    std::uint64_t capacity_bytes = 1024;
    std::uint64_t line_bytes = 16;
    std::uint64_t ways = 1;
};

struct Stats {
    std::uint64_t accesses = 0;
    std::uint64_t hits = 0;
    std::uint64_t misses = 0;
    std::uint64_t evictions = 0;

    double miss_rate() const noexcept;
};

struct Access {
    std::uint64_t address;
    std::uint64_t block;
    std::uint64_t set;
    std::uint64_t tag;
    bool hit;
    std::optional<std::uint64_t> evicted_block;
};

// One access looks up exactly the line containing its starting byte.
class Cache {
public:
    explicit Cache(Config config);
    Access access(std::uint64_t address);
    void reset() noexcept;

    const Stats& stats() const noexcept { return stats_; }
    std::uint64_t num_sets() const noexcept { return num_sets_; }

private:
    struct Line {
        std::uint64_t tag = 0;
        std::uint64_t last_use = 0;
        bool valid = false;
    };

    Config config_;
    std::uint64_t num_sets_;
    std::vector<Line> lines_;
    Stats stats_;
};

}  // namespace cachelens
