#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tui_timing.h"
#include "app/relations.h"
#include "platform/worker.h"

static TimingReport report;
static Worker *indexer;
static volatile LONG stop;
static int64_t started;

static int64_t now(void)
{
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return q.QuadPart;
}

/* Supply immutable bodies without including disk throughput in the load.
   Each pass parses and resolves every link with the editor's own scanner. */
static int sample_note(const char *path, Edit *doc)
{
    (void)path;
    static const char body[] = "# Note\n\nSee [[00000]] and [another](01234.md).\n";
    return edit_init(doc, body, sizeof body - 1);
}

static void scan(void *unused)
{
    (void)unused;
    enum { NOTES = 10000 };
    char (*names)[32] = calloc(NOTES, sizeof *names);
    char **items = calloc(NOTES, sizeof *items);
    if (names && items) {
        for (unsigned i = 0; i < NOTES; i++) {
            snprintf(names[i], sizeof names[i], "notes/%05u.md", i);
            items[i] = names[i];
        }
        report.index_start = now();
        do {
            Relations r = {.root = "notes",
                           .items = items,
                           .count = NOTES,
                           .focus = items[0],
                           .load = sample_note};
            int ok = !relations_scan(&r) && r.references == NOTES - 1;
            for (size_t j = 0; j < r.references; j++) free(r.refs[j].context);
            free(r.refs);
            if (!ok) {
                report.scans = 0;
                break;
            }
            report.scans++;
        } while (!InterlockedCompareExchange(&stop, 0, 0));
        report.index_end = now();
    }
    free(items);
    free(names);
}

void timing_entry(void)
{
    report.entry = now();
}

void timing_loaded(void)
{
    report.loaded = now();
}

void timing_begin(void)
{
    report.terminal = now();
    if (getenv("XIE_TUI_TIMING_INDEX")) indexer = worker_start(scan, NULL);
}

void timing_key(void)
{
    started = now();
}

void timing_frame(void)
{
    int64_t end = now();
    if (!report.first_frame) report.first_frame = end;
    if (!started) return;
    if (report.count < TIMING_WARMUP + TIMING_SAMPLES)
        report.events[report.count] = (TimingEvent){started, end};
    report.count++;
    started = 0;
}

void timing_flush(void)
{
    if (indexer) {
        InterlockedExchange(&stop, 1);
        worker_join(indexer);
    }
    /* No file I/O between keys. A short write fails the parent's size check. */
    const char *path = getenv("XIE_TUI_TIMING_FILE");
    FILE *out = path ? fopen(path, "wbx") : NULL;
    if (out) {
        fwrite(&report, sizeof report, 1, out);
        fclose(out);
    }
}
