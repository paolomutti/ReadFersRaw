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
`--stats-only`. Panel hit map: `--panel` (default) / `--no-panel`, and
`--panel-map FILE` for a custom pixel map (64 integers, entry `ch` = pixel index
of channel `ch` inside one 8x8 matrix). Reconstruction: `--reco` (default) /
`--no-reco`, `--cluster-window NS` (default 100), `--min-cluster-size N`
(default 3), `--pixel-mm` (default 3.0), `--virt-mm` (default 0.1).
Live view: `--live` with `--live-interval S` (default 0.5) and
`--live-terminal TERM` (default `wxt`, try `x11`/`qt` if unavailable) — a
**gnuplot window is started before the readout begins** on
`data/plot/live_hitmap_panel_live.gp` (a `pause`/`reread` loop) and, while
reading, every cluster's hit pixels are accumulated on the panel with
intensity = ToT (timing) / amplitude (spectroscopy-timing); the reader
rewrites `data/live_hitmap_panel.dat` every interval and the window replots
it live. If gnuplot is not available, it falls back to re-rendering
`data/plot/live_hitmap_panel.png` every interval. Useful to watch the panel
while a run is being read (e.g. streaming a raw file through a FIFO).

## Reconstruction

With `--reco` (on by default together with `--panel`), every decoded hit is
placed on the panel (position of its SiPM pixel, center, in mm) and timed as
`t = tstamp·8 ns + ToA·0.5 ns`. Hits are sorted by time and grouped into
**clusters** of consecutive hits within `--cluster-window` ns. The boards
share the same 8 ns clock started together by the DT5215 (verified on Run30:
every link's tstamp spans the same 20.001 s and events from different links
interleave smoothly in global time order), so `tstamp + ToA` is one global
time axis across all links. (Note: `trgid` is a *per-board* counter — do not
group events by it.) For each
cluster the position is reconstructed with the **center of gravity**
(`--method cog`, default) or with **maximum likelihood** (`--method mle`
+ `--response FILE`), using weight = **ToT** in timing mode, **ADC amplitude**
(HG/LG per `--gain`) in spectroscopy-timing mode. Each
cluster with at least `--min-cluster-size` hits (default 3) then generates a
**single hit** in the **virtual pixel** of `virtMm × virtMm` (0.1×0.1 mm
default) containing its COG — so the virtual-pixel map shows the same figures
as the real pixel map with finer detail and a lower dynamics (cell value =
number of clusters per virtual pixel, not the energy). `pixelMm/virtMm` = 30
virtual pixels per SiPM pixel side at the defaults, i.e. a 480×480 map.
Note: with the default `--min-cluster-size 3`, hits that only belong to small
clusters (1–2 hits) are not reconstructed — on Run30 the hottest raw pixel
(panel (x=7,y=5)) fires mostly in single/double-hit events, so it shows in the
virtual map only with `--min-cluster-size 1` (verified: the virtual map
aggregated back to 16×16 then peaks exactly at (5,7), like the real pixel
map, correlation 0.92).

### MLE position reconstruction (`--method mle --response FILE`)

`--response FILE` is a text file with the simulated detector responses; two
formats are auto-detected:

1. **2D panel grid**: comment lines (`#`), optional header `NX NY`, then
   `NX*NY*256` values `R[node][pixel]` (row-major; pixel = `py*16+px`), node
   `(ix,iy)` at panel position `((ix+0.5)/NX, (iy+0.5)/NY)` of the panel
   extent (16 × `--pixel-mm`).
2. **3D optics map** (e.g. `48 48 48 24 24 4`): header `nx ny nz sx sy sz`
   (grid dims + total sizes in mm), then per cell (ix fastest, then iy, then
   iz) the 66 values `ce pix_prob[0..64]`. `pix_prob[0..63]` is the physical
   SiPM pixel of one 8×8 matrix (mapped to channels via the inverse panel
   map; `pix_prob[64]` ignored). The z axis is collapsed with ce weighting
   (`R = Σ_z ce·p / Σ_z ce`). The xy lattice (sx × sy mm) covers one matrix
   face and is placed at the quadrant of `--matrix N`, or replicated to all
   four quadrants without `--matrix`.
3. **Built-in Gaussian PSF**: `--response gaussian[:SIGMA_MM]` needs no file;
   it synthesizes `R[node][pixel] = exp(-d^2/(2*sigma^2))` on a 96x96 node
   grid over the full panel (default sigma = `--pixel-mm`/2 = 1.5 mm).
4. **Full 2x2-panel optics map** (from `make opticsmap`): header
   `nx ny nz sx sy sz` with `sx sy` = full SiPM plane (e.g. 51.4 mm for 2x2
   matrices at 3.2 mm pitch + 0.2 mm gap), then per cell (ix fastest) the
   258 values `ce pix_prob[0..256]`, where `pix_prob[q]`, q = 0..255, is
   already the panel pixel `q = py*16+px` (y from bottom, matrix 0=TL 1=TR
   2=BL 3=BR, Hamamatsu map inside each 8x8) and `pix_prob[256]` is the
   lost bin. The lattice covers the whole panel; run rawread with
   `--pixel-mm sx/16` (e.g. 3.2125) so the panel frame matches the map —
   the tool prints this hint.

For each cluster the ML position maximizes `logL(x,y) = Σ_i w_i · log R_i(x,y)`
(w_i = ToT/amplitude weight of pixel i in the cluster), by grid search over
the response nodes plus local bilinear refinement. `clusters.dat` then also
has `mle_x_mm mle_y_mm` columns and the virtual-pixel map uses the MLE
positions. If no response node has any sensitivity to a cluster's pixels
(all-zero response, e.g. outside the simulated volume), the MLE falls back
to the center of gravity (`mle_x = -1` in `clusters.dat`). Assumptions to
check against your simulation: response pixel
index = physical pixel 0..63, cell x → right, cell y → up from the bottom.

