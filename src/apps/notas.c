/* notas.c — Toca Notas: pequenas anotações e editor de texto simples.
 *
 * As notas ficam em /tmp/notas/ (o /tmp é o único lugar gravável do
 * TipOS e some no próximo boot — o app avisa). Abre também arquivos de
 * texto de qualquer pasta; fora do /tmp eles abrem só para leitura e
 * "Salvar como" grava uma cópia no /tmp. Notas podem ser fixadas na área
 * de trabalho como papeizinhos.
 */
#include "../toca.h"
#include "../fs.h"

#include <stdlib.h>
#include <string.h>

#define PASTA "/tmp/notas"
#define MAXTXT 65536
#define MAX_FIXADAS 4

typedef struct {
    char caminho[256];          /* arquivo aberto ("" = nota nova) */
    char *txt;
    int rol;
    int mudou;
    Entrada *lista;
    int n, sel, lrol;
} Notas;

static Interno *N_in;
static Notas *N;

/* ------------------------------------------------------------ fixadas */
typedef struct { Tela t; char caminho[256]; int ativa; } Fixada;
static Fixada fix[MAX_FIXADAS];

static void fixada_desenha(Fixada *f)
{
    Sup *s = f->t.s;
    sup_limpa(s, 0);
    pc_sombra(s, 4, 4, s->w - 10, s->h - 10, 6, 2, 90);
    pc_arredondado(s, 3, 3, s->w - 8, s->h - 8, 3, 0xfffff1a0u, 0xfffbd864u);
    pc_retangulo(s, s->w / 2 - 18, 0, 36, 10, 0xffe86060u);
    char *txt; long n;
    pc_texto_corte(s, &fonte_ui_negrito, 12, 26, fs_nome(f->caminho), 0xff5a4810u, s->w - 24);
    if (fs_le(f->caminho, &txt, &n, 2048) == 0) {
        int y = 46;
        for (char *l = strtok(txt, "\n"); l && y < s->h - 12; l = strtok(NULL, "\n"), y += 16)
            pc_texto_corte(s, &fonte_pequena, 12, y, l, 0xff4a3a10u, s->w - 24);
        free(txt);
    } else {
        pc_texto(s, &fonte_pequena, 12, 46, "(a nota não existe mais)", 0xff8a6a20u);
    }
    tela_suja_tudo(&f->t);
    tela_envia(&f->t);
}

static void fixa(const char *caminho)
{
    for (int i = 0; i < MAX_FIXADAS; i++)
        if (fix[i].ativa && !strcmp(fix[i].caminho, caminho)) { fixada_desenha(&fix[i]); return; }
    for (int i = 0; i < MAX_FIXADAS; i++) {
        if (fix[i].ativa) continue;
        Fixada *f = &fix[i];
        memset(f, 0, sizeof *f);
        snprintf(f->caminho, sizeof f->caminho, "%s", caminho);
        int w = 200, h = 150, x = T.W - 230 - i * 24, y = 40 + i * 170;
        f->t.fundo = 0xff101a33u;
        if (tela_cria(&f->t, T.x.raiz, x, y, w, h, 1, 1, XM_EXPOSE | XM_BOTAO) < 0) return;
        f->ativa = 1;
        fixada_desenha(f);
        xp_mapeia(&T.x, f->t.win);
        uint32_t abaixo = 1; /* Below: fica sobre o papel de parede, sob as janelas */
        xp_configura(&T.x, f->t.win, XC_PILHA, &abaixo);
        LOG("notas: fixou %s na área de trabalho\n", caminho);
        return;
    }
    notif_envia("Notas", "Dá para fixar até 4 notas na área de trabalho.", &ic_notas_32);
}

static void desafixa(const char *caminho)
{
    for (int i = 0; i < MAX_FIXADAS; i++)
        if (fix[i].ativa && !strcmp(fix[i].caminho, caminho)) { tela_destroi(&fix[i].t); fix[i].ativa = 0; }
}

static int fixada(const char *caminho)
{
    for (int i = 0; i < MAX_FIXADAS; i++) if (fix[i].ativa && !strcmp(fix[i].caminho, caminho)) return 1;
    return 0;
}

void notas_abre_arquivo(const char *p);

