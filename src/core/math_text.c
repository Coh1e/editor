#include "math_text.h"
#include "core/grow.h"
#include <stdlib.h>
#include <string.h>

/* This is a text projection, not a TeX interpreter. Never silently discard
   unknown commands or turn them into terminal control sequences. */
typedef struct {
    const char *s;
    size_t at, end, capacity;
    InlineView *out;
    const struct Alphabet *font;
} Math;

typedef struct {
    const char *name, *value;
} Symbol;
static const Symbol symbols[] = {{"alpha", "α"},
                                 {"beta", "β"},
                                 {"gamma", "γ"},
                                 {"delta", "δ"},
                                 {"epsilon", "ϵ"},
                                 {"varepsilon", "ε"},
                                 {"zeta", "ζ"},
                                 {"eta", "η"},
                                 {"theta", "θ"},
                                 {"vartheta", "ϑ"},
                                 {"iota", "ι"},
                                 {"kappa", "κ"},
                                 {"lambda", "λ"},
                                 {"mu", "μ"},
                                 {"nu", "ν"},
                                 {"xi", "ξ"},
                                 {"omicron", "ο"},
                                 {"pi", "π"},
                                 {"varpi", "ϖ"},
                                 {"rho", "ρ"},
                                 {"varrho", "ϱ"},
                                 {"sigma", "σ"},
                                 {"varsigma", "ς"},
                                 {"tau", "τ"},
                                 {"upsilon", "υ"},
                                 {"phi", "ϕ"},
                                 {"varphi", "φ"},
                                 {"chi", "χ"},
                                 {"psi", "ψ"},
                                 {"omega", "ω"},
                                 {"Gamma", "Γ"},
                                 {"Delta", "Δ"},
                                 {"Theta", "Θ"},
                                 {"Lambda", "Λ"},
                                 {"Xi", "Ξ"},
                                 {"Pi", "Π"},
                                 {"Sigma", "Σ"},
                                 {"Upsilon", "Υ"},
                                 {"Phi", "Φ"},
                                 {"Psi", "Ψ"},
                                 {"Omega", "Ω"},
                                 {"sum", "∑"},
                                 {"prod", "∏"},
                                 {"coprod", "∐"},
                                 {"int", "∫"},
                                 {"iint", "∬"},
                                 {"iiint", "∭"},
                                 {"oint", "∮"},
                                 {"partial", "∂"},
                                 {"nabla", "∇"},
                                 {"infty", "∞"},
                                 {"pm", "±"},
                                 {"mp", "∓"},
                                 {"times", "×"},
                                 {"div", "÷"},
                                 {"cdot", "⋅"},
                                 {"ast", "∗"},
                                 {"circ", "∘"},
                                 {"star", "⋆"},
                                 {"le", "≤"},
                                 {"leq", "≤"},
                                 {"ge", "≥"},
                                 {"geq", "≥"},
                                 {"ne", "≠"},
                                 {"neq", "≠"},
                                 {"approx", "≈"},
                                 {"equiv", "≡"},
                                 {"sim", "∼"},
                                 {"simeq", "≃"},
                                 {"propto", "∝"},
                                 {"ll", "≪"},
                                 {"gg", "≫"},
                                 {"to", "→"},
                                 {"rightarrow", "→"},
                                 {"leftarrow", "←"},
                                 {"mapsto", "↦"},
                                 {"Rightarrow", "⇒"},
                                 {"Leftarrow", "⇐"},
                                 {"Leftrightarrow", "⇔"},
                                 {"implies", "⇒"},
                                 {"iff", "⇔"},
                                 {"in", "∈"},
                                 {"notin", "∉"},
                                 {"subset", "⊂"},
                                 {"subseteq", "⊆"},
                                 {"supset", "⊃"},
                                 {"supseteq", "⊇"},
                                 {"cup", "∪"},
                                 {"cap", "∩"},
                                 {"emptyset", "∅"},
                                 {"varnothing", "∅"},
                                 {"forall", "∀"},
                                 {"exists", "∃"},
                                 {"neg", "¬"},
                                 {"land", "∧"},
                                 {"lor", "∨"},
                                 {"wedge", "∧"},
                                 {"vee", "∨"},
                                 {"oplus", "⊕"},
                                 {"otimes", "⊗"},
                                 {"dots", "…"},
                                 {"ldots", "…"},
                                 {"cdots", "⋯"},
                                 {"vdots", "⋮"},
                                 {"ddots", "⋱"},
                                 {"angle", "∠"},
                                 {"perp", "⊥"},
                                 {"parallel", "∥"},
                                 {"langle", "⟨"},
                                 {"rangle", "⟩"},
                                 {"sin", "sin"},
                                 {"cos", "cos"},
                                 {"tan", "tan"},
                                 {"arcsin", "arcsin"},
                                 {"arccos", "arccos"},
                                 {"arctan", "arctan"},
                                 {"log", "log"},
                                 {"ln", "ln"},
                                 {"exp", "exp"},
                                 {"lim", "lim"},
                                 {"min", "min"},
                                 {"max", "max"},
                                 {"det", "det"},
                                 {"quad", "  "},
                                 {"qquad", "    "}};

