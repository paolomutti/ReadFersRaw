#pragma once
#include <cstdint>

// ---------------------------------------------------------------------------
// FERS-5200 raw data format (A5202 units read out through a DT5215
// concentrator, files saved in "raw" mode, i.e. *.frd low-level dumps).
//
// Layout reference: CAEN FERSlib v2.x (github.com/caenspa/caen-ferslib),
// src/FERS_readout.c (tdl_ReadRawEvent) and include/FERSlib.h.
// No FERSlib code is used here; only the on-disk byte layout is reproduced.
//
// A raw file is the verbatim stream sent by the DT5215 over the data socket:
// a sequence of data blocks, one per optical link ("chain"). All integers
// are little-endian 32-bit words.
// ---------------------------------------------------------------------------

// Data block header (3 words):
//   word0 = 0xFFFFFFFF, word1 = 0xFFFFFFFF  (fixed tags)
//   word2 = (nrows << 8) | link
//     link  = TDlink / optical link number (0..7) -> one A5202 per link here
//     nrows = number of event-descriptor rows that follow
constexpr uint32_t FERS_BLK_TAG   = 0xFFFFFFFFu;
constexpr int      FERS_MAX_NROWS = 64 * 1024;   // MAX_NROW_EDTAB in FERSlib
constexpr int      FERS_MAX_LINK  = 8;           // DT5215 has 8 TDlinks
constexpr int      FERS_MAX_NODE  = 16;          // boards per chain

// Event descriptor table: nrows rows x 8 words (one 256-bit row per event):
//   row[0]: [23:0] evsize (event payload size in 32-bit words)
//           [31:24] ptr[31:24]
//   row[1]: [23:0] ptr[23:0]  (word offset of the event in the data area)
//           [31:24] tstamp[7:0]
//   row[2]: tstamp[39:8]
//   row[3]: [15:0] tstamp[55:40], [31:16] trgid[15:0]
//   row[4]: trgid[47:16]
//   row[5]: [7:0] trgid[55:48], [31:8] pktid[23:0]
//   row[6]: pktid[55:24]
//   row[7]: [7:0] node (board id inside the chain), [15:8] dqf (data qualifier)
//           [16] crc_error, [31:17] valid bits
//   pointer (32 bit) = ((row[0] >> 24) & 0xFF) | ((row[1] & 0xFFFFFF) << 8)
//   tstamp  (56 bit) = ((row[1] >> 24) & 0xFF) | (row[2] << 8)
//                      | ((uint64_t)(row[3] & 0xFFFF) << 40)
//   trgid   (56 bit) = ((row[3] >> 16) & 0xFFFF) | ((uint64_t)row[4] << 16)
//                      | ((uint64_t)(row[5] & 0xFF) << 48)
// After the table comes the data area: event payloads stored back to back
// (32-bit words), addressed by the row pointers; filler words may sit
// between events.

// Data qualifiers (FERSlib.h DTQ_*) - type of the event payload
enum FersDtq : uint8_t {
    DTQ_SPECT   = 0x01,  // spectroscopy (energy only)
    DTQ_TIMING  = 0x02,  // timing / list mode: ToA + ToT per hit
    DTQ_TSPECT  = 0x03,  // spectroscopy + timing: energy + ToA + ToT per hit
    DTQ_COUNT   = 0x04,  // counting
    DTQ_WAVE    = 0x08,  // waveform
    DTQ_START   = 0x0F,  // start event
    DTQ_SERVICE = 0x2F,  // service event (counters, temperatures...)
    DTQ_TEST    = 0xFF   // test mode
};

// A5202 channel count and field widths (FERSlib.h)
constexpr int    A5202_NCH       = 64;
constexpr int    ENERGY_NBIT     = 14;   // ADC amplitude (HG and LG), 14 bit
constexpr int    TOA_NBIT        = 16;   // ToA, 16 bit
constexpr double TOA_LSB_NS      = 0.5;  // ToA LSB in ns (5202)
constexpr int    TOT_NBIT        = 9;    // ToT, 9 bit (field is 10 bit wide)
constexpr double CLK_PERIOD_5202_NS = 8.0;  // FPGA clock period, ns

// ---------------------------------------------------------------------------
// A5202 event payload layouts (payload = evsize words pointed by a table row)
//   DTQ_TIMING  (acquisition mode "timing": ToA + ToT):
//     payload[0]      : [15:0] nhits
//     payload[1+i]    : hit word, i < nhits
//                       [31:26] channel (6 bit), [25:10] ToA (16 bit),
//                       [9:0] ToT (10 bit field, 9 used)
//   DTQ_TSPECT  (acquisition mode "spectroscopy-timing": ADC + ToA + ToT):
//     payload[0..1]   : chmask, 64 bit (channel 0 = LSB of payload[0])
//     payload[2..3]   : qdmask, 64 bit
//     then for each set bit of chmask, channel ascending:
//                       wordE: [27:14] energy HG (14 bit), [13:0] energy LG (14 bit)
//                       wordT: [25:10] ToA (16 bit), [9:0] ToT
//   DTQ_SPECT   (spectroscopy only): like TSPECT but one wordE per channel
// If your firmware revision packs the payload differently, adjust only the
// masks below (or in event_decoder.cpp).
// ---------------------------------------------------------------------------
constexpr uint32_t HIT_CH_MASK  = 0x3Fu;   // 6 bit channel
constexpr uint32_t HIT_CH_SHIFT = 26;
constexpr uint32_t HIT_TOA_MASK = 0xFFFFu; // 16 bit ToA
constexpr uint32_t HIT_TOA_SHIFT = 10;
constexpr uint32_t HIT_TOT_MASK = 0x3FFu;  // 10 bit field (TOT_NBIT = 9)
constexpr uint32_t HIT_TOT_SHIFT = 0;

constexpr uint32_t LIST_NHITS_MASK = 0xFFFFu; // nhits in payload[0]

constexpr uint32_t EN_HG_MASK  = 0x3FFFu;  // 14 bit
constexpr uint32_t EN_HG_SHIFT = 14;
constexpr uint32_t EN_LG_MASK  = 0x3FFFu;
constexpr uint32_t EN_LG_SHIFT = 0;
