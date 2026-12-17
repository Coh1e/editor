#pragma once
#include <stdint.h>
#include "picker.h"

typedef struct Scan Scan;
typedef struct {
    Scan *running, *pending;
    Worker *closing;
    XieLinkCache cache;
} Scans;

int scan_start(Scans *q, Picker *list, Tabs *tabs, int kind, const char *root);
/* Takes ownership of both lookup strings, even on failure. */
int scan_targets(Scans *q, Picker *list, Tabs *tabs, WikiLookup lookup);
int scan_directory(Scans *q, Picker *list, Tabs *tabs, int parent);
int scan_refresh(Scans *q, Picker *list, Tabs *tabs, const char *query);
void scan_cancel(Scans *q);
void scan_close(Scans *q, Picker *list);
void scan_dismiss(Scans *q, Picker *list);
int scan_complete(Scans *q, Picker *list, Tabs *tabs, int code);
intptr_t scan_event(Scans *q);
int scan_finish(Scans *q, Picker *list, Tabs *tabs, const char *query);
void scan_free(Scans *q);
