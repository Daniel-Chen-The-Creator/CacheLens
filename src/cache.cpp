#include "cachelens/cache.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace cachelens {

double Stats::miss_rate() const noexcept {
    return accesses == 0 ? 0.0 : static_cast<double>(misses) / static_cast<double>(accesses);
}

Cache::Cache(Config config) : config_(config) {
    if (!config.capacity_bytes || !config.line_bytes || !config.ways) {
        throw std::invalid_argument("capacity, line size and ways must all be positive");
    }
    // Divide in stages to avoid overflowing line_bytes * ways.
    if (config.capacity_bytes % config.line_bytes != 0) {
        throw std::invalid_argument("capacity must be a multiple of line size");
    }
    const auto count = config.capacity_bytes / config.line_bytes;
    if (count % config.ways != 0) {
        throw std::invalid_argument("number of lines must be a multiple of ways");
    }
    // Bound metadata allocation, independently of the 64-bit address range.
    if (count > (1ULL << 22)) {
        throw std::invalid_argument("at most 4194304 cache lines are supported");
    }
    num_sets_ = count / config.ways;
    lines_.resize(count);
}

Access Cache::access(std::uint64_t address) {
    if (stats_.accesses == std::numeric_limits<std::uint64_t>::max()) {
        throw std::overflow_error("access counter exhausted");
    }
    const auto block = address / config_.line_bytes;
    const auto set = block % num_sets_;
    const auto tag = block / num_sets_;
    auto* const first = lines_.data() + set * config_.ways;
    auto* victim = first;
    ++stats_.accesses;

    // Prefer any empty way. Otherwise replace the least recently touched line.
    for (auto* line = first; line != first + config_.ways; ++line) {
        if (line->valid && line->tag == tag) {
            line->last_use = stats_.accesses;
            ++stats_.hits;
            return {address, block, set, tag, true, std::nullopt};
        }
        if (!line->valid || line->last_use < victim->last_use) {
            victim = line;
        }
    }

    ++stats_.misses;
    std::optional<std::uint64_t> evicted;
    if (victim->valid) {
        evicted = victim->tag * num_sets_ + set;
        ++stats_.evictions;
    }
    *victim = {tag, stats_.accesses, true};
    return {address, block, set, tag, false, evicted};
}

void Cache::reset() noexcept {
    std::fill(lines_.begin(), lines_.end(), Line{});
    stats_ = {};
}

}  // namespace cachelens
