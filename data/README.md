# data/

Put your raw acquisition files here (`.frd`, saved in raw mode by Janus).
`make testdata` generates two synthetic files for testing:

- `sample_timing.frd` — timing mode (ToA+ToT); pixel (link 0, ch 5) has ToT ~ 200 LSB, pixel (link 1, ch 3) ~ 400 LSB
- `sample_spectro_timing.frd` — spectroscopy+timing mode (ToA+ToT+ADC); the same pixels have HG amplitude ~ 3000 / ~ 6000 counts

Generated outputs (histograms `.dat`, `summary.txt`) land in this directory;
gnuplot scripts and PNG plots land in `data/plot/`.
