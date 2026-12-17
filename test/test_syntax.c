#include "core/syntax.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    static const struct {
        const char *lang, *code, *word;
        SyntaxRole role;
    } cases[] = {{" C linenos", "int main(void) { return 1; }", "return", SYNTAX_KEYWORD},
                 {"c", "/* first\n第二行 */\nint n;", "第二行", SYNTAX_COMMENT},
                 {"python", "def greet():\n    return '中文'\n", "中文", SYNTAX_STRING},
                 {"js", "const n = 42;", "42", SYNTAX_CONSTANT},
                 {"js", "client.send(42)", "send", SYNTAX_FUNCTION},
                 {"js", "client.send", "send", SYNTAX_PROPERTY},
                 {"jsx", "<section>中文</section>", "section", SYNTAX_TYPE},
                 {"JSX", "<div></div>", "div", SYNTAX_TYPE},
                 {"jsx", "<Card title='标题'/>", "Card", SYNTAX_TYPE},
                 {"jsx", "<Card title='标题'/>", "title", SYNTAX_PROPERTY},
                 {"jsx", "<Card>{value}</Card>", "value", SYNTAX_PLAIN},
                 {"rs", "fn main() { let n = 1; }", "fn", SYNTAX_KEYWORD},
                 {"go", "package main\nfunc main() {}", "func", SYNTAX_KEYWORD},
                 {"JSON", "{\"value\":true}", "value", SYNTAX_PROPERTY},
                 {"sh", "echo \"hello\"", "hello", SYNTAX_STRING},
                 {"yml", "title: hello\n", "title", SYNTAX_PROPERTY},
                 {"toml", "count = 3\n", "3", SYNTAX_CONSTANT},
                 {"c", "int main(void) { int number = 3; }", "number", SYNTAX_PLAIN}};
    if (syntax_language("unknown", 7) || syntax_language("", 0) || syntax_language("j", 1) ||
        syntax_parse(NULL, "a", 1))
        return 1;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const char *lang = cases[i].lang, *code = cases[i].code;
        const SyntaxLanguage *language = syntax_language(lang, strlen(lang));
        const char *word = strstr(code, cases[i].word);
        unsigned char *colors = syntax_parse(language, code, strlen(code));
        if (!word || !colors || !language) {
            fprintf(stderr, "missing capture for %s\n", lang);
            return 1;
        }
        size_t size = strlen(cases[i].word);
        if (!size) return 1;
        do {
            for (size_t j = 0; j < size; j++) {
                unsigned style = colors[(size_t)(word - code) + j];
                if (style != cases[i].role) {
                    fprintf(stderr, "%s %s at %zu: got %u, expected %u\n", lang, cases[i].word,
                            (size_t)(word - code) + j, style, (unsigned)cases[i].role);
                    return 1;
                }
            }
            word = strstr(word + size, cases[i].word);
        } while (word);
        free(colors);
    }
    puts("syntax OK");
    return 0;
}
