/*
 * hwstats.c (local, 2026-12-14): the hardware figures the on-screen stats show (overlay.cpp draw_hud): CPU and GPU use,
 * video and system memory. Read once a second on a thread of its own, and only while something asks
 * (hwstats_get, every frame the full stats are on screen): a few seconds without a request and it stops reading.
 *
 *   CPU use      GetSystemTimes (the whole machine, as Task Manager and Afterburner show it)
 *   RAM          GlobalMemoryStatusEx (in use, the whole machine)
 *   GPU          AMD: ADL (atiadlxx.dll: ADL2_New_QueryPMLogData_Get edge temperature and graphics activity,
 *                ADL2_Adapter_VRAMUsage_Get); NVIDIA: NVML (nvml.dll); else, and for whatever those don't give,
 *                Windows' performance counters (PDH: GPU Engine 3D utilisation, GPU Adapter Memory dedicated use)
 *   (no temperatures: Windows has no API for them without a kernel driver; dropped at the user's request)
 *
 * ADL's definitions: AMD Display Library SDK (GPUOpen-LibrariesAndSDKs/display-library, MIT): the sensor indices and
 * structures used here are copied from adl_defines.h / adl_structures.h. Linux reads CPU and RAM from procfs.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "hwstats.h"

#ifdef _WIN32
#include <windows.h>
#include <pdh.h>
#ifndef PDH_MORE_DATA
#define PDH_MORE_DATA 0x800007D2L
#endif

static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static HwStats cur;
static volatile uint64_t last_ask_ms;
static int running;

static uint64_t now_ms(void) { return GetTickCount64(); }

/* ---- AMD: ADL */
#define ADL_PMLOG_MAX_SENSORS 256
#define ADL_PMLOG_TEMPERATURE_EDGE 8
#define ADL_PMLOG_INFO_ACTIVITY_GFX 19
typedef struct { int supported; int value; } ADLSingleSensorData;
typedef struct { int size; ADLSingleSensorData sensors[ADL_PMLOG_MAX_SENSORS]; } ADLPMLogDataOutput;
typedef void *ADL_CONTEXT_HANDLE;
typedef void *(__stdcall *ADL_MAIN_MALLOC_CALLBACK)(int);
typedef int (*ADL2_Main_Control_Create_t)(ADL_MAIN_MALLOC_CALLBACK, int, ADL_CONTEXT_HANDLE *);
typedef int (*ADL2_Adapter_NumberOfAdapters_Get_t)(ADL_CONTEXT_HANDLE, int *);
typedef int (*ADL2_Adapter_Active_Get_t)(ADL_CONTEXT_HANDLE, int, int *);
typedef int (*ADL2_New_QueryPMLogData_Get_t)(ADL_CONTEXT_HANDLE, int, ADLPMLogDataOutput *);
typedef int (*ADL2_Adapter_VRAMUsage_Get_t)(ADL_CONTEXT_HANDLE, int, int *);
static void *__stdcall adl_alloc(int n) { return malloc((size_t)n); }
static struct { ADL_CONTEXT_HANDLE ctx; int adapter; ADL2_New_QueryPMLogData_Get_t pmlog; ADL2_Adapter_VRAMUsage_Get_t vram; } adl;
static int adl_open(void) {
	HMODULE h = LoadLibraryA("atiadlxx.dll"); if (!h) h = LoadLibraryA("atiadlxy.dll"); if (!h) return 0;
	ADL2_Main_Control_Create_t create = (ADL2_Main_Control_Create_t)(void *)GetProcAddress(h, "ADL2_Main_Control_Create");
	ADL2_Adapter_NumberOfAdapters_Get_t count = (ADL2_Adapter_NumberOfAdapters_Get_t)(void *)GetProcAddress(h, "ADL2_Adapter_NumberOfAdapters_Get");
	ADL2_Adapter_Active_Get_t active = (ADL2_Adapter_Active_Get_t)(void *)GetProcAddress(h, "ADL2_Adapter_Active_Get");
	adl.pmlog = (ADL2_New_QueryPMLogData_Get_t)(void *)GetProcAddress(h, "ADL2_New_QueryPMLogData_Get");
	adl.vram = (ADL2_Adapter_VRAMUsage_Get_t)(void *)GetProcAddress(h, "ADL2_Adapter_VRAMUsage_Get");
	if (!create || !count || !active || create(adl_alloc, 1, &adl.ctx) != 0) return 0;
	int n = 0; count(adl.ctx, &n); adl.adapter = -1;
	for (int i = 0; i < n && adl.adapter < 0; i++) { int st = 0; if (active(adl.ctx, i, &st) == 0 && st) adl.adapter = i; }
	if (adl.adapter < 0 && n > 0) adl.adapter = 0;
	return adl.adapter >= 0;
}
static void adl_read(HwStats *s) {
	if (adl.pmlog) {
		static ADLPMLogDataOutput o; memset(&o, 0, sizeof o); o.size = sizeof o;
		if (adl.pmlog(adl.ctx, adl.adapter, &o) == 0) {
			if (o.sensors[ADL_PMLOG_TEMPERATURE_EDGE].supported) { s->gpu_temp = (float)o.sensors[ADL_PMLOG_TEMPERATURE_EDGE].value; s->has_gpu_temp = 1; }
			if (o.sensors[ADL_PMLOG_INFO_ACTIVITY_GFX].supported) { s->gpu_pct = (float)o.sensors[ADL_PMLOG_INFO_ACTIVITY_GFX].value; s->has_gpu_pct = 1; }
		}
	}
	if (adl.vram) { int mb = 0; if (adl.vram(adl.ctx, adl.adapter, &mb) == 0 && mb > 0) { s->vram_gb = mb / 1024.0f; s->has_vram = 1; } }
}