static int letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int emit(Math *m, size_t from, const char *text)
{
    InlineView *v = m->out;
    size_t n = text ? strlen(text) : m->at - from;
    if (xie_grow((void **)&v->text, &m->capacity, v->len + n + 1, 1)) return 0;
    if (text || !v->count || v->slices[v->count - 1].replaced ||
        v->slices[v->count - 1].source + v->len - v->slices[v->count - 1].visible != from) {
        if (xie_grow((void **)&v->slices, &v->capacity, v->count + 1, sizeof(DisplaySlice)))
            return 0;
        v->slices[v->count++] = (DisplaySlice){v->len, from, text ? m->at - from : 0};
    }
    memcpy(v->text + v->len, text ? text : m->s + from, n);
    v->len += n;
    v->text[v->len] = 0;
    return 1;
}

static const char *script_char(char c, int upper)
{
    static const char *sup[] = {"⁰", "¹", "²", "³", "⁴", "⁵", "⁶", "⁷", "⁸", "⁹", "⁺",
                                "⁻", "⁼", "⁽", "⁾", "ⁿ", "ⁱ", "ˣ", "ʸ", "ᵃ", "ᵇ", "ᶜ",
                                "ᵏ", "ᵐ", "ᵗ", "ᵖ", "ʳ", "ˢ", "ᵘ", "ᵛ", "ʷ", "ᶻ"};
    static const char *sub[] = {"₀", "₁", "₂", "₃", "₄", "₅", "₆", "₇",  "₈",  "₉",  "₊",
                                "₋", "₌", "₍", "₎", "ₙ", "ᵢ", "ₓ", NULL, "ₐ",  NULL, NULL,
                                "ₖ", "ₘ", "ₜ", "ₚ", "ᵣ", "ₛ", "ᵤ", "ᵥ",  NULL, NULL};
    const char *keys = "0123456789+-=()nixyabckmtprsuvwz";
    const char *p = c ? strchr(keys, c) : NULL;
    return p ? (upper ? sup : sub)[p - keys] : NULL;
}

static int sequence(Math *m, int depth);

static int group(Math *m, int depth)
{
    if (m->at >= m->end || m->s[m->at] != '{') return 0;
    m->at++;
    size_t before = m->out->len;
    return sequence(m, depth + 1) && m->out->len > before && m->at < m->end && m->s[m->at++] == '}';
}

