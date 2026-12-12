/* notif.c — sistema de notificações do Toca.
 *
 * Balões translúcidos empilhados acima do painel, à direita. Somem
 * sozinhos (com esmaecimento) ou com um clique. Outros programas mandam
 * notificações gravando a propriedade _TOCA_NOTIFY na janela raiz
 * ("título\ntexto", UTF-8) — é o que o /bin/toca-notifica faz.
 */
#include "toca.h"

#include <stdlib.h>
#include <string.h>

#define NW 340
#define NH 82
#define MAX_NOTIF 4
#define DURACAO 6000
#define ESMAECE 600

typedef struct {
    Tela t;
    int ativa;
    long inicio;
    int alfa;
    char titulo[80], texto[200];
    const Icone *ic;
} Balao;

static Balao bal[MAX_NOTIF];
static char hist[8][80];
static int n_hist, nao_lidas;

int notif_contagem(void) { return nao_lidas; }

int notif_historico(const char **titulos, int max)
{
    int n = n_hist < max ? n_hist : max;
    for (int i = 0; i < n; i++) titulos[i] = hist[(n_hist - 1 - i) % 8];
    nao_lidas = 0;
    painel_redesenha();
    return n;
}

static void quebra(const char *txt, char *l1, char *l2, int max)
{
    /* divide em duas linhas pela largura, cortando em espaço */
    l1[0] = l2[0] = 0;
    int n = (int)strlen(txt), corte = n;
    char tmp[200];
    for (int i = 1; i <= n; i++) {
        if (i < n && txt[i] != ' ') continue;
        memcpy(tmp, txt, i); tmp[i] = 0;
        if (pc_largura(&fonte_pequena, tmp) > max) break;
        corte = i;
        if (i == n) break;
    }
    if (corte == n) { snprintf(l1, 200, "%s", txt); return; }
    memcpy(l1, txt, corte); l1[corte] = 0;
    snprintf(l2, 200, "%s", txt + corte + (txt[corte] == ' '));
}

static void desenha(Balao *b)
{
    Sup *s = b->t.s;
    sup_limpa(s, 0);
    const Destaque *d = &destaques[T.cfg.destaque];
    pc_arredondado(s, 0, 0, NW, NH, 10, pc_pre(0xec1c2433u), pc_pre(0xf2121722u));
    pc_arredondado(s, 1, 1, NW - 2, NH / 2, 9, pc_pre(0x1effffffu), pc_pre(0x04ffffffu));
    pc_contorno_arred(s, 0, 0, NW, NH, 10, pc_pre((d->c1 & 0xffffff) | 0xa0000000u));
    pc_arredondado(s, 0, 14, 4, NH - 28, 2, d->c1, d->c2);
    pc_icone(s, b->ic ? b->ic : &ic_pytin_32, 16, (NH - 32) / 2, 255);
    pc_texto_corte(s, &fonte_ui_negrito, 60, 26, b->titulo, 0xffffffffu, NW - 90);
    char l1[200], l2[200];
    quebra(b->texto, l1, l2, NW - 76);
    pc_texto_corte(s, &fonte_pequena, 60, 46, l1, pc_pre(0xe0dfe6f0u), NW - 76);
    if (l2[0]) pc_texto_corte(s, &fonte_pequena, 60, 62, l2, pc_pre(0xe0dfe6f0u), NW - 76);
    /* "x" de fechar */
    for (int k = -3; k <= 3; k++) {
        pc_circulo(s, NW - 16 + k + 0.5f, 16 + k + 0.5f, 0.8f, pc_pre(0x90ffffffu));
        pc_circulo(s, NW - 16 + k + 0.5f, 16 - k + 0.5f, 0.8f, pc_pre(0x90ffffffu));
    }
    if (b->alfa < 255) {
        size_t n = (size_t)NW * NH;
        for (size_t i = 0; i < n; i++) s->px[i] = pc_escala(s->px[i], b->alfa);
    }
    tela_suja_tudo(&b->t);
}

static void posiciona(void)
{
    int y = T.H - ALT_PAINEL - 10;
    for (int i = 0; i < MAX_NOTIF; i++) {
        if (!bal[i].ativa) continue;
        y -= NH;
        uint32_t v[2] = { (uint32_t)(T.W - NW - 10), (uint32_t)y };
        xp_configura(&T.x, bal[i].t.win, XC_X | XC_Y, v);
        y -= 8;
    }
}

static void fecha(Balao *b)
{
    if (!b->ativa) return;
    b->ativa = 0;
    tela_destroi(&b->t);
    posiciona();
}

void notif_envia(const char *titulo, const char *texto, const Icone *ic)
{
    LOG("notificação: %s — %s\n", titulo, texto);
    snprintf(hist[n_hist % 8], sizeof hist[0], "%s", titulo);
    n_hist++;
    if (n_hist >= 16) n_hist = 8 + n_hist % 8;
    if (!T.cfg.notificacoes) { nao_lidas++; painel_redesenha(); return; }
    /* acha um lugar; se cheio, derruba o mais antigo */
    Balao *b = NULL, *velho = NULL;
    for (int i = 0; i < MAX_NOTIF; i++) {
        if (!bal[i].ativa) { b = &bal[i]; break; }
        if (!velho || bal[i].inicio < velho->inicio) velho = &bal[i];
    }
    if (!b) { fecha(velho); b = velho; }
    memset(b, 0, sizeof *b);
    snprintf(b->titulo, sizeof b->titulo, "%s", titulo);
    snprintf(b->texto, sizeof b->texto, "%s", texto ? texto : "");
    b->ic = ic;
    b->alfa = 255;
    b->inicio = agora_ms();
    b->t.fundo = 0xff1c2433u;
    if (tela_cria(&b->t, T.x.raiz, T.W - NW - 10, T.H - ALT_PAINEL - NH - 10, NW, NH, 1, 1,
                  XM_BOTAO | XM_EXPOSE) < 0) return;
    b->ativa = 1;
    desenha(b);
    xp_mapeia(&T.x, b->t.win);
    tela_envia(&b->t);
    posiciona();
}

int notif_evento(XEvento *e)
{
    for (int i = 0; i < MAX_NOTIF; i++) {
        Balao *b = &bal[i];
        if (!b->ativa || e->janela != b->t.win) continue;
        if (e->tipo == XE_EXPOSE) tela_expose(&b->t, e->x, e->y, e->w, e->h);
        else if (e->tipo == XE_BOTAO) fecha(b);
        return 1;
    }
    return 0;
}

void notif_tick(void)
{
    long t = agora_ms();
    for (int i = 0; i < MAX_NOTIF; i++) {
        Balao *b = &bal[i];
        if (!b->ativa) continue;
        long idade = t - b->inicio;
        if (idade > DURACAO + ESMAECE) { fecha(b); continue; }
        if (idade > DURACAO) {
            int a = 255 - (int)((idade - DURACAO) * 255 / ESMAECE);
            if (a < 0) a = 0;
            if (b->alfa - a >= 64) { b->alfa = a; desenha(b); tela_envia(&b->t); }
        }
    }
}

void notif_le_raiz(void)
{
    char buf[300]; XId tipo; int fmt;
    int n = xp_le_prop(&T.x, T.x.raiz, T.a_notify, 0, buf, sizeof buf - 1, &tipo, &fmt);
    if (n <= 0) return;
    buf[n] = 0;
    xp_prop_apaga(&T.x, T.x.raiz, T.a_notify);
    char *nl = strchr(buf, '\n');
    if (nl) *nl = 0;
    notif_envia(buf, nl ? nl + 1 : "", &ic_sino_32);
}
