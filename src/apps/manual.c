/* manual.c — Toca Manual: documentação offline do TipOS, do Toca e da Pincel.
 *
 * O texto vem de docs/manual/(arquivos .md) e docs/PINCEL.md, embutido no build
 * (tools/gerar_manual.py). Este app formata um Markdown simples: títulos,
 * listas, blocos de código e tabelas; e busca em todos os tópicos.
 */
#include "../toca.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern const char *const manual_topicos[][2];
extern const int manual_n;

typedef struct {
    int topico, sel, rol, lrol;
    char busca[64];
    int vis[64], nvis;
} Man;

static Interno *M_in;
static Man *M;

/* tira marcações inline (** e `) e troca tabelas por colunas com " · " */
static void limpa(const char *src, char *dst, int max)
{
    int k = 0;
    const char *s = src;
    int tabela = s[0] == '|';
    if (tabela) {
        /* linha separadora de tabela: some */
        int so_sep = 1;
        for (const char *p = s; *p; p++) if (*p != '|' && *p != '-' && *p != ':' && *p != ' ') so_sep = 0;
        if (so_sep) { dst[0] = 0; return; }
    }
    for (; *s && k < max - 4; s++) {
        if (s[0] == '*' && s[1] == '*') { s++; continue; }
        if (*s == '`') continue;
        if (tabela && *s == '|') {
            if (s == src || !s[1]) continue;
            dst[k++] = ' '; dst[k++] = (char)0xc2; dst[k++] = (char)0xb7; dst[k++] = ' ';
            continue;
        }
        dst[k++] = *s;
    }
    dst[k] = 0;
}

/* desenha um parágrafo com quebra de linha pela largura; devolve o novo y */
static int paragrafo(Sup *s, const Fonte *f, int x, int y, int w, const char *txt, uint32_t cor, const char *marca, int desenha)
{
    char linha[512] = "", palavra[256];
    const char *p = txt;
    int alt = pc_altura(f) + 3;
    while (*p) {
        int n = 0;
        while (*p == ' ') p++;
        while (*p && *p != ' ' && n < 255) palavra[n++] = *p++;
        palavra[n] = 0;
        if (!n) break;
        char tent[600];
        snprintf(tent, sizeof tent, "%s%s%s", linha, linha[0] ? " " : "", palavra);
        if (linha[0] && pc_largura(f, tent) > w) {
            if (desenha) {
                if (marca && strcasestr(linha, marca)) pc_retangulo(s, x - 2, y - alt + 4, pc_largura(f, linha) + 4, alt, 0xfffff1a0u);
                pc_texto(s, f, x, y, linha, cor);
            }
            y += alt;
            snprintf(linha, sizeof linha, "%s", palavra);
        } else snprintf(linha, sizeof linha, "%s", tent);
    }
    if (linha[0]) {
        if (desenha) {
            if (marca && strcasestr(linha, marca)) pc_retangulo(s, x - 2, y - alt + 4, pc_largura(f, linha) + 4, alt, 0xfffff1a0u);
            pc_texto(s, f, x, y, linha, cor);
        }
        y += alt;
    }
    return y;
}

/* formata o tópico; com desenha=0 só mede a altura */
static int formata(Sup *s, int x0, int y0, int w, const char *txt, const char *marca, int desenha)
{
    int y = y0, codigo = 0;
    const char *p = txt;
    char l[600], c[600];
    while (*p) {
        int n = 0;
        while (*p && *p != '\n' && n < 599) l[n++] = *p++;
        l[n] = 0;
        if (*p == '\n') p++;
        if (!strncmp(l, "```", 3)) { codigo = !codigo; y += 4; continue; }
        if (codigo) {
            if (desenha) { pc_retangulo(s, x0, y - 13, w, 17, 0xffe9edf2u); pc_texto(s, &fonte_pequena, x0 + 8, y, l, 0xff2a5a30u); }
            y += 17;
            continue;
        }
        if (!l[0]) { y += 8; continue; }
        if (!strncmp(l, "# ", 2)) {
            limpa(l + 2, c, sizeof c);
            y += 10;
            if (desenha) pc_texto(s, &fonte_titulo, x0, y, c, 0xff1d2533u);
            y += 14;
            continue;
        }
        if (!strncmp(l, "## ", 3)) {
            limpa(l + 3, c, sizeof c);
            y += 14;
            if (desenha) { pc_texto(s, &fonte_ui_negrito, x0, y, c, destaques[T.cfg.destaque].escuro); pc_linha_h(s, x0, y + 5, w, 0xffd5dbe3u); }
            y += 22;
            continue;
        }
        if (!strncmp(l, "- ", 2) || (l[0] >= '1' && l[0] <= '9' && l[1] == '.')) {
            limpa(l + 2, c, sizeof c);
            if (desenha) pc_circulo(s, x0 + 8, y - 4, 2.5f, destaques[T.cfg.destaque].c2);
            y = paragrafo(s, &fonte_ui, x0 + 20, y, w - 24, c, ui_cor_texto(), marca, desenha);
            continue;
        }
        limpa(l, c, sizeof c);
        if (!c[0]) continue;
        y = paragrafo(s, l[0] == '|' ? &fonte_pequena : &fonte_ui, x0, y, w, c, ui_cor_texto(), marca, desenha);
    }
    return y;
}