/* ---- NVIDIA: NVML */
typedef struct { unsigned gpu, memory; } nvmlUtilization_t;
typedef struct { unsigned long long total, free, used; } nvmlMemory_t;
typedef int (*nvmlInit_t)(void);
typedef int (*nvmlDeviceGetHandleByIndex_t)(unsigned, void **);
typedef int (*nvmlDeviceGetTemperature_t)(void *, int, unsigned *);
typedef int (*nvmlDeviceGetUtilizationRates_t)(void *, nvmlUtilization_t *);
typedef int (*nvmlDeviceGetMemoryInfo_t)(void *, nvmlMemory_t *);
static struct { void *dev; nvmlDeviceGetTemperature_t temp; nvmlDeviceGetUtilizationRates_t util; nvmlDeviceGetMemoryInfo_t mem; } nv;
static int nvml_open(void) {
	HMODULE h = LoadLibraryA("nvml.dll"); if (!h) h = LoadLibraryA("C:\\Program Files\\NVIDIA Corporation\\NVSMI\\nvml.dll"); if (!h) return 0;
	nvmlInit_t init = (nvmlInit_t)(void *)GetProcAddress(h, "nvmlInit_v2");
	nvmlDeviceGetHandleByIndex_t get = (nvmlDeviceGetHandleByIndex_t)(void *)GetProcAddress(h, "nvmlDeviceGetHandleByIndex_v2");
	nv.temp = (nvmlDeviceGetTemperature_t)(void *)GetProcAddress(h, "nvmlDeviceGetTemperature");
	nv.util = (nvmlDeviceGetUtilizationRates_t)(void *)GetProcAddress(h, "nvmlDeviceGetUtilizationRates");
	nv.mem = (nvmlDeviceGetMemoryInfo_t)(void *)GetProcAddress(h, "nvmlDeviceGetMemoryInfo");
	return init && get && init() == 0 && get(0, &nv.dev) == 0;
}
static void nvml_read(HwStats *s) {
	unsigned t; nvmlUtilization_t u; nvmlMemory_t m;
	if (nv.temp && nv.temp(nv.dev, 0, &t) == 0) { s->gpu_temp = (float)t; s->has_gpu_temp = 1; }
	if (nv.util && nv.util(nv.dev, &u) == 0) { s->gpu_pct = (float)u.gpu; s->has_gpu_pct = 1; }
	if (nv.mem && nv.mem(nv.dev, &m) == 0) { s->vram_gb = (float)(m.used / (1024.0 * 1024.0 * 1024.0)); s->has_vram = 1; }
}

