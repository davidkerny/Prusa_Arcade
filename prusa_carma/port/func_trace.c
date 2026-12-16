/*
 * The code a race runs (PC test, make host-cov: everything built with -finstrument-functions):
 * from the script's "freeze" step on, every function entered is recorded once; at each later
 * "mem" step "wfunc TAG OFFSET" lines name them (offsets from __executable_start;
 * tools/host_test/code_report.py maps them to names and sizes them as the M4 build has them).
 * That is the code the printer needs after a race has been loaded (HANDOFF.md, phase C: with a
 * snapshot the loaders, menus and the rest need not be in the image).
 */
#ifdef CARMA_FUNC_TRACE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define NOI __attribute__((no_instrument_function))

#define SLOTS (1u << 16)

extern char __executable_start[];
static uintptr_t* seen;
static int tracing;
static unsigned count;

NOI void carma_func_trace_start(void) {
    if (seen == NULL) {
        seen = calloc(SLOTS, sizeof(uintptr_t));
    }
    tracing = seen != NULL;
}

NOI void __cyg_profile_func_enter(void* fn, void* call_site) {
    uintptr_t a = (uintptr_t)fn;
    unsigned h;
    (void)call_site;
    if (!tracing) {
        return;
    }
    h = (unsigned)(a * 2654435761u) & (SLOTS - 1);
    while (seen[h] != 0) {
        if (seen[h] == a) {
            return;
        }
        h = (h + 1) & (SLOTS - 1);
    }
    if (count < SLOTS / 2) {
        seen[h] = a;
        count++;
    }
}

NOI void __cyg_profile_func_exit(void* fn, void* call_site) {
    (void)fn;
    (void)call_site;
}

NOI void carma_func_trace_report(const char* tag) {
    unsigned i;
    if (seen == NULL) {
        return;
    }
    printf("wfuncs %s: %u functions entered since the freeze\n", tag, count);
    for (i = 0; i < SLOTS; i++) {
        if (seen[i] != 0) {
            printf("wfunc %s 0x%x\n", tag, (unsigned)(seen[i] - (uintptr_t)__executable_start));
        }
    }
}
#endif
