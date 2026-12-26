<h1 align="center">CacheLens</h1>

<p align="center">A C++17 data cache simulator.</p>

<p align="center">
  <a href="output/pdf/CacheLens.pdf">Report (PDF)</a> &nbsp;·&nbsp;
  <a href="#run-locally">Run locally</a> &nbsp;·&nbsp;
  <a href="results/sweep.csv">Data</a>
</p>

<p align="center">
  <a href="output/pdf/CacheLens.pdf">
    <img src="docs/images/report.png" width="760" alt="Row padding and cache misses. In a 1 KiB direct-mapped cache, adding four unused elements per row reduced the column miss rate from 100% to 25%. Adding eight restored it to 100%.">
  </a>
</p>

## Run locally

Build with GNU Make and a C++17 compiler. The simulator uses only the standard library.

```sh
make
./build/cachelens matrix --ld 64
./build/cachelens matrix --ld 68
```

Both runs read a 64 × 64 matrix by columns. With four unused elements per row, the first column spans all 64 cache sets. The next three columns reuse those lines, cutting the simulated miss rate from **100% to 25%**.

Use `make verify` with Python 3.8+ to reproduce and check all 102 configurations.

[Guide](docs/guide.md) · [Heatmap](results/miss_rates.svg) · [Verification](docs/verification.md)

<sub>Developed with AI assistance. Hardware performance was not measured.</sub>