static int script(Math *m, size_t mark, int depth)
{
    if (m->at == m->end) return 0;
    int upper = m->s[mark] == '^';
    int braces = m->s[m->at] == '{';
    size_t start = m->at + braces, end = start;
    while (end < m->end && script_char(m->s[end], upper)) {
        end++;
        if (!braces) break;
    }
    if (end > start && (!braces || (end < m->end && m->s[end] == '}'))) {
        for (size_t i = start; i < end; i++) {
            m->at = i + 1 + (braces && i + 1 == end);
            if (!emit(m, i == start ? mark : i, script_char(m->s[i], upper))) return 0;
        }
        return 1;
    }
    if (braces) {
        if (!emit(m, mark, upper ? "^(" : "_(") || !group(m, depth)) return 0;
        return emit(m, m->at - 1, ")");
    }
    return emit(m, mark, NULL);
}

static const struct Alphabet {
    const char *name;
    unsigned letters, digits;
} alphabets[] = {{"mathbf", 0x1d400, 0x1d7ce},
                 {"boldsymbol", 0x1d400, 0x1d7ce},
                 {"bm", 0x1d400, 0x1d7ce},
                 {"mathit", 0x1d434, 0},
                 {"mathcal", 0x1d49c, 0},
                 {"mathfrak", 0x1d504, 0},
                 {"mathbb", 0x1d538, 0x1d7d8},
                 {"mathsf", 0x1d5a0, 0x1d7e2},
                 {"mathtt", 0x1d670, 0x1d7f6},
                 {"mathscr", 0x1d49c, 0},
                 {"mathrm", 0, 0},
                 {"text", 0, 0}};

/* Mathematical Alphanumeric Symbols occupy the supplementary plane. */
static int mathematical(Math *m, size_t from, unsigned cp)
{
    char glyph[] = {(char)(0xf0 | cp >> 18), (char)(0x80 | ((cp >> 12) & 63)),
                    (char)(0x80 | ((cp >> 6) & 63)), (char)(0x80 | (cp & 63)), 0};
    return emit(m, from, glyph);
}

static unsigned greek(const Math *m, const char *s, size_t n, size_t *bytes)
{
    if (!m->font || !n || (unsigned char)*s < 128) return 0;
    unsigned base = m->font->letters == 0x1d400   ? 0x1d6a8
                    : m->font->letters == 0x1d434 ? 0x1d6e2
                                                  : 0;
    if (!base) return 0;
    /* Unicode orders capital theta symbol before sigma, then nabla, the
       lowercase alphabet, partial differential and six variant forms. */
    static const char letters[] = "ΑΒΓΔΕΖΗΘΙΚΛΜΝΞΟΠΡϴΣΤΥΦΧΨΩ∇αβγδεζηθικλμνξοπρςστυφχψω∂ϵϑϰϕϱϖ";
    for (size_t i = 0; i < sizeof letters - 1; base++) {
        size_t len = (unsigned char)letters[i] < 224 ? 2 : 3;
        if (len <= n && !memcmp(letters + i, s, len)) {
            *bytes = len;
            return base;
        }
        i += len;
    }
    return 0;
}

/* The Unicode mathematical alphabets reserve holes for symbols already
   encoded in Letterlike Symbols. Map each operand separately for hit tests. */
