/*
 * gem5-checkpoint.c: Nugget phase-bound hook that turns a selected region into
 * a gem5 checkpoint. Drop-in replacement for toolchain/Nugget/hooks/phase-bound.c
 * (same symbols: nugget_init, nugget_{warmup,start,end}_marker_hook,
 * nugget_roi_{begin,end}_). Build it into the phase-bound executable the usual way.
 *
 * Events (thresholds come from the phasebound-markers.csv row, as for the timer hook):
 *   warmup marker -> m5 checkpoint  (warmup start: restore here, warm caches in timing mode)
 *   start marker  -> m5 resetstats + workbegin   (measured region begins)
 *   end marker    -> m5 dumpstats + workend, then m5 exit
 *
 * NUGGET_GEM5_MODE (env):
 *   checkpoint  (default) take the checkpoint at the warmup marker (or at the start
 *               marker when warmup==0), then keep running so later events still fire
 *               if the simulator continues.
 *   measure     no checkpoint; only stats/work markers (for runs restored from one).
 *   off         print only; lets the same binary run on real hardware.
 *
 * m5ops: under KVM the magic-instruction m5ops are not trapped, so the address
 * (MMIO) variant is used by default. Link libm5.a from gem5/util/m5 built for x86
 * (scons build/x86/out/m5) and call m5op_addr setup via map_m5_mem() first.
 * NUGGET_GEM5_M5OP=inst selects the instruction variant (atomic/timing CPU only).
 *
 * GPU: before a checkpoint the GPU queue is drained (hipDeviceSynchronize /
 * cudaDeviceSynchronize, both weak), so no kernel or DMA is in flight in the
 * checkpoint. This changes the checkpoint binary's timing only.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gem5/m5ops.h>
#include "m5_mmap.h"

int hipDeviceSynchronize(void) __attribute__((weak));
int cudaDeviceSynchronize(void) __attribute__((weak));

static uint64_t warmup_threshold, start_threshold, end_threshold, counter;
static int if_warmup_not_met, if_start_not_met, if_end_not_met;
static enum { M_CHECKPOINT, M_MEASURE, M_OFF } mode = M_CHECKPOINT;
static int use_addr = 1;

static void gpu_drain(void) {
    if (hipDeviceSynchronize) hipDeviceSynchronize();
    if (cudaDeviceSynchronize) cudaDeviceSynchronize();
}
static void m5_ckpt(void)  { if (use_addr) m5_checkpoint_addr(0, 0); else m5_checkpoint(0, 0); }
static void m5_reset(void) { if (use_addr) m5_reset_stats_addr(0, 0); else m5_reset_stats(0, 0); }
static void m5_dump(void)  { if (use_addr) m5_dump_stats_addr(0, 0); else m5_dump_stats(0, 0); }
static void m5_wb(void)    { if (use_addr) m5_work_begin_addr(0, 0); else m5_work_begin(0, 0); }
static void m5_we(void)    { if (use_addr) m5_work_end_addr(0, 0); else m5_work_end(0, 0); }
static void m5_ex(void)    { if (use_addr) m5_exit_addr(0); else m5_exit(0); }

static void take_checkpoint(const char *where) {
    if (mode != M_CHECKPOINT) return;
    printf("[gem5-markers] checkpoint at %s marker\n", where); fflush(stdout);
    gpu_drain();
    m5_ckpt();
}
static void warmup_event(void) { printf("Warmup event\n"); take_checkpoint("warmup"); }
static void start_event(void) {
    printf("Start event\n"); fflush(stdout);
    if (warmup_threshold == 0) take_checkpoint("start");
    if (mode == M_OFF) return;
    m5_reset(); m5_wb();
}
static void end_event(void) {
    printf("End event\n"); fflush(stdout);
    if (mode != M_OFF) { gpu_drain(); m5_we(); m5_dump(); m5_ex(); }
    exit(0);
}

void nugget_init(uint64_t warmup_count, uint64_t start_count, uint64_t end_count) {
    const char *m = getenv("NUGGET_GEM5_MODE"), *op = getenv("NUGGET_GEM5_M5OP");
    if (m && !strcmp(m, "measure")) mode = M_MEASURE;
    else if (m && !strcmp(m, "off")) mode = M_OFF;
    if (op && !strcmp(op, "inst")) use_addr = 0;
    if (mode != M_OFF && use_addr) map_m5_mem();
    warmup_threshold = warmup_count;
    start_threshold = start_count;
    end_threshold = end_count == 0 ? 1 : end_count;
    printf("[gem5-markers] mode=%s m5op=%s warmup=%llu start=%llu end=%llu\n",
           mode == M_CHECKPOINT ? "checkpoint" : mode == M_MEASURE ? "measure" : "off",
           use_addr ? "addr" : "inst", (unsigned long long)warmup_threshold,
           (unsigned long long)start_threshold, (unsigned long long)end_threshold);
    /* same state-machine start as phase-bound.c */
    if (warmup_threshold == 0 && start_threshold == 0) { start_event(); if_end_not_met = 1; }
    else if (warmup_threshold == 0) { if (start_threshold == 0) start_threshold = 1; if_start_not_met = 1; }
    else { if (start_threshold == 0) start_threshold = 1; if_warmup_not_met = 1; }
}

void nugget_roi_begin_(void) { printf("ROI begin\n"); }
void nugget_roi_end_(void) { printf("ROI end\n"); }

void nugget_warmup_marker_hook(void) {
    if (if_warmup_not_met && ++counter == warmup_threshold) {
        if_warmup_not_met = 0; counter = 0; warmup_event(); if_start_not_met = 1;
    }
}
void nugget_start_marker_hook(void) {
    if (if_start_not_met && ++counter == start_threshold) {
        if_start_not_met = 0; counter = 0; start_event(); if_end_not_met = 1;
    }
}
void nugget_end_marker_hook(void) {
    if (if_end_not_met && ++counter == end_threshold) { if_end_not_met = 0; end_event(); }
}
