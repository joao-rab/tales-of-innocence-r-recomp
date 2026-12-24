/* hwstats.h (local, 2026-12-14): CPU / GPU use, temperatures and memory for the on-screen stats (hwstats.c) */
#ifndef RECOMP_HWSTATS_H
#define RECOMP_HWSTATS_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
	float cpu_pct, cpu_temp, gpu_pct, gpu_temp, vram_gb, ram_gb, ram_total_gb;
	int has_cpu_pct, has_cpu_temp, has_gpu_pct, has_gpu_temp, has_vram, has_ram, valid;
} HwStats;
/* the latest figures (read about once a second on a thread of hwstats.c's own, started by the first call; each call keeps
 * it reading for a few seconds). Fields whose has_* is 0 have no source on this machine */
void hwstats_get(HwStats *out);
/* this process's memory in RAM, in MB (0: unknown) */
unsigned hwstats_process_mb(void);
#ifdef __cplusplus
}
#endif
#endif
