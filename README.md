# CacheLens

A C++17 simulator for a single, read-only data cache with true least recently used (LRU) replacement.

**Why can four unused elements per row change a cache miss rate?** In a 1 KiB direct-mapped cache, a column traversal of a 64 × 64 matrix misses on all 4,096 loads. Padding each row by 16 bytes reduces the count to 1,024. Padding by 32 bytes brings it back to 4,096.

[One-page report](output/pdf/CacheLens.pdf) · [Raw data](results/sweep.csv) · [First-column traces](results/first_column.csv) · [Verification](docs/verification.md)

![Miss rates in percent across 17 physical row lengths for row and column traversal](results/miss_rates.svg)

## Run the experiment

Use GNU Make and a C++17 compiler such as Apple Clang or GCC. The simulator and C++ tests use only the standard library. Python 3.8 or later runs the CLI tests and produces the CSV and SVG files without extra packages.

```sh
make
./build/cachelens matrix --order column --ld 64
./build/cachelens matrix --order column --ld 68
make verify
```

`make verify` runs the tests, regenerates the data and figure in `build/reproduced/` and compares each file byte for byte with the checked-in version. For a separate compiler, use a new build directory, for example `make verify CXX=clang++ BUILD=build/clang`.

| Command | Output |
| --- | --- |
| `make unit` | C++ tests only |
| `make test` | C++ and command-line tests |
| `make experiment` | [102 standard runs](results/sweep.csv), [27 tiled runs](results/blocked.csv), [192 traced loads](results/first_column.csv) and the [heatmap](results/miss_rates.svg) |
| `make report` | Regenerates the [PDF](output/pdf/CacheLens.pdf) using the optional Python package `reportlab` |
| `make clean` | Removes compiled objects and executables from the selected build directory |

All published results can be viewed offline. The CLI reports miss rates as percentages. CSV files store them as fractions from 0 to 1.

## Reproduce the mapping

The logical matrix always contains 64 × 64 four-byte elements, stored by rows at base address zero. The leading dimension `LD` is the physical row length in elements. For logical indices `0 ≤ i, j < 64`, the byte address is `4 × (i × LD + j)`. Padding positions are never accessed.

Each run starts cold and counts one lookup at the starting byte of each load. A 1 KiB cache with 16-byte lines has 64 lines. A direct-mapped cache gives each line its own set.

| LD | Row misses | Column misses | First 16 column set indices |
| ---: | ---: | ---: | --- |
| 64 | 1,024 | 4,096 | `0 16 32 48 0 16 32 48 0 16 32 48 0 16 32 48` |
| 68 | 1,024 | 1,024 | `0 17 34 51 4 21 38 55 8 25 42 59 12 29 46 63` |
| 72 | 1,024 | 4,096 | `0 18 36 54 8 26 44 62 16 34 52 6 24 42 60 14` |

For a line-aligned row length, the column stride is `d = LD / 4` cache lines. With `S` sets, the set sequence repeats after `S / gcd(S, d)` rows.

- **LD 64** advances 16 lines. Only four sets serve a column, with 16 rows competing for each slot. The next column reloads every line.
- **LD 68** advances 17 lines. Since 17 and 64 are coprime, all 64 rows occupy different sets. Columns 1 through 3 reuse the lines loaded by column 0. This repeats every four columns.
- **LD 72** advances 18 lines. At 1, 2 and 4 ways the cache has 64, 32 and 16 sets. The column reaches just 32, 16 and 8 of them, respectively. Each used set receives twice as many lines as it has slots. LRU evicts each line before its next use.

### When more ways increase misses

At LD 65, rows start at different offsets within a line. Integer division must be applied to each address individually. With total capacity fixed, increasing associativity changes the set mapping.

```sh
./build/cachelens matrix --ld 65 --ways 4 --verbose | sed -n '65,72p'
```

In the second column, block 49 enters set 1 and evicts block 65. The very next load requests block 65, which evicts block 81, and the conflict continues. That column has 61 misses at four ways and 16 at one way. Across the matrix the rates are 95.39% and 27.73%, respectively.

### Change the order without adding padding

```sh
./build/cachelens matrix --ld 64 --order blocked --tile 4
./build/cachelens matrix --ld 64 --order blocked --tile 8
```

Tiles are visited in row order and read by columns within each tile. Four rows fit in the four active sets at LD 64. Eight rows cause conflicts again. The simulated miss rates are 25% and 100%, respectively. Partial edge tiles are supported for every tile size from 1 through 64.

## Replay an address trace

```sh
./build/cachelens trace --capacity 64 --line 16 --ways 2 --verbose examples/lru.trace
./build/cachelens matrix --ld 68 --addresses | ./build/cachelens trace -
./build/cachelens sweep > build/sweep.csv
```

`trace` accepts a file or standard input. Supply one unsigned 64-bit byte address per line in decimal or `0x` hexadecimal. Blank lines and surrounding whitespace are ignored. Invalid lines stop the run with a line number. An empty trace prints zero counts and a diagnostic. Exit codes are `0` for success, `1` for I/O or runtime failure and `2` for invalid input.

```text
sets  = (capacity_bytes / line_bytes) / ways
block = address / line_bytes
set   = block % sets
tag   = block / sets
```

All divisions use integer arithmetic. The defaults are `--capacity 1024 --line 16 --ways 1`. Each value must be positive. Capacity must divide evenly into lines and lines into sets. The simulator bounds metadata allocation at 4,194,304 lines. One way gives direct mapping. Setting ways equal to the number of lines gives full associativity.

### Check LRU against FIFO

In [the five-load example](examples/lru.trace), addresses `0, 32, 0, 64, 32` all map to set 0 in a 64-byte, two-way cache with 16-byte lines. The hit on address 0 refreshes block 0. LRU then evicts block 2 to load block 4, so the last access misses. FIFO would evict the oldest insertion, block 0, and the last access would hit.

## Scope

The model includes a single core, a single cache level and read-only accesses. It excludes prefetching, stores, writeback, instruction traffic and CPU timing. A miss-rate difference alone cannot establish a hardware speedup. The simulator and experiments were developed with AI assistance.