### Generating a full-panel optics map

`make opticsmap` builds `bin/make_optics_map`, which ports the optics photon
transport and the FERS A5202 model (ADC/ToT) from
`paolomutti/SiPMSimulation` (`src/sim_optics.*`, `src/sim_fers.*`,
`src/sim_rng.*`) and extends the geometry to the 2x2 SiPM array: four
Hamamatsu 8x8 matrices (3.2 mm pitch, 3.0 mm active) with a 0.2 mm gap
between matrices, covered by a single GS20 scintillator piece spanning
exactly the full SiPM surface (51.4 x 51.4 x 4 mm by default); same matrix
arrangement and pixel map as ReadFersRaw. It writes a full-panel optics map
(format 4 above) plus a FERS expectation summary (peak-pixel phe -> ADC
counts, ToT LSB for one capture):

    ./bin/make_optics_map --out data/optics_map_full.dat --nx 96 --ny 96 --nz 8 --photons 1000
    ./bin/rawread --input run.frd --mode timing --panel --reco --method mle \
        --response data/optics_map_full.dat --pixel-mm 3.2125

`--matrix N` (0…3, default −1 = all) extracts a single SiPM matrix (optical
link N) **before clustering**: `clusters.dat`, `hitmap_panel_virt` and the
live view are then built only from that matrix. The full-panel `hitmap*` /
`hitmap_panel` outputs are unaffected.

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

Each event payload is decoded by its data qualifier (DTQ). The payload is the
`evsize` words pointed to by the descriptor row (the 5-word size/dqf/trgid/
tstamp header is rebuilt from the descriptor, it is not in the stream):

| mode | DTQ | payload |
|---|---|---|
| timing (ToA+ToT) | `0x02` | `word0` = Tref word (bit31=1); then one hit word per hit: bit31=0, ch[30:25], ToT[24:16] (9 b), ToA[15:0] (16 b, 0.5 ns LSB). Streaming (`0x22`): ToA[24:0], no ToT |
| spectroscopy-timing (ToA+ToT+ADC) | `0x03` (or `0x13` both gains) | [rel-tstamp word if dqf&0x80], chmask (2 words, high word first), then per fired channel (ascending) an energy entry — one word HG[13:0]/LG[29:16] if dqf&0x10, else 16-bit halves of consecutive words (low half first; en[14] selects LG, en[15]=qd) — then a timing list like `0x02` |
| spectroscopy | `0x01` | like `0x03` but without the trailing timing list |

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
- `data/hitmap_panel.dat` — **panel hit map**: the 2×2 arrangement of the four
  8×8 SiPM matrices as a 16×16 gnuplot `matrix` with standard image axes
  (**y = 0 at the bottom**, like the Janus raw image; row index = y, column
  = x). Optical link *i* is taken as matrix *i* (0 = top-left, 1 = top-right,
  2 = bottom-left, 3 = bottom-right); inside a matrix, A5202 channel `ch`
  maps to pixel `panelMap[ch]` with the built-in Hamamatsu map
  (`src/panel_map.cpp`, override with `--panel-map FILE`); the map's pixel
  index is row-major with row 0 at the bottom of the 8×8 matrix. This
  orientation was verified cell-by-cell against the Janus raw image of the
  same run (correlation 0.96, same peak cell). The map PNGs use the same
  inferno-like colormap as the Janus image (`src/palette.cpp`).
  `data/hitmap_panel_xyz.dat` — `panel_y panel_x hits`
- `data/clusters.dat` — reconstruction: `link t_ns x_mm y_mm weight nhits` per cluster
- `data/hitmap_panel_virt.dat` / `_xyz.dat` / `.plt` / `data/plot/hitmap_panel_virt.png`
  — panel map on the oversampled virtual pixels: one hit per accepted cluster
  (nhits ≥ `--min-cluster-size`) at its center of gravity, same axes/colormap
  conventions as `hitmap_panel`
- `data/hitmap_panel_virt_proj_x.dat` / `proj_y.dat` — x and y projections of
  the virtual map (`pixel counts`, one bin per virtual pixel, so 480 bins;
  1 px = `--virtual-mm`);
  `..._proj_x_fit.dat` / `..._proj_y_fit.dat` — sampled Gaussian fit curve;
  `.plt` / `data/plot/..._proj_x.png` plot data + fit. Each projection is
  fitted with `A*exp(-(x-mu)^2/(2*sigma^2)) + B` (Levenberg-Marquardt,
  Poisson weights; refit with B=0 if the free background goes negative) in
  pixel units; the result — mu, amplitude, background, chi2/dof, **sigma in
  px and mm** and **FWHM = 2.355*sigma in mm and px** — is printed to stdout
  and written to `summary.txt`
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
  panel_map.*       2x2 panel reconstruction (4 links x 8x8 SiPM -> 16x16) + Hamamatsu pixel map
  reconstruction.*  time sorting, clustering, center of gravity, virtual-pixel map
  palette.*         heat-map colormap sampled from the Janus reference image (gnuplot + built-in)
  gnuplot_out.*     .plt scripts + optional gnuplot run
  png_plot.*        self-contained PNG renderer (histograms + heat map)
  analyzer.*        orchestration: read -> decode -> accumulate -> write outputs
  options.*         CLI parsing
  main.cpp
  tools/make_test_data.cpp   synthetic .frd generator (make testdata)
data/               raw input files (.frd) + generated .dat/.txt outputs
data/plot/          .plt scripts and .png plots
```
