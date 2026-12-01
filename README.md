# FERS-5200 raw file reader (A5202 + DT5215, raw mode)

Standalone C++17 reader for raw data files (`.frd`) saved by CAEN Janus/FERSlib
when the acquisition runs in **raw mode** on a DT5215 concentrator reading out
A5202 boards over TDlink optical links (one link per board here). It does **not**
use FERSlib — only the on-disk byte layout, reproduced in `src/fers_format.h`
(reference: CAEN FERSlib v2.x, `caenspa/caen-ferslib`, `src/FERS_readout.c` +
`include/FERSlib.h`).

## Build

```sh
make            # builds bin/rawread
make testdata   # writes synthetic sample files data/sample_timing.frd and
                # data/sample_spectro_timing.frd (format reference + test)
make test       # end-to-end test on the synthetic files
make plots      # re-render data/plot/*.plt with gnuplot (if installed)
```

## Usage

```sh
# all raw files in ./data
./bin/rawread --pixels 0:5,1:3

# explicit files, timing mode only
./bin/rawread --input data/run1.frd --input data/run2.frd --mode timing --pixels 0:5,1:3

# spectroscopy+timing mode
./bin/rawread --input-dir data --ext .frd --mode spectroscopy-timing --pixels 0:5,1:3
```

Options (see `--help`): `--pixels` accepts global ids (`link*64+ch`, e.g. `0,5,130`)
or `link:ch` pairs (`0:3,2:17`); histogram ranges/bins (`--tot-*`, `--amp-*`,
`--gain hg|lg`); hit-map geometry (`--nlinks`, `--nch`, `--map-log`);
`--out data --plot-dir data/plot`, `--prefix`, `--no-png`, `--png-backend auto|gnuplot|builtin`
(`--gnuplot` = `--png-backend gnuplot`), `--dump N` (hex-dump first N raw events),
`--stats-only`.

## What it reads

A raw file is the verbatim DT5215 data stream, little-endian 32-bit words, as a
sequence of blocks (one per optical link):

```
word0 = 0xFFFFFFFF, word1 = 0xFFFFFFFF, word2 = (nrows<<8) | link
table : nrows rows x 8 words (event descriptor: size, pointer into the data
        area, 56-bit timestamp, 56-bit trigger id, 56-bit packet id, node,
        data qualifier, crc flag)
data  : event payloads back-to-back (filler words may sit between events)
```

Each event payload is decoded by its data qualifier (DTQ):

| mode | DTQ | payload |
|---|---|---|
| timing (ToA+ToT) | `0x02` | `word0 = nhits`; then per hit one word: ch[31:26], ToA[25:10] (16 b, 0.5 ns LSB), ToT[9:0] |
| spectroscopy-timing (ToA+ToT+ADC) | `0x03` | chmask(2 words), qdmask(2 words), then per fired channel: wordE = HG[27:14] \| LG[13:0] (14-bit ADC), wordT = ToA[25:10] \| ToT[9:0] |
| spectroscopy | `0x01` | like `0x03` but only wordE per channel |

Service (`0x2F`), start (`0x0F`), counting, waveform and test events are skipped.
The A5202 payload bit masks live in `src/fers_format.h` / `src/event_decoder.cpp`
— if your firmware packs them differently, adjust only there (use `--dump N` to
inspect raw words).

## Outputs

All data files are plain text, readable by gnuplot:

- `data/tot_hist_pixel_<id>.dat` — `bin_center counts`, plus `.plt` script
- `data/amp_hist_pixel_<id>.dat` — same for the ADC amplitude
- `data/hitmap.dat` — gnuplot `matrix` (rows = link, cols = channel);
  `data/hitmap_xyz.dat` — `link channel hits`
- `data/summary.txt` — statistics
- `data/plot/*.plt` — gnuplot scripts (`plot ... with boxes`, `... matrix with image`)
- `data/plot/*.png` — PNG plots of the 3 plot types (ToT hist, amplitude hist,
  hit map), produced **directly by gnuplot** (pngcairo terminal) from the `.plt`
  scripts. If gnuplot is not installed, the built-in renderer in
  `src/png_plot.cpp` writes the PNGs instead (`--png-backend auto`, the default,
  picks gnuplot when available; `--png-backend builtin` forces the fallback).
  `make plots` re-renders all `data/plot/*.plt` with gnuplot.

## Layout

```
Makefile
src/
  fers_format.h     raw format constants (blocks, descriptor table, DTQ, A5202 payload)
  raw_reader.*      .frd stream parser (blocks -> events), resync on garbage
  event_decoder.*   payload -> hits per acquisition mode (timing / spectroscopy-timing)
  histogram.*       1D histogram + gnuplot .dat writer
  hitmap.*          hits-per-pixel map + gnuplot matrix/xyz writers
  gnuplot_out.*     .plt scripts + optional gnuplot run
  png_plot.*        self-contained PNG renderer (histograms + heat map)
  analyzer.*        orchestration: read -> decode -> accumulate -> write outputs
  options.*         CLI parsing
  main.cpp
  tools/make_test_data.cpp   synthetic .frd generator (make testdata)
data/               raw input files (.frd) + generated .dat/.txt outputs
data/plot/          .plt scripts and .png plots
```
