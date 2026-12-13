/* assoc.c — associação de extensões de arquivo aos apps do Toca.
 *
 * Para associar uma extensão nova, acrescente uma linha na tabela.
 * Pastas abrem no Toca Arquivos; o que não tiver associação abre no
 * Toca Hex (todo arquivo é bytes).
 */
#include "toca.h"
#include "fs.h"

#include <string.h>
#include <strings.h>

static const struct { const char *ext, *app; } tabela[] = {
    { "txt", "notas" }, { "md", "notas" }, { "c", "notas" }, { "h", "notas" }, { "rs", "notas" },
    { "py", "notas" }, { "sh", "notas" }, { "conf", "notas" }, { "cfg", "notas" }, { "ini", "notas" },
    { "log", "notas" }, { "json", "notas" }, { "xml", "notas" }, { "html", "notas" }, { "csv", "notas" },
    { "mk", "notas" },
    { "png", "imagens" }, { "ppm", "imagens" }, { "pgm", "imagens" }, { "pbm", "imagens" }, { "bmp", "imagens" },
    { "tar", "archive" }, { "gz", "archive" }, { "tgz", "archive" },
};

const App *assoc_app(const char *caminho)
{
    if (fs_eh_dir(caminho)) return app_por_id("arquivos");
    const char *x = fs_ext(caminho);
    for (unsigned i = 0; i < sizeof tabela / sizeof *tabela; i++)
        if (!strcasecmp(x, tabela[i].ext)) return app_por_id(tabela[i].app);
    /* sem extensão: arquivos de configuração conhecidos são texto */
    const char *n = fs_nome(caminho);
    if (!*x && (!strcmp(n, "init") || !strcmp(n, "config") || !strcmp(n, "Makefile") || !strcmp(n, "README")))
        return app_por_id("notas");
    return app_por_id("hex");
}

int assoc_abre(const char *caminho)
{
    const App *a = assoc_app(caminho);
    if (!a || !a->abre_arquivo) return -1;
    a->abre_arquivo(caminho);
    return 0;
}