/* ---- any GPU: Windows' performance counters (English names: the counters' own, whatever the system language) */
static PDH_HQUERY pq; static PDH_HCOUNTER pc_gpu, pc_vram; static int pdh_ok;
static void pdh_open(void) {
	if (PdhOpenQueryW(0, 0, &pq) != ERROR_SUCCESS) return;
	int a = PdhAddEnglishCounterW(pq, L"\\GPU Engine(*engtype_3D)\\Utilization Percentage", 0, &pc_gpu) == ERROR_SUCCESS;
	int b = PdhAddEnglishCounterW(pq, L"\\GPU Adapter Memory(*)\\Dedicated Usage", 0, &pc_vram) == ERROR_SUCCESS;
	if (!a) pc_gpu = 0; if (!b) pc_vram = 0;
	pdh_ok = a || b; if (pdh_ok) PdhCollectQueryData(pq);
}
static double pdh_array(PDH_HCOUNTER c, int sum) {
	DWORD sz = 0, n = 0; double r = 0;
	if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &sz, &n, 0) != (PDH_STATUS)PDH_MORE_DATA || !sz) return -1;
	PDH_FMT_COUNTERVALUE_ITEM_W *it = malloc(sz); if (!it) return -1;
	if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &sz, &n, it) == ERROR_SUCCESS)
		for (DWORD i = 0; i < n; i++) { double v = it[i].FmtValue.doubleValue; if (sum) r += v; else if (v > r) r = v; }
	free(it); return r;
}
static void pdh_read(HwStats *s) {
	if (!pdh_ok || PdhCollectQueryData(pq) != ERROR_SUCCESS) return;
	if (pc_gpu && !s->has_gpu_pct) { double v = pdh_array(pc_gpu, 1); if (v >= 0) { s->gpu_pct = (float)(v > 100 ? 100 : v); s->has_gpu_pct = 1; } }
	if (pc_vram && !s->has_vram) { double v = pdh_array(pc_vram, 0); if (v > 0) { s->vram_gb = (float)(v / (1024.0 * 1024.0 * 1024.0)); s->has_vram = 1; } }
}

