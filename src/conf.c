/* conf.c — preferências do Toca (arquivo texto "chave = valor").
 *
 * O OvsbK ainda não tem driver de disco: só o /tmp aceita escrita, então
 * as preferências valem até o próximo boot (ver docs/LIMITACOES.md).
 */
#include "toca.h"

#include <stdlib.h>
#include <string.h>

const Destaque destaques[] = {
    { "Azul Toca",   0xff5aa7f0u, 0xff2b74d6u, 0xff1d4f96u },
    { "Cenoura",     0xffffb65cu, 0xffee7d1cu, 0xffa9520cu },
    { "Menta",       0xff6fdcaau, 0xff24a873u, 0xff17704cu },
    { "Lavanda",     0xffb999ffu, 0xff7a52e0u, 0xff51339cu },
    { "Grafite",     0xff8d99abu, 0xff56627au, 0xff353d4du },
};
const int n_destaques = sizeof destaques / sizeof destaques[0];
const char *nomes_papel[] = { "Aurora", "Entardecer na Toca", "Grade de código" };
const int n_papeis = 3;

void conf_padrao(Config *c)
{
    c->destaque = 0;
    c->papel = 0;
    c->n_areas = 4;
    c->segundos = 0;
    c->notificacoes = 1;
    c->terminal_inicio = 1;
    c->transparencia = 1;
}

static int limita(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }

int conf_linha(Config *c, const char *linha)
{
    char chave[32]; int v;
    while (*linha == ' ' || *linha == '\t') linha++;
    if (*linha == '#' || *linha == '\n' || !*linha) return 0;
    const char *eq = strchr(linha, '=');
    if (!eq) return -1;
    int n = (int)(eq - linha);
    while (n > 0 && (linha[n - 1] == ' ' || linha[n - 1] == '\t')) n--;
    if (n <= 0 || n >= (int)sizeof chave) return -1;
    memcpy(chave, linha, n); chave[n] = 0;
    v = atoi(eq + 1);
    if (!strcmp(chave, "destaque")) c->destaque = limita(v, 0, n_destaques - 1);
    else if (!strcmp(chave, "papel")) c->papel = limita(v, 0, n_papeis - 1);
    else if (!strcmp(chave, "areas")) c->n_areas = limita(v, 1, MAX_AREAS);
    else if (!strcmp(chave, "segundos")) c->segundos = !!v;
    else if (!strcmp(chave, "notificacoes")) c->notificacoes = !!v;
    else if (!strcmp(chave, "terminal_inicio")) c->terminal_inicio = !!v;
    else if (!strcmp(chave, "transparencia")) c->transparencia = !!v;
    else return -1;
    return 1;
}

int conf_le(Config *c, const char *caminho)
{
    FILE *f = fopen(caminho, "r");
    if (!f) return -1;
    char l[128]; int n = 0;
    while (fgets(l, sizeof l, f)) if (conf_linha(c, l) > 0) n++;
    fclose(f);
    return n;
}

int conf_grava(const Config *c, const char *caminho)
{
    FILE *f = fopen(caminho, "w");
    if (!f) return -1;
    fprintf(f, "# Preferências do Toca Desktop\n"
               "destaque = %d\npapel = %d\nareas = %d\nsegundos = %d\n"
               "notificacoes = %d\nterminal_inicio = %d\ntransparencia = %d\n",
            c->destaque, c->papel, c->n_areas, c->segundos, c->notificacoes,
            c->terminal_inicio, c->transparencia);
    fclose(f);
    return 0;
}

uint32_t cor_destaque(int claro)
{
    const Destaque *d = &destaques[T.cfg.destaque];
    return claro ? d->c1 : d->c2;
}