static void filtra(void)
{
    M->nvis = 0;
    for (int i = 0; i < manual_n && i < 64; i++)
        if (!M->busca[0] || strcasestr(manual_topicos[i][1], M->busca)) M->vis[M->nvis++] = i;
}

static void item(Ui *ui, int i, int x, int y, int w, int h, int sel, void *d)
{
    (void)d;
    pc_icone(ui->s, &ic_manual_16, x + 6, y + (h - 16) / 2, 255);
    pc_texto_corte(ui->s, &fonte_ui, x + 28, y + h / 2 + 5, manual_topicos[M->vis[i]][0], sel ? 0xffffffffu : ui_cor_texto(), w - 34);
}

static void quadro(Interno *in, Ui *ui)
{
    (void)in;
    Sup *s = ui->s;
    int W = s->w, H = s->h;
    ui_fundo(ui);
    pc_texto(s, &fonte_pequena, 10, 22, "Buscar:", ui_cor_suave());
    if (ui_campo(ui, 58, 6, 168, M->busca, sizeof M->busca) == 2) { filtra(); M->sel = M->nvis ? 0 : -1; M->rol = 0; }
    int antes = M->sel;
    ui_lista(ui, 8, 42, 218, H - 50, M->nvis, 28, &M->sel, &M->lrol, item, NULL);
    if (M->sel != antes) M->rol = 0;
    if (M->sel >= 0 && M->sel < M->nvis) M->topico = M->vis[M->sel];
    /* conteúdo */
    int cx = 236, cw = W - cx - 22;
    pc_retangulo(s, cx - 4, 6, W - cx - 2, H - 12, 0xffffffffu);
    pc_contorno_arred(s, cx - 4, 6, W - cx - 2, H - 12, 3, ui_cor_borda());
    if (!M->nvis) { pc_texto(s, &fonte_ui, cx + 10, 40, "Nada encontrado para essa busca.", ui_cor_suave()); return; }
    const char *txt = manual_topicos[M->topico][1];
    int total = formata(s, cx + 10, 0, cw - 20, txt, NULL, 0) + 30;
    int vis = H - 14;
    if (!ui->bloqueado && ui->roda && ui_dentro(ui, cx, 6, cw, H - 12)) M->rol += ui->roda * 48;
    if (!ui->bloqueado && !ui->foco_texto) {
        if (ui->ks == UI_TECLA_PGDN || ui->ks == ' ') M->rol += vis - 40;
        if (ui->ks == UI_TECLA_PGUP) M->rol -= vis - 40;
    }
    if (M->rol > total - vis) M->rol = total - vis;
    if (M->rol < 0) M->rol = 0;
    pc_recorte(s, cx - 3, 7, W - cx - 18, H - 14);
    formata(s, cx + 10, 20 - M->rol, cw - 20, txt, M->busca[0] ? M->busca : NULL, 1);
    pc_sem_recorte(s);
    int pos = M->rol;
    if (ui_rolagem(ui, W - 20, 7, H - 14, total, vis, &pos)) M->rol = pos;
}

static void fechando(Interno *in) { (void)in; free(M); M = NULL; M_in = NULL; }

void manual_abre(void)
{
    if (M_in && interno_cliente(M_in)) { wm_restaura(interno_cliente(M_in)); return; }
    Interno *in = interno_novo(app_por_id("manual"), 760, 500);
    if (!in) return;
    M = calloc(1, sizeof *M);
    if (!M) return;
    M_in = in;
    in->estado = M;
    in->quadro = quadro;
    in->fechando = fechando;
    filtra();
    M->sel = 0;
    interno_mostra(in);
}
