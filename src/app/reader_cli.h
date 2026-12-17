#pragma once
#include "platform/notes.h"

/* Returns -1 for arguments belonging to the interactive frontend. */
int reader_cli(int argc, NotePath **argv, const char *program);
void reader_help(FILE *stream, const char *program);