static int styled_char(Math *m, size_t from, char c)
{
    const struct Alphabet *font = m->font;
    unsigned cp;
    if (!font || !font->letters) return emit(m, from, NULL);
    if (c >= 'A' && c <= 'Z')
        cp = font->letters + (c - 'A');
    else if (c >= 'a' && c <= 'z')
        cp = font->letters + 26 + (c - 'a');
    else if (c >= '0' && c <= '9' && font->digits)
        cp = font->digits + (c - '0');
    else {
        size_t bytes;
        cp = greek(m, m->s + from, m->end - from, &bytes);
        if (!cp) return emit(m, from, NULL);
        m->at = from + bytes;
    }
    switch (cp) {
    case 0x1d455:
        return emit(m, from, "ℎ");
    case 0x1d49d:
        return emit(m, from, "ℬ");
    case 0x1d4a0:
        return emit(m, from, "ℰ");
    case 0x1d4a1:
        return emit(m, from, "ℱ");
    case 0x1d4a3:
        return emit(m, from, "ℋ");
    case 0x1d4a4:
        return emit(m, from, "ℐ");
    case 0x1d4a7:
        return emit(m, from, "ℒ");
    case 0x1d4a8:
        return emit(m, from, "ℳ");
    case 0x1d4ad:
        return emit(m, from, "ℛ");
    case 0x1d4ba:
        return emit(m, from, "ℯ");
    case 0x1d4bc:
        return emit(m, from, "ℊ");
    case 0x1d4c4:
        return emit(m, from, "ℴ");
    case 0x1d506:
        return emit(m, from, "ℭ");
    case 0x1d50b:
        return emit(m, from, "ℌ");
    case 0x1d50c:
        return emit(m, from, "ℑ");
    case 0x1d515:
        return emit(m, from, "ℜ");
    case 0x1d51d:
        return emit(m, from, "ℨ");
    case 0x1d53a:
        return emit(m, from, "ℂ");
    case 0x1d53f:
        return emit(m, from, "ℍ");
    case 0x1d545:
        return emit(m, from, "ℕ");
    case 0x1d547:
        return emit(m, from, "ℙ");
    case 0x1d548:
        return emit(m, from, "ℚ");
    case 0x1d549:
        return emit(m, from, "ℝ");
    case 0x1d551:
        return emit(m, from, "ℤ");
    }
    return mathematical(m, from, cp);
}

static int command(Math *m, size_t from, int depth)
{
    if (m->at == m->end) return 0;
    if (!letter(m->s[m->at])) {
        char c = m->s[m->at++];
        if (strchr(",;: ", c)) return emit(m, from, " ");
        if (strchr("{}$%_#&|", c)) return emit(m, from + 1, NULL);
        return 0;
    }
    const char *name = m->s + m->at;
    while (m->at < m->end && letter(m->s[m->at])) m->at++;
    size_t len = m->at - from - 1;
    InlineView value = {0};
    int macro = math_macro_call(m->s, m->end, from, &m->at, &value);
    if (macro) {
        /* All generated symbols map to the invocation, including arguments. */
        int ok = macro > 0 && emit(m, from, value.text);
        inline_free(&value);
        return ok;
    }
    for (size_t i = 0; i < sizeof symbols / sizeof *symbols; i++) {
        if (strlen(symbols[i].name) == len && !memcmp(name, symbols[i].name, len)) {
            const char *symbol = symbols[i].value;
            size_t bytes;
            unsigned cp = greek(m, symbol, strlen(symbol), &bytes);
            return cp ? mathematical(m, from, cp) : emit(m, from, symbol);
        }
    }
    if ((len == 4 && !memcmp(name, "frac", 4)) ||
        (len == 5 && (*name == 'd' || *name == 't') && !memcmp(name + 1, "frac", 4))) {
        if (!emit(m, from, "(") || !group(m, depth)) return 0;
        if (!emit(m, m->at - 1, ")/(") || !group(m, depth)) return 0;
        return emit(m, m->at - 1, ")");
    }
    if (len == 3 &&
        (!memcmp(name, "vec", 3) || !memcmp(name, "hat", 3) || !memcmp(name, "bar", 3))) {
        const char *accent = *name == 'v' ? "⃗" : *name == 'h' ? "̂" : "̄";
        while (m->at < m->end && m->s[m->at] == ' ') m->at++;
        if (m->at == m->end) return 0;
        /* Only attach a combining accent to one base character. A wider
           operand needs a spanning accent and remains in source form. */
        size_t start = m->out->len, slices = m->out->count;
        if (m->s[m->at] == '{') {
            if (!group(m, depth)) return 0;
        } else {
            if (!letter(m->s[m->at])) return 0;
            size_t at = m->at++;
            if (!styled_char(m, at, m->s[at])) return 0;
        }
        size_t bytes = m->out->len - start;
        if (!bytes || bytes > 4) return 0;
        for (size_t i = 1; i < bytes; i++)
            if (((unsigned char)m->out->text[start + i] & 0xc0) != 0x80) return 0;
        char glyph[8];
        memcpy(glyph, m->out->text + start, bytes);
        strcpy(glyph + bytes, accent);
        m->out->len = start;
        m->out->count = slices;
        return emit(m, from, glyph);
    }
    if (len == 4 && !memcmp(name, "sqrt", 4)) {
        if (!emit(m, from, "√(") || !group(m, depth)) return 0;
        return emit(m, m->at - 1, ")");
    }
    if ((len == 4 && !memcmp(name, "left", 4)) || (len == 5 && !memcmp(name, "right", 5)))
        return m->at < m->end && strchr("()[]|\\", m->s[m->at]);
    for (size_t i = 0; i < sizeof alphabets / sizeof *alphabets; i++) {
        const struct Alphabet *font = &alphabets[i];
        if (strlen(font->name) != len || memcmp(name, font->name, len)) continue;
        while (m->at < m->end && m->s[m->at] == ' ') m->at++;
        if (m->at == m->end) return 0;
        const struct Alphabet *saved = m->font;
        m->font = font;
        int ok;
        char c = m->s[m->at];
        if (c == '{')
            ok = group(m, depth);
        else if (font->letters && (letter(c) || (c >= '0' && c <= '9'))) {
            size_t at = m->at++;
            ok = styled_char(m, at, c);
        } else
            ok = 0;
        m->font = saved;
        return ok;
    }
    return 0;
}