int notas_evento(XEvento *e)
{
    for (int i = 0; i < MAX_FIXADAS; i++) {
        Fixada *f = &fix[i];
        if (!f->ativa || e->janela != f->t.win) continue;
        if (e->tipo == XE_EXPOSE) tela_expose(&f->t, e->x, e->y, e->w, e->h);
        else if (e->tipo == XE_BOTAO && e->det == 1) { char c[256]; snprintf(c, sizeof c, "%s", f->caminho); notas_abre_arquivo(c); }
        else if (e->tipo == XE_BOTAO && e->det == 3) desafixa(f->caminho);
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------ arquivo */
static void le_lista(void)
{
    free(N->lista); N->lista = NULL;
    if (!fs_eh_dir(PASTA)) fs_mkdir(PASTA);
    int n = fs_lista(PASTA, &N->lista);
    N->n = n < 0 ? 0 : n;
    N->sel = -1;
    for (int i = 0; i < N->n; i++) {
        char p[512]; fs_junta(p, sizeof p, PASTA, N->lista[i].nome);
        if (!strcmp(p, N->caminho)) N->sel = i;
    }
}

static void titulo(void)
{
    char t[320];
    snprintf(t, sizeof t, "%s%s — Notas", N->mudou ? "*" : "", N->caminho[0] ? fs_nome(N->caminho) : "Nota nova");
    interno_titulo(N_in, t);
}

static int salva_em(const char *destino)
{
    char p[256];
    snprintf(p, sizeof p, "%s", destino);   /* destino pode ser o próprio N->caminho */
    int r = fs_grava(p, N->txt, (long)strlen(N->txt));
    if (r < 0) {
        char m[300]; snprintf(m, sizeof m, "Não consegui salvar em %s.\n%s", p, fs_erro(r));
        dlg_mensagem(N_in, "Salvar", m);
        return r;
    }
    snprintf(N->caminho, sizeof N->caminho, "%s", p);
    N->mudou = 0;
    LOG("notas: salvou %s (%zu bytes)\n", p, strlen(N->txt));
    if (fixada(p)) fixa(p);
    le_lista();
    titulo();
    return 0;
}

static void resp_salvar_como(Interno *in, int ok, const char *p)
{
    (void)in;
    if (ok && p[0]) salva_em(p);
}

static void salvar(void)
{
    if (N->caminho[0] && fs_gravavel(N->caminho)) { salva_em(N->caminho); return; }
    char nome[96];
    snprintf(nome, sizeof nome, "%s", N->caminho[0] ? fs_nome(N->caminho) : "nota.txt");
    dlg_arquivo(N_in, 1, PASTA, nome, NULL, resp_salvar_como);
}

static void carrega(const char *p)
{
    char *b; long n;
    int r = fs_le(p, &b, &n, MAXTXT - 1);
    if (r < 0) {
        char m[300]; snprintf(m, sizeof m, "Não consegui abrir %s.\n%s", p, fs_erro(r));
        dlg_mensagem(N_in, "Abrir", m);
        return;
    }
    memset(N->txt, 0, MAXTXT);
    /* texto de verdade: troca bytes nulos e controles por espaço */
    for (long i = 0; i < n; i++) N->txt[i] = (b[i] == '\t') ? ' ' : ((unsigned char)b[i] < 0x20 && b[i] != '\n') ? ' ' : b[i];
    free(b);
    snprintf(N->caminho, sizeof N->caminho, "%s", p);
    N->mudou = 0; N->rol = 0;
    if (N_in->ui) N_in->ui->cursor = 0;
    le_lista();
    titulo();
}

static void nova(void)
{
    memset(N->txt, 0, MAXTXT);
    N->caminho[0] = 0;
    N->mudou = 0; N->rol = 0;
    N->sel = -1;
    titulo();
}

static void resp_excluir(Interno *in, int ok, const char *t)
{
    (void)in; (void)t;
    if (!ok) return;
    desafixa(N->caminho);
    int r = fs_apaga(N->caminho);
    if (r < 0) dlg_mensagem(N_in, "Excluir", fs_erro(r));
    nova();
    le_lista();
}

static void item(Ui *ui, int i, int x, int y, int w, int h, int sel, void *d)
{
    (void)d;
    char p[512]; fs_junta(p, sizeof p, PASTA, N->lista[i].nome);
    pc_icone(ui->s, &ic_notas_16, x + 6, y + (h - 16) / 2, 255);
    pc_texto_corte(ui->s, &fonte_ui, x + 28, y + h / 2 + 5, N->lista[i].nome, sel ? 0xffffffffu : ui_cor_texto(),
                   w - (fixada(p) ? 60 : 34));
    if (fixada(p)) pc_texto(ui->s, &fonte_pequena, x + w - 34, y + h / 2 + 4, "fixa", sel ? 0xffffffffu : ui_cor_suave());
}

static void quadro(Interno *in, Ui *ui)
{
    (void)in;
    Sup *s = ui->s;
    int W = s->w, H = s->h;
    ui_fundo(ui);
    pc_degrade(s, 0, 0, W, 40, 0xfffbfcfdu, 0xffe6ebf1u);
    pc_linha_h(s, 0, 40, W, 0xffd0d6de);
    int x = 6;
    if (ui_botao(ui, x, 5, 64, 30, "Nova", &ic_notas_16)) nova();
    x += 70;
    if (ui_botao(ui, x, 5, 70, 30, "Salvar", NULL)) salvar();
    x += 76;
    if (ui_botao(ui, x, 5, 104, 30, "Salvar como…", NULL)) {
        char nome[96]; snprintf(nome, sizeof nome, "%s", N->caminho[0] ? fs_nome(N->caminho) : "nota.txt");
        dlg_arquivo(N_in, 1, PASTA, nome, NULL, resp_salvar_como);
    }
    x += 110;
    if (ui_botao(ui, x, 5, 70, 30, "Excluir", NULL) && N->caminho[0]) {
        if (!fs_gravavel(N->caminho)) dlg_mensagem(N_in, "Excluir", fs_erro(-30));
        else {
            char m[300]; snprintf(m, sizeof m, "Excluir a nota \"%s\"?\nIsso não pode ser desfeito.", fs_nome(N->caminho));
            dlg_confirma(N_in, "Excluir", m, "Excluir", resp_excluir);
        }
    }
    x += 76;
    int pode_fixar = N->caminho[0] && fs_gravavel(N->caminho);
    if (ui_botao(ui, x, 5, 150, 30, fixada(N->caminho) ? "Tirar da área" : "Fixar na área", NULL)) {
        if (!pode_fixar) dlg_mensagem(N_in, "Fixar", "Salve a nota primeiro.");
        else if (fixada(N->caminho)) desafixa(N->caminho);
        else fixa(N->caminho);
    }
    /* lista de notas */
    int top = 48;
    pc_texto(s, &fonte_pequena, 10, top + 10, "NOTAS (" PASTA ")", ui_cor_suave());
    int at = ui_lista(ui, 6, top + 18, 180, H - top - 50, N->n, 26, &N->sel, &N->lrol, item, NULL);
    if (at >= 0 || (ui->apertou == 1 && N->sel >= 0 && ui_dentro(ui, 6, top + 18, 166, H - top - 50))) {
        int i = at >= 0 ? at : N->sel;
        char p[512]; fs_junta(p, sizeof p, PASTA, N->lista[i].nome);
        if (strcmp(p, N->caminho)) {
            if (N->mudou && N->caminho[0] && fs_gravavel(N->caminho)) salva_em(N->caminho);
            carrega(p);
        }
    }
    /* editor */
    if (ui_texto(ui, 194, top, W - 200, H - top - 30, N->txt, MAXTXT, &N->rol) & 2) {
        if (!N->mudou) { N->mudou = 1; titulo(); }
    }
    if (!ui->bloqueado && ui_atalho(ui, 4, 's')) salvar();
    if (!ui->bloqueado && ui_atalho(ui, 4, 'n')) nova();
    char st[200];
    snprintf(st, sizeof st, "%zu de %d bytes · %s", strlen(N->txt), MAXTXT - 1,
             !N->caminho[0] ? "nota nova (Ctrl+S salva em " PASTA ")"
             : fs_gravavel(N->caminho) ? "o /tmp some no próximo boot do TipOS" : "somente leitura: use Salvar como");
    pc_texto_corte(s, &fonte_pequena, 196, H - 10, st, ui_cor_suave(), W - 200);
}

static void fechando(Interno *in)
{
    (void)in;
    if (N) {
        if (N->mudou && N->caminho[0] && fs_gravavel(N->caminho)) fs_grava(N->caminho, N->txt, (long)strlen(N->txt));
        free(N->txt); free(N->lista); free(N);
    }
    N = NULL; N_in = NULL;
}

static void soltar(Interno *in, int tipo, const char *dados, int x, int y)
{
    (void)in; (void)x; (void)y;
    if (tipo == DND_ARQUIVOS) carrega(dados);
}

static int garante_janela(void)
{
    if (N_in && interno_cliente(N_in)) { wm_restaura(interno_cliente(N_in)); return 1; }
    Interno *in = interno_novo(app_por_id("notas"), 680, 460);
    if (!in) return 0;
    N = calloc(1, sizeof *N);
    if (!N || !(N->txt = calloc(1, MAXTXT))) { free(N); N = NULL; return 0; }
    N_in = in;
    in->estado = N;
    in->quadro = quadro;
    in->fechando = fechando;
    in->soltar = soltar;
    le_lista();
    interno_mostra(in);
    return 1;
}

void notas_abre(void)
{
    if (!garante_janela()) return;
    if (!N->caminho[0] && N->n > 0) {
        char p[512]; fs_junta(p, sizeof p, PASTA, N->lista[0].nome);
        carrega(p);
    } else titulo();
    interno_redesenha(N_in);
}

void notas_abre_arquivo(const char *p)
{
    if (!garante_janela()) return;
    if (N->mudou && N->caminho[0] && fs_gravavel(N->caminho)) salva_em(N->caminho);
    carrega(p);
    interno_redesenha(N_in);
}
