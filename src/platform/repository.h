#pragma once

typedef struct Repository Repository;
typedef enum { NOTE_CLEAN, NOTE_ADDED, NOTE_MODIFIED, NOTE_IGNORED } NoteState;

/* Immutable after collection. Paths use absolute UTF-8 names with '/' separators. */
Repository *repository_read(const char *root);
/* Worker-local queries for a narrow lookup. Free before publishing. */
Repository *repository_probe(const char *root);
int repository_prune(const Repository *probe, const char *path, int directory);
NoteState repository_state(const Repository *repo, const char *path);
/* Aggregate tracked changes below one directory. Modified takes precedence. */
NoteState repository_folder(const Repository *repo, const char *path);
void repository_free(Repository *repo);
