#pragma once

/* Publish a closed temporary file in the destination directory. */
int atomic_replace_file(const char *tmp, const char *path, int exists);
void atomic_discard_temp(const char *tmp);
