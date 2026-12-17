#pragma once

#include <stdio.h>
#include <stdint.h>

typedef struct {
    uint64_t device, file, size, modified, changed, msec_part, csec_part;
} NoteStamp;

/* Zero means the caller must read the file instead of trusting metadata. */
int note_stamp(const char *path, NoteStamp *stamp);
/* Stamp the open file, even if its original pathname has been replaced. */
int note_stream_stamp(FILE *stream, NoteStamp *stamp);

#ifdef _WIN32
#include <wchar.h>
typedef wchar_t NotePath;
#else
typedef char NotePath;
#endif

char *note_utf8(const NotePath *path);
FILE *note_open(const char *path);
FILE *note_create(const char *path);
int note_exists(const char *path);
int note_directory(const char *path);
#ifndef __EMSCRIPTEN__
/* Explicit user action only. Caller validates the local image path or web URL. */
int note_launch(const char *target);
#endif
int note_make_directory(const char *path);
int note_plain_file(const char *root, const char *path);
int note_same(const char *a, const char *b);
int note_compare_name(const char *a, const char *b);
char *note_absolute(const char *path);
char *note_root(const char *file);
int note_scan(const char *root, int (*visit)(const char *, void *), void *context);
int note_scan_observed(const char *root, int (*visit)(const char *, void *),
                       int (*skip_path)(const char *, void *), void (*enter)(const char *, void *),
                       void *context);
int note_list(const char *root, int (*file)(const char *, void *),
              int (*directory)(const char *, void *), void *context);
/* skip_path returns positive to prune a path, negative to stop the scan. */
int note_scan_filtered(const char *root, int (*visit)(const char *, void *),
                       int (*skip_path)(const char *, void *), void *context);
char *note_join(const char *base, size_t len, const char *name);
int note_markdown(const char *name);