static uint64_t ft(FILETIME f) { return (uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime; }
static void *poller(void *arg) {
	(void)arg;
	const int have_adl = adl_open(), have_nv = !have_adl && nvml_open();
	pdh_open();
	fprintf(stderr, "    hwstats: GPU sensors from %s%s\n", have_adl ? "ADL (AMD)" : have_nv ? "NVML (NVIDIA)" : "none", pdh_ok ? ", Windows counters" : "");
	uint64_t pi = 0, pk = 0, pu = 0;
	for (;;) {
		HwStats s; memset(&s, 0, sizeof s);
		FILETIME fi, fk, fu;
		if (GetSystemTimes(&fi, &fk, &fu)) {
			uint64_t i = ft(fi), k = ft(fk), u = ft(fu), di = i - pi, dt = (k - pk) + (u - pu);
			if (pk && dt) { s.cpu_pct = (float)(100.0 * (1.0 - (double)di / (double)dt)); if (s.cpu_pct < 0) s.cpu_pct = 0; s.has_cpu_pct = 1; }
			pi = i; pk = k; pu = u;
		}
		MEMORYSTATUSEX ms = { .dwLength = sizeof ms };
		if (GlobalMemoryStatusEx(&ms)) { s.ram_gb = (float)((ms.ullTotalPhys - ms.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0)); s.ram_total_gb = (float)(ms.ullTotalPhys / (1024.0 * 1024.0 * 1024.0)); s.has_ram = 1; }
		if (have_adl) adl_read(&s); else if (have_nv) nvml_read(&s);
		pdh_read(&s);
		s.valid = 1;
		pthread_mutex_lock(&mx); cur = s; pthread_mutex_unlock(&mx);
		Sleep(1000);
		while (now_ms() - __atomic_load_n(&last_ask_ms, __ATOMIC_RELAXED) > 3000) Sleep(250);   /* (not on screen: no reads) */
	}
	return 0;
}
void hwstats_get(HwStats *out) {
	__atomic_store_n(&last_ask_ms, now_ms(), __ATOMIC_RELAXED);
	if (!running) { running = 1; pthread_t t; if (!pthread_create(&t, 0, poller, 0)) pthread_detach(t); }
	pthread_mutex_lock(&mx); *out = cur; pthread_mutex_unlock(&mx);
}
#elif defined(__linux__)
#include <time.h>
#include <unistd.h>

static pthread_mutex_t linux_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t linux_once = PTHREAD_ONCE_INIT;
static HwStats linux_sample;
static time_t linux_requested;

static void *linux_poll(void *unused) {
    (void)unused;
    unsigned long long prev_total = 0, prev_idle = 0;
    for (;;) {
        pthread_mutex_lock(&linux_lock);
        int active = difftime(time(NULL), linux_requested) < 4;
        pthread_mutex_unlock(&linux_lock);
        if (!active) { prev_total = 0; sleep(1); continue; }
        HwStats sample = {0};
        FILE *fp = fopen("/proc/stat", "r");
        if (fp) {
            unsigned long long u,n,s,idle,io,irq,soft,steal;
            if (fscanf(fp,"cpu %llu %llu %llu %llu %llu %llu %llu %llu",
                       &u,&n,&s,&idle,&io,&irq,&soft,&steal) == 8) {
                idle += io;
                unsigned long long total = u+n+s+idle+irq+soft+steal;
                if (prev_total && total > prev_total && idle >= prev_idle && idle-prev_idle <= total-prev_total) {
                    sample.cpu_pct = 100.0f * (1.0f - (float)(idle-prev_idle)/(float)(total-prev_total));
                    sample.has_cpu_pct = 1;
                }
                prev_total = total; prev_idle = idle;
            }
            fclose(fp);
        }
        fp = fopen("/proc/meminfo", "r");
        if (fp) {
            char line[256];
            unsigned long long total = 0, available = 0;
            while (fgets(line,sizeof line,fp)) {
                if (sscanf(line,"MemTotal: %llu",&total) == 1) continue;
                if (sscanf(line,"MemAvailable: %llu",&available) == 1) break;
            }
            if (total && available && total >= available) {
                sample.ram_gb = (total-available)/1048576.0f;
                sample.ram_total_gb = total/1048576.0f;
                sample.has_ram = 1;
            }
            fclose(fp);
        }
        sample.valid = sample.has_cpu_pct || sample.has_ram;
        pthread_mutex_lock(&linux_lock);
        linux_sample = sample;
        pthread_mutex_unlock(&linux_lock);
        sleep(1);
    }
    return NULL;
}
static void linux_start(void) {
    pthread_t thread;
    if (!pthread_create(&thread,NULL,linux_poll,NULL)) pthread_detach(thread);
}
void hwstats_get(HwStats *out) {
    pthread_mutex_lock(&linux_lock);
    linux_requested = time(NULL);
    *out = linux_sample;
    pthread_mutex_unlock(&linux_lock);
    pthread_once(&linux_once,linux_start);
}

#else
void hwstats_get(HwStats *out) { memset(out, 0, sizeof *out); }
#endif

#ifdef _WIN32
#include <psapi.h>
unsigned hwstats_process_mb(void) {
	PROCESS_MEMORY_COUNTERS m;
	return GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m) ? (unsigned)(m.WorkingSetSize >> 20) : 0;
}
#elif defined(__linux__)
unsigned hwstats_process_mb(void) {
	unsigned long size = 0, resident = 0;
	FILE *f = fopen("/proc/self/statm", "r");
	if (!f) return 0;
	if (fscanf(f, "%lu %lu", &size, &resident) != 2) resident = 0;
	fclose(f);
	return (unsigned)((unsigned long long)resident * (unsigned long long)sysconf(_SC_PAGESIZE) >> 20);
}
#else
unsigned hwstats_process_mb(void) { return 0; }
#endif
