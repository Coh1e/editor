#include "core/syntax.h"
#include "repository.h"
#include <stdlib.h>

typedef struct {
    const SyntaxLanguage *(*language)(const char *, size_t);
    unsigned char *(*parse)(const SyntaxLanguage *, const char *, size_t);
    void (*release)(void *);
    Repository *(*read)(const char *);
    Repository *(*probe)(const char *);
    int (*prune)(const Repository *, const char *, int);
    NoteState (*state)(const Repository *, const char *);
    NoteState (*folder)(const Repository *, const char *);
    void (*close)(Repository *);
} ProjectApi;

#ifdef XIE_PROJECT_MODULE
__declspec(dllexport) const void *xie_project_api_v1(void)
{
    static const ProjectApi api = {syntax_language,  syntax_parse,      free,
                                   repository_read,  repository_probe,  repository_prune,
                                   repository_state, repository_folder, repository_free};
    return &api;
}
#else
#include "module_win.h"

static const ProjectApi *project_api(void)
{
    static AppModule module = {INIT_ONCE_STATIC_INIT, L"xie-project-1.dll", "xie_project_api_v1",
                               NULL};
    return module_api(&module);
}

const SyntaxLanguage *syntax_language(const char *info, size_t n)
{
    const ProjectApi *p = project_api();
    return p ? p->language(info, n) : NULL;
}

unsigned char *syntax_parse(const SyntaxLanguage *language, const char *text, size_t n)
{
    const ProjectApi *p = project_api();
    unsigned char *roles = p ? p->parse(language, text, n) : NULL;
    if (!roles) return NULL;
    /* The caller owns the result, even with separate C runtime heaps. */
    unsigned char *copy = malloc(n);
    if (copy) memcpy(copy, roles, n);
    p->release(roles);
    return copy;
}

Repository *repository_read(const char *root)
{
    const ProjectApi *p = project_api();
    return p ? p->read(root) : NULL;
}

Repository *repository_probe(const char *root)
{
    const ProjectApi *p = project_api();
    return p ? p->probe(root) : NULL;
}

int repository_prune(const Repository *r, const char *path, int directory)
{
    return r ? project_api()->prune(r, path, directory) : 0;
}

NoteState repository_state(const Repository *r, const char *path)
{
    return r ? project_api()->state(r, path) : NOTE_CLEAN;
}

NoteState repository_folder(const Repository *r, const char *path)
{
    return r ? project_api()->folder(r, path) : NOTE_CLEAN;
}

void repository_free(Repository *r)
{
    if (r) project_api()->close(r);
}
#endif
