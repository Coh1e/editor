#include "reader_cli.h"
#include <string.h>

#ifdef _WIN32
int wmain(int argc, wchar_t **argv)
#else
int main(int argc, char **argv)
#endif
{
    int rc = reader_cli(argc, argv, "xie-reader");
    if (rc >= 0) return rc;
#ifdef _WIN32
    int help = argc == 2 && !wcscmp(argv[1], L"--help");
#else
    int help = argc == 2 && !strcmp(argv[1], "--help");
#endif
    reader_help(help ? stdout : stderr, "xie-reader");
    return help ? 0 : 2;
}