static int sequence(Math *m, int depth)
{
    /* Bound recursion on untrusted input; longer expressions stay editable. */
    if (depth > 32) return 0;
    while (m->at < m->end) {
        size_t from = m->at;
        char c = m->s[m->at];
        if (c == '}') return depth > 0;
        if (c == '{') {
            if (!group(m, depth)) return 0;
            continue;
        }
        m->at++;
        if (c == '\\') {
            if (!command(m, from, depth)) return 0;
        } else if (c == '^' || c == '_') {
            if (from == 0 || m->s[from - 1] == '{' || m->s[from - 1] == '$' ||
                !script(m, from, depth))
                return 0;
        } else if (c == '$' || c == '&' || c == '%' || !styled_char(m, from, c))
            return 0;
    }
    return depth == 0;
}

int math_convert(const char *src, size_t start, size_t end, InlineView *out)
{
    Math m = {.s = src, .at = start, .end = end, .out = out};
    if (sequence(&m, 0) && out->len) return 1;
    inline_free(out);
    return 0;
}

size_t math_text(const char *src, size_t length, InlineView *out)
{
    if (length < 3 || *src != '$') return 0;
    size_t delim = src[1] == '$' ? 2 : 1;
    if (delim == 1 && (src[1] == ' ' || src[1] == '\t')) return 0;
    for (size_t i = delim; i < length; i++) {
        if (src[i] == '\\') {
            i++;
            continue;
        }
        if (src[i] != '$') continue;
        if (i == delim || (delim == 2 && (i + 1 == length || src[i + 1] != '$'))) return 0;
        if (delim == 1 &&
            (src[i - 1] == ' ' || src[i - 1] == '\t' || (i + 1 < length && src[i + 1] == '$')))
            return 0;
        if (!math_convert(src, delim, i, out) && delim == 1 && i >= 16)
            math_grid_inline(src, i + 1, out);
        return i + delim;
    }
    return 0;
}

static int delimiter(const ViewLine *l, const char *src)
{
    size_t a = l->start, b = l->end;
    while (a < b && (src[a] == ' ' || src[a] == '\t')) a++;
    while (a < b && (src[b - 1] == ' ' || src[b - 1] == '\t')) b--;
    return b - a == 2 && src[a] == '$' && src[a + 1] == '$';
}

