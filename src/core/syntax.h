#pragma once
#include <stddef.h>

typedef enum {
    SYNTAX_PLAIN,
    SYNTAX_OPERATOR,
    SYNTAX_KEYWORD,
    SYNTAX_TYPE,
    SYNTAX_FUNCTION,
    SYNTAX_CONSTANT,
    SYNTAX_STRING,
    SYNTAX_PROPERTY,
    SYNTAX_ESCAPE,
    SYNTAX_COMMENT
} SyntaxRole;

typedef struct SyntaxLanguage SyntaxLanguage;
const SyntaxLanguage *syntax_language(const char *info, size_t length);
/* Returns one role per UTF-8 source byte. Caller frees the result. */
unsigned char *syntax_parse(const SyntaxLanguage *language, const char *text, size_t length);
