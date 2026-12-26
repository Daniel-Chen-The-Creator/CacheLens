# Reproducing the results

Run `make verify` from the repository root. The command builds the CLI and test executable, runs 15 C++ tests and 9 Python tests, then compares all three CSV files and the SVG with a fresh run. No network connection is needed.

## Checks

- The C++ tests cover cold starts, reset, non-power-of-two geometries, malformed input, line boundaries, full associativity, addresses up to `UINT64_MAX` and the difference between LRU and FIFO. A seeded reference model keeps full block IDs in most-recently-used order. It checks hits, victims and counters after each of 38,400 accesses across 300 traces.
- The Python tests derive addresses independently and maintain an ordered dictionary per set. They compare hits, misses, evictions and rates for all 102 combinations of row length, traversal order and associativity.
- A separate check sorts logical coordinates by tile position and simulates all 27 tiled runs. It also checks every field of 192 first-column accesses. Tests cover partial edge tiles and replay through standard input.

## Recorded runs

The execution host was x86-64 Linux. The Clang builds used the C++ driver from Zig 0.14.1. Python was 3.12.14. The counts below refer to the same 24 tests in different builds.

| Target | Check | Passed | Failed | Exit |
| --- | --- | ---: | ---: | ---: |
| GCC 14.2.0 | Strict warnings and `make verify` | 24 | 0 | 0 |
| Clang 19.1.7 | Strict warnings and `make verify` | 24 | 0 | 0 |
| GCC 14.2.0 | AddressSanitizer, UndefinedBehaviorSanitizer and `make verify` | 24 | 0 | 0 |
| macOS 13 arm64 | Cross-compile and link CLI and C++ tests | Build only | — | 0 |
| macOS 13 x86-64 | Cross-compile and link CLI and C++ tests | Build only | — | 0 |
| ReportLab 4.4.9 | `make report` | One A4 page | — | 0 |

Native macOS execution remains unverified. On a Mac with the Xcode Command Line Tools and Python 3, run `make verify CXX=clang++ BUILD=build/apple-clang`.

## Compiler checks

```sh
make verify CXX=g++ BUILD=build/gcc \
  CXXFLAGS='-O2 -Werror -Wconversion -Wsign-conversion -Wshadow'
make verify CXX='zig c++' BUILD=build/clang \
  CXXFLAGS='-O2 -Werror -Wconversion -Wshadow'
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  make verify CXX=g++ BUILD=build/asan \
  CXXFLAGS='-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-pie' \
  LDFLAGS=-no-pie
```

The sanitizer flags above target Linux. The following optional cross-build checks produce Mach-O executables without running them.

```sh
for arch in aarch64 x86_64; do
  make BUILD="build/$arch" CXX="zig c++ -target $arch-macos.13.0" \
    CXXFLAGS='-O2 -Werror -Wconversion -Wshadow' all "build/$arch/tests"
  file "build/$arch/cachelens" "build/$arch/tests"
done
```

## Report

The checked-in [PDF](../output/pdf/CacheLens.pdf) is ready to read. Only rebuilding it needs ReportLab. The script embeds its bundled Vera fonts and derives bar heights, counts and set coverage from the CSV files.

```sh
python3 -m venv build/report-env
build/report-env/bin/python -m pip install reportlab==4.4.9
make report PYTHON=build/report-env/bin/python
```

For a stable PDF timestamp, set `SOURCE_DATE_EPOCH` to a fixed Unix timestamp when building. By default the script uses the modification time of `results/sweep.csv`.

## README preview

The [preview](images/report.png) is a full-page rendering of the PDF at twice its display width. To refresh it after changing the report, use the environment above.

```sh
build/report-env/bin/python -m pip install PyMuPDF==1.26.6
build/report-env/bin/python tools/preview.py
```

The preview script adds a light blue border outside the page and leaves the PDF unchanged.