static void raw_line(ViewLine *l, const char *src)
{
    inline_free(&l->rich);
    l->data = src + l->start;
    l->base = l->start;
    l->length = l->end - l->start;
    l->kind = XIE_BLOCK_PARAGRAPH;
    l->marker = MARK_NONE;
    l->ordinal = l->list_depth = 0;
    l->level = 0;
}

static int mark_line(ViewLine *l, unsigned style)
{
    l->rich.runs = malloc(sizeof *l->rich.runs);
    if (!l->rich.runs) return 0;
    l->rich.runs[0] = (xie_display_run){0, l->length, style};
    l->rich.nruns = 1;
    return 1;
}

/* Keep a row for each delimiter so vertical motion can still reach both
   ends of the source block. Never consume a fenced example or a table. */
int math_blocks(View *v, const char *src)
{
    if (v->mode == VIEW_SOURCE) return 1;
    for (size_t i = 0; i < v->count; i++) {
        ViewLine *first = &v->lines[i];
        if (first->hidden || first->marker == MARK_OPEN || first->marker == MARK_CLOSED) continue;
        if (first->kind == XIE_BLOCK_CODE || first->kind == XIE_BLOCK_TABLE) continue;
        size_t start = first->start;
        while (start < first->end && (src[start] == ' ' || src[start] == '\t')) start++;
        if (first->end - start < 2 || memcmp(src + start, "$$", 2)) continue;
        size_t j = i;
        int grid = 0, closed = 0;
        for (; j < v->count; j++) {
            ViewLine *line = &v->lines[j];
            if (line->hidden || line->marker == MARK_OPEN || line->marker == MARK_CLOSED ||
                line->kind == XIE_BLOCK_CODE || line->kind == XIE_BLOCK_TABLE)
                break;
            size_t a = j == i ? start + 2 : line->start, b = line->end;
            while (b > a && (src[b - 1] == ' ' || src[b - 1] == '\t')) b--;
            for (size_t k = a; k + 7 <= b; k++)
                if (!memcmp(src + k, "\\begin{", 7)) {
                    grid = 1;
                    break;
                }
            if (b - a >= 2 && !memcmp(src + b - 2, "$$", 2)) {
                closed = 1;
                break;
            }
            if (i == j && !grid && !delimiter(first, src)) break;
        }
        if (!closed || (!grid && (i == j || !delimiter(&v->lines[j], src)))) continue;
        size_t lo = v->anchor < v->caret ? v->anchor : v->caret;
        size_t hi = v->anchor > v->caret ? v->anchor : v->caret;
        int expanded = v->mode == VIEW_HYBRID && lo <= v->lines[j].end &&
                       (hi > first->start || v->caret == first->start);
        int valid = j > i + 1;
        for (size_t k = i; k <= j; k++) {
            ViewLine *l = &v->lines[k];
            l->range_start = first->start;
            l->range_end = v->lines[j].end;
            l->expanded = expanded;
            raw_line(l, src);
            if (expanded || !valid || grid) continue;
            if (k == i || k == j) {
                l->length = 0;
                continue;
            }
            if (!math_convert(l->data, 0, l->length, &l->rich)) {
                valid = 0;
                continue;
            }
            l->data = l->rich.text;
            l->length = l->rich.len;
            if (!mark_line(l, XIE_RUN_MATH)) return 0;
        }
        if (grid && !expanded) valid = math_grid(first, j - i + 1, src);
        if (!valid && !expanded) {
            for (size_t k = i; k <= j; k++) {
                raw_line(&v->lines[k], src);
                if (!mark_line(&v->lines[k], XIE_RUN_MATH_ERROR)) return 0;
            }
        }
        i = j;
    }
    return 1;
}
