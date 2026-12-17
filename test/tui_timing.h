#pragma once

#include <stdint.h>

enum { TIMING_SAMPLES = 200, TIMING_WARMUP = 2 };
typedef struct {
    int64_t decoded, submitted;
} TimingEvent;

typedef struct {
    TimingEvent events[TIMING_WARMUP+TIMING_SAMPLES];
    int64_t entry, loaded, terminal, first_frame, index_start, index_end;
    unsigned count, scans;
} TimingReport;

void timing_entry(void);
void timing_loaded(void);
void timing_begin(void);
void timing_key(void);
void timing_frame(void);
void timing_flush(void);
