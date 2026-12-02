#pragma once
#include <string>
#include <vector>
#include "event_decoder.h"

// How the PNG plots in plotdir are produced.
enum class PngBackend {
    Auto,     // gnuplot if installed, else the built-in renderer
    Gnuplot,  // gnuplot only (from the .plt scripts)
    Builtin   // built-in renderer only (no external tool)
};

struct Options {
    std::vector<std::string> inputs;   // raw files
    std::string inputDir;              // or directory to scan
    std::string ext = ".frd";          // extension filter for inputDir
    AcqMode mode = AcqMode::Auto;
    std::vector<int> pixels;           // global pixel ids (link*64 + ch)
    double totMin = 0, totMax = 1024;
    int    totBins = 256;
    double ampMin = 0, ampMax = 16384;
    int    ampBins = 1024;
    bool   gainLg = false;             // amplitude from LG instead of HG
    int    nlinks = 8;
    int    nch = 64;
    bool   mapLog = false;
    bool   panel = true;                // also write the 2x2 panel hit map (16x16)
    std::string panelMapFile;           // optional custom pixel map file
    bool   reco = true;                 // reconstruction: clustering + position + virtual pixels
    std::string method = "cog";         // position estimator: cog | mle
    std::string responseFile;           // simulated detector response for --method mle
    int    matrix = -1;                 // reconstruct only this matrix/link (0..3, -1 = all)
    bool   live = false;                // live hitmap_panel view (gnuplot window started before reading)
    double liveIntervalS = 0.5;         // live view refresh interval, seconds
    std::string liveTerminal = "wxt";   // gnuplot terminal for the live window
    double clusterWindowNs = 100.0;     // time window for hit clustering, ns
    int    minClusterSize = 3;          // min hits per cluster for the COG map
    double pixelMm = 3.0;               // SiPM pixel pitch, mm
    double virtMm = 0.1;                // virtual pixel size, mm
    std::string outdir = "data";
    std::string plotdir = "data/plot";
    std::string prefix = "";           // prefix for output file names
    bool   makePng = true;
    PngBackend pngBackend = PngBackend::Auto;  // PNG producer (default: gnuplot if present)
    int    dump = 0;                   // dump first N raw events to stdout
    bool   statsOnly = false;
};

// Parse argv. Returns false on error (message printed).
bool parseOptions(int argc, char** argv, Options& o);

void printUsage(const char* prog);

// Parse a pixel list like "0,5,130" (global = link*64+ch) or "0:3,2:17" (link:ch)
bool parsePixels(const std::string& s, int nch, std::vector<int>& out);
