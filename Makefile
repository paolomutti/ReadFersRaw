CXX      ?= g++
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra
BIN      := bin

SRC := $(filter-out src/tools/%,$(wildcard src/*.cpp))
OBJ := $(SRC:.cpp=.o)
HDR := $(wildcard src/*.h)

.PHONY: all testdata test plots clean

all: $(BIN)/rawread

$(BIN)/rawread: $(OBJ) | $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJ)

$(BIN):
	mkdir -p $(BIN)

src/%.o: src/%.cpp $(HDR)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

$(BIN)/make_test_data: src/tools/make_test_data.cpp | $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $<

# full-panel optics map generator (ports the SiPMSimulation optics + FERS model)
$(BIN)/make_optics_map: src/tools/make_optics_map.cpp src/sim_optics.cpp src/sim_rng.cpp src/sim_fers.cpp src/panel_map.cpp src/hitmap.cpp | $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

opticsmap: $(BIN)/make_optics_map

# synthetic raw files in data/ (format reference + end-to-end test)
testdata: $(BIN)/make_test_data
	./$(BIN)/make_test_data

# end-to-end test on the synthetic files
test: all testdata $(BIN)/make_optics_map
	./$(BIN)/rawread --input data/sample_timing.frd --mode timing --pixels 0:5,1:3 --out data --plot-dir data/plot --live
	./$(BIN)/rawread --input data/sample_spectro_timing.frd --mode spectroscopy-timing --pixels 0:5,1:3 --out data --plot-dir data/plot --prefix tspect_
	./$(BIN)/rawread --input data/sample_timing.frd --mode timing --pixels 0:5 --out data --plot-dir data/plot --prefix mle_ --method mle --response data/test_response.dat --min-cluster-size 1
	@peak=$$(awk 'NR>1{if($$2>m){m=$$2;b=$$1}}END{print b}' data/tot_hist_pixel_5.dat); \
	  echo "ToT peak (pixel 0:5) at bin center $$peak (expect ~200)"; \
	  awk -v p=$$peak 'BEGIN{exit !(p>=190 && p<=210)}' || { echo "FAIL: ToT peak pixel 0:5"; exit 1; }
	@peak=$$(awk 'NR>1{if($$2>m){m=$$2;b=$$1}}END{print b}' data/tot_hist_pixel_67.dat); \
	  echo "ToT peak (pixel 1:3) at bin center $$peak (expect ~400)"; \
	  awk -v p=$$peak 'BEGIN{exit !(p>=390 && p<=410)}' || { echo "FAIL: ToT peak pixel 1:3"; exit 1; }
	@peak=$$(awk 'NR>1{if($$2>m){m=$$2;b=$$1}}END{print b}' data/tspect_amp_hist_pixel_5.dat); \
	  echo "AMP peak (pixel 0:5) at bin center $$peak (expect ~3000)"; \
	  awk -v p=$$peak 'BEGIN{exit !(p>=2980 && p<=3020)}' || { echo "FAIL: AMP peak pixel 0:5"; exit 1; }
	@peak=$$(awk 'NR>1{if($$2>m){m=$$2;b=$$1}}END{print b}' data/tspect_amp_hist_pixel_67.dat); \
	  echo "AMP peak (pixel 1:3) at bin center $$peak (expect ~6000)"; \
	  awk -v p=$$peak 'BEGIN{exit !(p>=5980 && p<=6020)}' || { echo "FAIL: AMP peak pixel 1:3"; exit 1; }
	@peak=$$(awk 'NR>1{if($$2>m){m=$$2;b=$$1}}END{print b}' data/tspect_tot_hist_pixel_5.dat); \
	  echo "TSPECT ToT peak (pixel 0:5) at bin center $$peak (expect ~250)"; \
	  awk -v p=$$peak 'BEGIN{exit !(p>=240 && p<=260)}' || { echo "FAIL: TSPECT ToT peak pixel 0:5"; exit 1; }
	@peak=$$(awk 'NR>1{if($$2>m){m=$$2;b=$$1}}END{print b}' data/tspect_tot_hist_pixel_67.dat); \
	  echo "TSPECT ToT peak (pixel 1:3) at bin center $$peak (expect ~450)"; \
	  awk -v p=$$peak 'BEGIN{exit !(p>=440 && p<=460)}' || { echo "FAIL: TSPECT ToT peak pixel 1:3"; exit 1; }
	@c=$$(awk 'NR==2{print $$6}' data/hitmap.dat); \
	  echo "hitmap link0 ch5 = $$c (expect > 0)"; \
	  awk -v c=$$c 'BEGIN{exit !(c>0)}' || { echo "FAIL: hitmap cell"; exit 1; }
	@c=$$(awk 'NR==14{print $$5}' data/hitmap_panel.dat); \
	  echo "panel (y=12, x=4) [link0 ch5 -> map pixel 36] = $$c (expect > 0)"; \
	  awk -v c=$$c 'BEGIN{exit !(c>0)}' || { echo "FAIL: panel cell (y=12,x=4)"; exit 1; }
	@c=$$(awk 'NR==14{print $$14}' data/hitmap_panel.dat); \
	  echo "panel (y=12, x=13) [link1 ch3 -> map pixel 37] = $$c (expect > 0)"; \
	  awk -v c=$$c 'BEGIN{exit !(c>0)}' || { echo "FAIL: panel cell (y=12,x=13)"; exit 1; }
	@n=$$(wc -l < data/hitmap_panel.dat); \
	  echo "panel dat lines = $$n (expect 17 = 1 comment + 16 rows)"; \
	  awk -v n=$$n 'BEGIN{exit !(n==17)}' || { echo "FAIL: panel dat size"; exit 1; }
	@n=$$(wc -l < data/hitmap_panel_virt.dat); \
	  echo "virt map lines = $$n (expect 481 = 1 comment + 480 rows at 0.1mm/3mm)"; \
	  awk -v n=$$n 'BEGIN{exit !(n==481)}' || { echo "FAIL: virt map size"; exit 1; }
	@s=$$(awk 'NR>1{for(i=1;i<=NF;i++)s+=$$i}END{print s+0}' data/hitmap_panel_virt.dat); \
	  c=$$(awk 'NR>1 && $$6>=3{n++}END{print n+0}' data/clusters.dat); \
	  echo "virt map total = $$s, clusters with nhits>=3 = $$c (must be equal, one hit per cluster)"; \
	  awk -v s=$$s -v c=$$c 'BEGIN{exit !(s==c && s>0)}' || { echo "FAIL: virt map total != accepted clusters"; exit 1; }
	@n=$$(wc -l < data/hitmap_panel_virt_proj_x.dat); \
	  echo "virt proj x lines = $$n (expect 481)"; \
	  awk -v n=$$n 'BEGIN{exit !(n==481)}' || { echo "FAIL: virt proj x size"; exit 1; }
	@s=$$(awk 'NR>1{s+=$$2}END{print s+0}' data/hitmap_panel_virt_proj_x.dat); \
	  v=$$(awk 'NR>1{for(i=1;i<=NF;i++)s+=$$i}END{print s+0}' data/hitmap_panel_virt.dat); \
	  echo "virt proj x total $$s vs virt map total $$v"; \
	  awk -v s=$$s -v v=$$v 'BEGIN{exit !(s==v && s>0)}' || { echo "FAIL: virt proj x total"; exit 1; }
	@n=$$(wc -l < data/hitmap_panel_virt_proj_y.dat); \
	  awk -v n=$$n 'BEGIN{exit !(n==481)}' || { echo "FAIL: virt proj y size"; exit 1; }
	@grep -q "FWHM" data/summary.txt || { echo "FAIL: no gaussian FWHM in summary.txt"; exit 1; }
	@echo "virt projections + gaussian fit (sigma/FWHM in summary.txt): OK"
	@c=$$(wc -l < data/clusters.dat); \
	  echo "clusters.dat lines = $$c (expect > 1)"; \
	  awk -v c=$$c 'BEGIN{exit !(c>1)}' || { echo "FAIL: clusters.dat"; exit 1; }
	@n=$$(wc -l < data/live_hitmap_panel.dat); \
	  echo "live panel lines = $$n (expect 17)"; \
	  awk -v n=$$n 'BEGIN{exit !(n==17)}' || { echo "FAIL: live panel size"; exit 1; }
	@s=$$(awk 'NR>1{for(i=1;i<=NF;i++)s+=$$i}END{print s+0}' data/live_hitmap_panel.dat); \
	  echo "live panel total weight = $$s (expect > 0)"; \
	  awk -v s=$$s 'BEGIN{exit !(s>0)}' || { echo "FAIL: live panel empty"; exit 1; }
	@n=$$(wc -l < data/mle_hitmap_panel_virt.dat); \
	  echo "mle virt map lines = $$n (expect 481)"; \
	  awk -v n=$$n 'BEGIN{exit !(n==481)}' || { echo "FAIL: mle virt map size"; exit 1; }
	@s=$$(awk 'NR>1{for(i=1;i<=NF;i++)s+=$$i}END{print s+0}' data/mle_hitmap_panel_virt.dat); \
	  c=$$(wc -l < data/mle_clusters.dat); \
	  echo "mle virt total $$s vs cluster count $$((c-1)) (min size 1: must be equal)"; \
	  awk -v s=$$s -v c=$$c 'BEGIN{exit !(s==c-1 && s>0)}' || { echo "FAIL: mle virt total"; exit 1; }
	@awk 'NR>1 && ($$7<0 || $$7>48.0001 || $$8<0 || $$8>48.0001){bad++} END{exit !(bad==0)}' data/mle_clusters.dat \
	  || { echo "FAIL: mle position out of panel"; exit 1; }
	@echo "mle positions in [0,48] mm: OK"
	./$(BIN)/rawread --input data/sample_timing.frd --mode timing --pixels 0:5 --out data --plot-dir data/plot --prefix m0_ --matrix 0
	@awk 'NR>1 && $$1!=0{bad++} END{exit !(bad==0)}' data/m0_clusters.dat \
	  || { echo "FAIL: --matrix 0 clusters not all from link 0"; exit 1; }
	@echo "--matrix 0: all clusters from link 0: OK"
	./$(BIN)/rawread --input data/sample_timing.frd --mode timing --pixels 0:5 --out data --plot-dir data/plot --prefix mo_ --method mle --response data/test_optics.dat --matrix 0 --min-cluster-size 1
	@n=$$(wc -l < data/mo_hitmap_panel_virt.dat); \
	  echo "optics mle virt map lines = $$n (expect 481)"; \
	  awk -v n=$$n 'BEGIN{exit !(n==481)}' || { echo "FAIL: optics virt map size"; exit 1; }
	@s=$$(awk 'NR>1{for(i=1;i<=NF;i++)s+=$$i}END{print s+0}' data/mo_hitmap_panel_virt.dat); \
	  c=$$(wc -l < data/mo_clusters.dat); \
	  echo "optics mle virt total $$s vs cluster count $$((c-1))"; \
	  awk -v s=$$s -v c=$$c 'BEGIN{exit !(s==c-1 && s>0)}' || { echo "FAIL: optics virt total"; exit 1; }
	@awk 'NR>1 && ($$7<0 || $$7>24.001 || $$8<24 || $$8>48.001){bad++} END{exit !(bad==0)}' data/mo_clusters.dat \
	  || { echo "FAIL: optics mle position outside matrix-0 quadrant"; exit 1; }
	@echo "optics mle positions within matrix 0 quadrant (x 0..24, y 24..48 mm): OK"
	./$(BIN)/rawread --input data/sample_timing.frd --mode timing --pixels 0:5 --out data --plot-dir data/plot --prefix g_ --panel --reco --method mle --response gaussian:1.5 --min-cluster-size 1
	@n=$$(wc -l < data/g_hitmap_panel_virt.dat); \
	  echo "gaussian mle virt map lines = $$n (expect 481)"; \
	  awk -v n=$$n 'BEGIN{exit !(n==481)}' || { echo "FAIL: gaussian virt map size"; exit 1; }
	@s=$$(awk 'NR>1{for(i=1;i<=NF;i++)s+=$$i}END{print s+0}' data/g_hitmap_panel_virt.dat); \
	  c=$$(wc -l < data/g_clusters.dat); \
	  echo "gaussian mle virt total $$s vs cluster count $$((c-1))"; \
	  awk -v s=$$s -v c=$$c 'BEGIN{exit !(s==c-1 && s>0)}' || { echo "FAIL: gaussian virt total"; exit 1; }
	@awk 'NR>1 && ($$7<0 || $$7>48.0001 || $$8<0 || $$8>48.0001){bad++} END{exit !(bad==0)}' data/g_clusters.dat \
	  || { echo "FAIL: gaussian mle position out of panel"; exit 1; }
	@echo "gaussian mle positions in [0,48] mm: OK"
	./$(BIN)/make_optics_map --out data/test_optics_full.dat --nx 8 --ny 8 --nz 2 --photons 300 --seed 7 2>/dev/null
	./$(BIN)/rawread --input data/sample_timing.frd --mode timing --pixels 0:5 --out data --plot-dir data/plot --prefix mf_ --panel --reco --method mle --response data/test_optics_full.dat --min-cluster-size 1 2>&1 | grep "response map"
	@awk 'NR>1 && ($$7<0 || $$7>51.5 || $$8<0 || $$8>51.5){bad++} END{exit !(bad==0)}' data/mf_clusters.dat \
	  || { echo "FAIL: full-panel mle position outside [0,51.4] mm"; exit 1; }
	@s=$$(awk 'NR>1{for(i=1;i<=NF;i++)s+=$$i}END{print s+0}' data/mf_hitmap_panel_virt.dat); \
	  c=$$(wc -l < data/mf_clusters.dat); \
	  awk -v s=$$s -v c=$$c 'BEGIN{exit !(s==c-1 && s>0)}' || { echo "FAIL: full-panel virt total"; exit 1; }
	@echo "full-panel optics map (257 probs/cell) loads and mle positions within [0,51.4] mm: OK"
	@for p in data/plot/tot_hist_pixel_5.png data/plot/tspect_amp_hist_pixel_5.png data/plot/hitmap.png data/plot/hitmap_panel.png data/plot/hitmap_panel_virt.png data/plot/live_hitmap_panel.png; do \
	  sig=$$(head -c 8 $$p | od -An -tx1 | tr -d ' \n'); \
	  echo "$$p sig=$$sig"; \
	  [ "$$sig" = "89504e470d0a1a0a" ] || { echo "FAIL: bad PNG $$p"; exit 1; }; \
	done
	@echo "ALL TESTS PASSED"

# render all gnuplot scripts in data/plot (PNGs) - requires gnuplot
plots:
	@if command -v gnuplot >/dev/null 2>&1; then \
	  for f in data/plot/*.plt; do gnuplot $$f && echo "gnuplot: $$f"; done; \
	else echo "gnuplot not installed; PNGs are rendered by rawread itself (see data/plot/*.png)"; fi

clean:
	rm -rf $(BIN) src/*.o
	rm -f data/sample_timing.frd data/sample_spectro_timing.frd
	rm -f data/*.dat data/*.txt data/plot/*.plt data/plot/*.png
