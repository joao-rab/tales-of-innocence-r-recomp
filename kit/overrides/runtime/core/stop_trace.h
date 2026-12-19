#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Completed host calls on this thread, oldest first when dumped. */
typedef struct {
    const char *name;
    uint32_t lr, a0, a1, result;
    int stub;
} StopCall;
static __thread StopCall stop_calls[16];
static __thread unsigned stop_next, stop_count;
static int stop_enabled(void) {
    static __thread int state;
    if (!state) {
        const char *s = getenv("NATIV_STOP_TRACE");
        state = s && !strcmp(s,"1") ? 1 : -1;
    }
    return state == 1;
}
static void stop_record(StopCall item) {
    stop_calls[stop_next] = item;
    stop_next = (stop_next + 1) % 16;
    if (stop_count < 16) ++stop_count;
}
static void stop_dump(FILE *out, const uint32_t *regs) {
    fprintf(out,"[stop] recent host calls on stopping thread (oldest first)\n");
    for (unsigned i=0; i<stop_count; ++i) {
        StopCall v = stop_calls[(stop_next + 16 - stop_count + i) % 16];
        fprintf(out,"[stop] %s%s lr=%#x a0=%#x a1=%#x result=%#x\n",
                v.name ? v.name : "?", v.stub ? " (stub)" : "", v.lr,v.a0,v.a1,v.result);
    }
    for (unsigned i=0; i<16; ++i)
        fprintf(out,"[stop] r%u=%#x\n",i,regs[i]);
}
