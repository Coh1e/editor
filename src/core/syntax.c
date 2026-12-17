#include "syntax.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <tree_sitter/api.h>
#include "syntax_queries.h"

struct SyntaxLanguage {
    const char *names;
    const TSLanguage *(*grammar)(void);
    const char *query;
};

#define LANGUAGE(id, names) {names, tree_sitter_##id, query_##id}
static const SyntaxLanguage languages[] = {LANGUAGE(c, " c h "),
                                           LANGUAGE(python, " python py python3 "),
                                           LANGUAGE(javascript, " js javascript jsx mjs cjs "),
                                           LANGUAGE(rust, " rust rs "),
                                           LANGUAGE(go, " go golang "),
                                           LANGUAGE(json, " json jsonc "),
                                           LANGUAGE(bash, " bash sh shell zsh "),
                                           LANGUAGE(yaml, " yaml yml "),
                                           LANGUAGE(toml, " toml ")};
#undef LANGUAGE

const SyntaxLanguage *syntax_language(const char *info, size_t n)
{
    if (!info) return NULL;
    size_t i = 0, j = 1;
    char name[32] = " ";
    while (i < n && (info[i] == ' ' || info[i] == '\t')) i++;
    while (i < n && info[i] != ' ' && info[i] != '\t' && info[i] != '\r') {
        unsigned char c = (unsigned char)info[i++];
        if (!c || j >= sizeof name - 2) return NULL;
        name[j++] = (char)(c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c);
    }
    if (j == 1) return NULL;
    name[j] = ' ';
    for (size_t k = 0; k < sizeof languages / sizeof languages[0]; k++)
        if (strstr(languages[k].names, name)) return &languages[k];
    return NULL;
}

static SyntaxRole role(const char *name, size_t n)
{
    static const struct {
        const char *name;
        SyntaxRole role;
    } rules[] = {{"comment", SYNTAX_COMMENT},   {"escape", SYNTAX_ESCAPE},
                 {"property", SYNTAX_PROPERTY}, {"string.special.key", SYNTAX_PROPERTY},
                 {"string", SYNTAX_STRING},     {"character", SYNTAX_STRING},
                 {"number", SYNTAX_CONSTANT},   {"float", SYNTAX_CONSTANT},
                 {"boolean", SYNTAX_CONSTANT},  {"constant", SYNTAX_CONSTANT},
                 {"type", SYNTAX_TYPE},         {"constructor", SYNTAX_TYPE},
                 {"tag", SYNTAX_TYPE},          {"function", SYNTAX_FUNCTION},
                 {"method", SYNTAX_FUNCTION},   {"keyword", SYNTAX_KEYWORD},
                 {"attribute", SYNTAX_KEYWORD}, {"operator", SYNTAX_OPERATOR}};
    for (size_t i = 0; i < sizeof rules / sizeof rules[0]; i++) {
        size_t len = strlen(rules[i].name);
        if (n >= len && (n == len || name[len] == '.') && !memcmp(name, rules[i].name, len))
            return rules[i].role;
    }
    return SYNTAX_PLAIN;
}

unsigned char *syntax_parse(const SyntaxLanguage *language, const char *text, size_t length)
{
    if (!language || !text || !length || length > 1024 * 1024) return NULL;
    const TSLanguage *grammar = language->grammar();
    TSParser *parser = ts_parser_new();
    TSTree *tree = NULL;
    TSQuery *query = NULL;
    TSQueryCursor *cursor = NULL;
    unsigned char *colors = NULL;
    uint32_t offset;
    TSQueryError error;
    if (!parser || !ts_parser_set_language(parser, grammar)) goto done;
    tree = ts_parser_parse_string(parser, NULL, text, (uint32_t)length);
    if (!tree) goto done;
    query =
        ts_query_new(grammar, language->query, (uint32_t)strlen(language->query), &offset, &error);
    if (!query) goto done;
    /* The C query cursor returns predicates to the caller. Skip patterns that
     * need a regex or local-scope evaluator rather than coloring every match. */
    for (uint32_t i = 0; i < ts_query_pattern_count(query); i++) {
        uint32_t count = 0;
        ts_query_predicates_for_pattern(query, i, &count);
        if (count) ts_query_disable_pattern(query, i);
    }
    cursor = ts_query_cursor_new();
    if (!cursor) goto done;
    colors = calloc(length, 1);
    if (!colors) goto done;
    ts_query_cursor_exec(cursor, query, ts_tree_root_node(tree));
    TSQueryMatch match;
    while (ts_query_cursor_next_match(cursor, &match)) {
        for (uint16_t i = 0; i < match.capture_count; i++) {
            TSQueryCapture cap = match.captures[i];
            uint32_t n;
            const char *name = ts_query_capture_name_for_id(query, cap.index, &n);
            SyntaxRole style = role(name, n);
            if (!style) continue;
            /* The TOML query captures the entire pair for a bare key. */
            if (style == SYNTAX_PROPERTY && !strcmp(ts_node_type(cap.node), "pair") &&
                ts_node_named_child_count(cap.node))
                cap.node = ts_node_named_child(cap.node, 0);
            uint32_t end = ts_node_end_byte(cap.node);
            if (end > length) continue;
            for (uint32_t j = ts_node_start_byte(cap.node); j < end; j++) {
                /* A method also matches the generic property query, in either order. */
                if (style == SYNTAX_PROPERTY && colors[j] == SYNTAX_FUNCTION) continue;
                if (style > colors[j] || (style == SYNTAX_FUNCTION && colors[j] == SYNTAX_PROPERTY))
                    colors[j] = (unsigned char)style;
            }
        }
    }
done:
    if (cursor) ts_query_cursor_delete(cursor);
    if (query) ts_query_delete(query);
    if (tree) ts_tree_delete(tree);
    if (parser) ts_parser_delete(parser);
    return colors;
}
