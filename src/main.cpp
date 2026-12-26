#include "cachelens/cache.hpp"
#include "cachelens/matrix.hpp"
#include "cachelens/trace.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
using namespace cachelens;

constexpr const char* help = R"(CacheLens | single-level, read-only LRU cache

  cachelens trace [options] [FILE|-]
  cachelens matrix [options] [--ld N] [--order row|column|blocked] [--tile N]
                   [--addresses]
  cachelens sweep

Options for trace and matrix
  --capacity N   Cache data capacity in bytes (default 1024)
  --line N       Bytes per cache line (default 16)
  --ways N       Lines per set (default 1)
  --verbose      Show each access and the evicted block, if any

Trace reads one unsigned decimal or 0x address per line, from stdin by default.
Matrix loads 64 x 64 four-byte elements, default LD 64 in column order.
Blocked order visits tiles by rows and each tile by columns (default tile 4).
--addresses prints only byte addresses for replay. Sweep emits CSV for LD
64 through 80, both orders and 1, 2, 4 ways at fixed capacity and line size.
)";

struct Options {
    Config config;
    std::uint64_t ld = side;
    Order order = Order::column;
    std::uint64_t tile = 4;
    bool verbose = false;
    bool addresses = false;
    const char* file = nullptr;
};

Options parse_options(int argc, char** argv, bool matrix) {
    Options options;
    bool has_cache_option = false;
    bool has_tile = false;
    for (int i = 2; i < argc; ++i) {
        const std::string_view key(argv[i]);
        auto value = [&]() -> std::string_view {
            if (++i == argc) {
                throw std::invalid_argument("missing value for " + std::string(key));
            }
            return argv[i];
        };
        if (key == "--capacity") {
            options.config.capacity_bytes = parse_number(value());
            has_cache_option = true;
        } else if (key == "--line") {
            options.config.line_bytes = parse_number(value());
            has_cache_option = true;
        } else if (key == "--ways") {
            options.config.ways = parse_number(value());
            has_cache_option = true;
        } else if (key == "--verbose") {
            options.verbose = true;
        } else if (matrix && key == "--addresses") {
            options.addresses = true;
        } else if (matrix && key == "--ld") {
            options.ld = parse_number(value());
        } else if (matrix && key == "--tile") {
            options.tile = parse_number(value());
            has_tile = true;
        } else if (matrix && key == "--order") {
            const auto order = value();
            if (order == "row") options.order = Order::row;
            else if (order == "column") options.order = Order::column;
            else if (order == "blocked") options.order = Order::blocked;
            else throw std::invalid_argument("order must be row, column or blocked");
        } else if (!matrix && !options.file && (key == "-" || key.substr(0, 1) != "-")) {
            options.file = argv[i];
        } else {
            throw std::invalid_argument("unexpected argument: " + std::string(key));
        }
    }
    if (options.addresses && (options.verbose || has_cache_option)) {
        throw std::invalid_argument("--addresses cannot be combined with cache options or --verbose");
    }
    if (has_tile && options.order != Order::blocked) {
        throw std::invalid_argument("--tile requires --order blocked");
    }
    return options;
}

void print_access(const Access& a) {
    std::cout << "address=" << a.address << " block=" << a.block << " set=" << a.set
              << " tag=" << a.tag << " result=" << (a.hit ? "hit" : "miss")
              << " evicted_block=";
    if (a.evicted_block) std::cout << *a.evicted_block;
    else std::cout << '-';
    std::cout << '\n';
}

void print_stats(const Stats& s) {
    std::cout << "accesses=" << s.accesses << " hits=" << s.hits
              << " misses=" << s.misses << " evictions=" << s.evictions
              << " miss_rate=" << std::fixed << std::setprecision(4)
              << s.miss_rate() * 100.0 << "%\n";
}

void run_trace(const Options& options) {
    Cache cache(options.config);
    std::ifstream file;
    if (options.file && std::string_view(options.file) != "-") {
        file.open(options.file);
        if (!file) throw std::runtime_error("cannot open trace: " + std::string(options.file));
    }
    std::istream& input = file.is_open() ? file : std::cin;
    std::uint64_t line = 0;
    while (const auto address = next_address(input, line)) {
        const auto access = cache.access(*address);
        if (options.verbose) print_access(access);
    }
    print_stats(cache.stats());
    if (!cache.stats().accesses) throw std::invalid_argument("empty trace");
}

void run_matrix(const Options& options) {
    const auto addresses = matrix_addresses(options.ld, options.order, options.tile);
    if (options.addresses) {
        for (const auto address : addresses) std::cout << address << '\n';
        return;
    }
    Cache cache(options.config);
    for (const auto address : addresses) {
        const auto access = cache.access(address);
        if (options.verbose) print_access(access);
    }
    print_stats(cache.stats());
}

void sweep() {
    std::cout << "ld,order,capacity_bytes,line_bytes,ways,sets,accesses,hits,misses,evictions,miss_rate\n";
    std::cout << std::fixed << std::setprecision(12);
    for (std::uint64_t ld = 64; ld <= 80; ++ld) {
        for (const auto order : {Order::row, Order::column}) {
            const auto addresses = matrix_addresses(ld, order);
            for (const auto ways : {1U, 2U, 4U}) {
                const Config config{1024, 16, ways};
                Cache cache(config);
                for (const auto address : addresses) cache.access(address);
                const auto& s = cache.stats();
                std::cout << ld << ',' << name(order) << ',' << config.capacity_bytes << ','
                          << config.line_bytes << ',' << ways << ',' << cache.num_sets() << ','
                          << s.accesses << ',' << s.hits << ',' << s.misses << ',' << s.evictions
                          << ',' << s.miss_rate() << '\n';
            }
        }
    }
}
}  // namespace

int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    try {
        const std::string_view command = argc > 1 ? argv[1] : "";
        if (command == "--help" || command == "-h") {
            std::cout << help;
        } else if (command == "trace") {
            run_trace(parse_options(argc, argv, false));
        } else if (command == "matrix") {
            run_matrix(parse_options(argc, argv, true));
        } else if (command == "sweep" && argc == 2) {
            sweep();
        } else {
            std::cerr << help;
            return 2;
        }
        std::cout.flush();
        if (!std::cout) throw std::runtime_error("failed to write output");
        return 0;
    } catch (const std::invalid_argument& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 2;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
}
