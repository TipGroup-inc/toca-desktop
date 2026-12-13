/* wm.c — gerenciador de janelas do Toca.
 *
 * Cada cliente ganha uma moldura (frame) com barra de título desenhada
 * pelo pincel, cantos de cima arredondados (extensão SHAPE) e uma sombra
 * numa janela ARGB à parte (o Composite do Xfbdev mistura sozinho as
 * janelas de 32 bits redirecionadas automaticamente).
 */
#include "toca.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define RAIO 7
#define DESLOC_SOMBRA 4
#define BOTAO_R 8

enum { ARR_MOVE = 1, ARR_ESQ = 2, ARR_DIR = 4, ARR_BAIXO = 8 };
enum { BT_FECHAR = 1, BT_MAX = 2, BT_MIN = 3, BT_MENU = 4 };

static int cascata = 0;
static long ultimo_redim = 0;

static int fw(Cliente *c) { return c->w + 2 * BORDA; }
static int fh(Cliente *c) { return c->h + ALT_TITULO + BORDA; }
static int area_util_h(void) { return T.H - ALT_PAINEL; }

Cliente *wm_por_janela(XId w)
{
    for (Cliente *c = T.clientes; c; c = c->prox)
        if (c->win == w || c->frame == w || (c->sombra && c->sombra == w)) return c;
    return NULL;
}

int wm_conta(int area)
{
    int n = 0;
    for (Cliente *c = T.clientes; c; c = c->prox) if (c->area == area) n++;
    return n;
}

/* ------------------------------------------------------------ título */
static void latin1_utf8(const unsigned char *src, int n, char *dst, int max)
{
    int j = 0;
    for (int i = 0; i < n && src[i] && j < max - 3; i++) {
        unsigned char ch = src[i];
        if (ch < 0x80) dst[j++] = (char)ch;
        else { dst[j++] = (char)(0xc0 | (ch >> 6)); dst[j++] = (char)(0x80 | (ch & 0x3f)); }
    }
    dst[j] = 0;
}

static void le_titulo(Cliente *c)
{
    if (c->interno) return;
    char buf[300]; XId tipo; int fmt;
    int n = xp_le_prop(&T.x, c->win, T.a_net_name, T.a_utf8, buf, sizeof buf - 1, &tipo, &fmt);
    if (n > 0 && tipo == T.a_utf8) {
        if (n > (int)sizeof c->titulo - 1) n = sizeof c->titulo - 1;
        memcpy(c->titulo, buf, n); c->titulo[n] = 0;
        c->titulo_padrao = 0;
    } else {
        n = xp_le_prop(&T.x, c->win, T.a_wm_name, 0, buf, sizeof buf - 1, &tipo, &fmt);
        if (n > 0) {
            if (tipo == T.a_utf8) { if (n > 159) n = 159; memcpy(c->titulo, buf, n); c->titulo[n] = 0; }
            else latin1_utf8((unsigned char *)buf, n, c->titulo, sizeof c->titulo);
            c->titulo_padrao = 0;
        } else if (!c->titulo[0] || c->titulo_padrao) {
            /* sem WM_NAME (o st do TipOS não define): usa o app que o
               Toca lançou (pelo _NET_WM_PID) ou a classe da janela */
            uint32_t pid = 0;
            const App *a = NULL;
            if (xp_le_prop(&T.x, c->win, T.a_pid, 6 /* CARDINAL */, &pid, 4, &tipo, &fmt) > 0)
                a = app_por_pid((int)pid);
            if (a) {
                snprintf(c->titulo, sizeof c->titulo, "%s", a->nome);
                c->ic16 = a->ic16; c->ic22 = a->ic22;
                c->titulo_padrao = 1;
                return;
            }
            c->titulo_padrao = 1;
            strcpy(c->titulo, "Janela sem nome");
        }
    }
    char classe[128] = { 0 };
    n = xp_le_prop(&T.x, c->win, T.a_wm_class, T.a_string, classe, sizeof classe - 1, &tipo, &fmt);
    const char *chave = c->titulo;
    if (n > 0) { classe[n] = 0; chave = classe[0] ? classe : classe + strlen(classe) + 1; }
    if (c->titulo_padrao && !strcmp(c->titulo, "Janela sem nome") && n > 0) {
        /* sem nome nem pid conhecido: "Terminal" para o st, senão a classe */
        const Icone *ic = icone_para_titulo(chave, 16);
        if (ic == &ic_terminal_16) snprintf(c->titulo, sizeof c->titulo, "Terminal");
        else if (chave[0]) snprintf(c->titulo, sizeof c->titulo, "%s", chave);
    }
    c->ic16 = icone_para_titulo(chave, 16);
    c->ic22 = icone_para_titulo(chave, 22);
}

static void le_protocolos(Cliente *c)
{
    uint32_t at[16]; XId tipo; int fmt;
    int n = xp_le_prop(&T.x, c->win, T.a_protocols, 4 /* ATOM */, at, sizeof at, &tipo, &fmt);
    c->aceita_delete = 0;
    for (int i = 0; i < n && i < 16; i++) if (at[i] == T.a_delete) c->aceita_delete = 1;
}

static void poe_wm_state(Cliente *c, int estado)
{
    uint32_t v[2] = { (uint32_t)estado, 0 };
    xp_prop(&T.x, c->win, T.a_wm_state, T.a_wm_state, 32, v, 2);
}

/* ------------------------------------------------------------ desenho */
static int botao_x(Cliente *c, int b)
{
    int W = fw(c);
    switch (b) {
    case BT_FECHAR: return W - 18;
    case BT_MAX: return W - 40;
    case BT_MIN: return W - 62;
    default: return 0;
    }
}

static void desenha_botao(Sup *s, Cliente *c, int b, int ativo)
{
    int cx = botao_x(c, b), cy = ALT_TITULO / 2 + 1;
    int hov = c->hover_botao == b;
    uint32_t c1, c2, g;
    if (b == BT_FECHAR && (ativo || hov)) {
        c1 = hov ? 0xffff8a7cu : 0xfff06a5cu; c2 = hov ? 0xffe0483au : 0xffc43a2eu; g = 0xffffffffu;
    } else if (ativo) {
        c1 = hov ? 0x70ffffffu : 0x40ffffffu; c2 = hov ? 0x50ffffffu : 0x20ffffffu; g = 0xffffffffu;
    } else {
        c1 = hov ? 0xffd9dee6u : 0xffc9cfd8u; c2 = hov ? 0xffc0c7d1u : 0xffb3bbc6u; g = 0xff5b6473u;
    }
    pc_arredondado(s, cx - BOTAO_R, cy - BOTAO_R, 2 * BOTAO_R, 2 * BOTAO_R, BOTAO_R, pc_pre(c1), pc_pre(c2));
    uint32_t gp = pc_pre(g);
    if (b == BT_FECHAR) {
        for (int k = -3; k <= 3; k++) {
            pc_circulo(s, cx + k + 0.5f, cy + k + 0.5f, 0.9f, gp);
            pc_circulo(s, cx + k + 0.5f, cy - k + 0.5f, 0.9f, gp);
        }
    } else if (b == BT_MAX) {
        if (c->maximizada) {
            pc_contorno_arred(s, cx - 2, cy - 4, 7, 6, 1, gp);
            pc_retangulo(s, cx - 4, cy - 1, 7, 6, ativo ? pc_pre(c2) : pc_pre(c2));
            pc_contorno_arred(s, cx - 4, cy - 1, 7, 6, 1, gp);
        } else {
            pc_contorno_arred(s, cx - 4, cy - 4, 9, 9, 1, gp);
            pc_linha_h(s, cx - 4, cy - 3, 9, gp);
        }
    } else if (b == BT_MIN) {
        pc_retangulo(s, cx - 4, cy + 2, 9, 2, gp);
    }
}

void wm_redesenha_deco(Cliente *c)
{
    int W = fw(c);
    Sup *s = sup_nova(W, ALT_TITULO);
    if (!s) return;
    int ativo = (c == T.foco);
    const Destaque *d = &destaques[T.cfg.destaque];
    uint32_t borda = ativo ? d->escuro : 0xffb8c0ccu;
    sup_limpa(s, borda);
    int r = c->maximizada ? 0 : RAIO;
    if (ativo) {
        pc_arredondado(s, 0, 0, W, ALT_TITULO + RAIO, r, d->c1, d->c2);
        pc_arredondado(s, 1, 1, W - 2, ALT_TITULO / 2, r, pc_pre(0x48ffffffu), pc_pre(0x10ffffffu));
        pc_linha_h(s, r, 0, W - 2 * r, pc_pre(0x80ffffffu));
    } else {
        pc_arredondado(s, 0, 0, W, ALT_TITULO + RAIO, r, 0xffeef1f5u, 0xffd2d8e0u);
        pc_linha_h(s, r, 0, W - 2 * r, 0xffffffffu);
    }
    pc_linha_h(s, 0, ALT_TITULO - 1, W, pc_pre(ativo ? 0x60000000u : 0x30000000u));
    /* ícone (clicável: menu da janela) */
    const Icone *ic = c->ic16 ? c->ic16 : &ic_janela_16;
    if (c->hover_botao == BT_MENU)
        pc_arredondado(s, 4, 3, 22, 20, 5, pc_pre(0x50ffffffu), pc_pre(0x30ffffffu));
    pc_icone(s, ic, 7, (ALT_TITULO - 16) / 2, ativo ? 255 : 200);
    int maxw = botao_x(c, BT_MIN) - BOTAO_R - 8 - 32;
    int base = ALT_TITULO / 2 + 5;
    if (ativo) {
        pc_texto_corte(s, &fonte_ui_negrito, 33, base + 1, c->titulo, pc_pre(0x70000000u), maxw);
        pc_texto_corte(s, &fonte_ui_negrito, 32, base, c->titulo, 0xffffffffu, maxw);
    } else {
        pc_texto_corte(s, &fonte_ui_negrito, 32, base, c->titulo, 0xff505a6au, maxw);
    }
    for (int b = BT_FECHAR; b <= BT_MIN; b++) desenha_botao(s, c, b, ativo);
    if (!c->deco) c->deco = xp_cria_pixmap(&T.x, c->frame, W, ALT_TITULO, 24);
    xp_imagem(&T.x, c->deco, T.gc, 24, 0, 0, W, ALT_TITULO, s->px, W);
    sup_libera(s);
    uint32_t v = borda & 0xffffff;
    xp_muda_atributos(&T.x, c->frame, XA_FUNDO_PIXEL, &v);
    xp_limpa(&T.x, c->frame, 0, ALT_TITULO, W, fh(c) - ALT_TITULO, 0);
    xp_copia(&T.x, c->deco, c->frame, T.gc, 0, 0, 0, 0, W, ALT_TITULO);
}

static void forma_moldura(Cliente *c)
{
    if (!T.x.shape_op) return;
    if (c->maximizada) { xp_forma_reseta(&T.x, c->frame); return; }
    int16_t r[4 * (RAIO + 1)]; int n = 0, W = fw(c);
    for (int j = 0; j < RAIO; j++) {
        float dy = RAIO - j - 0.5f;
        int in = (int)(RAIO - sqrtf((float)(RAIO * RAIO) - dy * dy) + 0.5f);
        r[4 * n] = (int16_t)in; r[4 * n + 1] = (int16_t)j; r[4 * n + 2] = (int16_t)(W - 2 * in); r[4 * n + 3] = 1;
        n++;
    }
    r[4 * n] = 0; r[4 * n + 1] = RAIO; r[4 * n + 2] = (int16_t)W; r[4 * n + 3] = (int16_t)(fh(c) - RAIO);
    n++;
    xp_forma_retangulos(&T.x, c->frame, 0, r, n);
}

/* ------------------------------------------------------------ sombra */
/* Sombra da janela em foco. Sem compositor, a sombra é uma janela comum
   em forma de moldura (SHAPE) cujas bordas mostram o que estava embaixo
   (GetImage) escurecido por um degradê gaussiano — a pseudo-transparência
   do KDE 3 aplicada à sombra do KDE 4. */
static void sombra_geometria(Cliente *c, int *x, int *y, int *w, int *h)
{
    *x = c->x - SOMBRA; *y = c->y - SOMBRA + DESLOC_SOMBRA;
    *w = fw(c) + 2 * SOMBRA; *h = fh(c) + 2 * SOMBRA;
}

/* bordas no sistema da janela da sombra: cima, baixo, esquerda, direita */
static void sombra_bordas(Cliente *c, int r[4][4])
{
    int sx, sy, W, H;
    sombra_geometria(c, &sx, &sy, &W, &H);
    int topo = SOMBRA - DESLOC_SOMBRA, F = fh(c);
    int v[4][4] = { { 0, 0, W, topo }, { 0, topo + F, W, H - topo - F },
                    { 0, topo, SOMBRA, F }, { W - SOMBRA, topo, SOMBRA, F } };
    memcpy(r, v, sizeof v);
}

static void sombra_cria(Cliente *c)
{
    if (!T.cfg.transparencia) return;
    int sx, sy, W, H;
    sombra_geometria(c, &sx, &sy, &W, &H);
    uint32_t v[2] = { 1, XM_EXPOSE };
    c->sombra = xp_cria_janela(&T.x, T.x.raiz, sx, sy, W, H, 0, 0, XA_OVERRIDE | XA_EVENTOS, v);
}

static void sombra_esconde(Cliente *c)
{
    if (c && c->sombra && c->sombra_mapeada) {
        xp_desmapeia(&T.x, c->sombra);
        c->sombra_mapeada = 0;
    }
}

static void sombra_mostra(Cliente *c)
{
    if (!c || !c->sombra) return;
    sombra_esconde(c);
    if (c != T.foco || c->maximizada || c->minimizada || c->area != T.area) return;
    int sx, sy, W, H, r[4][4];
    sombra_geometria(c, &sx, &sy, &W, &H);
    sombra_bordas(c, r);
    xp_sync(&T.x); /* a sombra já saiu da tela e a moldura já subiu */
    float sigma = SOMBRA / 2.2f, k = 1.0f / (sigma * 1.41421356f);
    float *fx = malloc(sizeof(float) * W), *fy = malloc(sizeof(float) * H);
    if (!fx || !fy) { free(fx); free(fy); return; }
    for (int i = 0; i < W; i++) {
        float p = i + 0.5f;
        fx[i] = 0.5f * (erff((p - SOMBRA) * k) - erff((p - (W - SOMBRA)) * k));
    }
    for (int j = 0; j < H; j++) {
        float p = j + 0.5f;
        fy[j] = 0.5f * (erff((p - SOMBRA) * k) - erff((p - (H - SOMBRA)) * k));
    }
    for (int f = 0; f < 4; f++) {
        int x0 = r[f][0], y0 = r[f][1], w = r[f][2], h = r[f][3];
        if (c->sombra_pix[f]) { xp_libera_pixmap(&T.x, c->sombra_pix[f]); c->sombra_pix[f] = 0; }
        if (w <= 0 || h <= 0) continue;
        uint32_t *px = calloc((size_t)w * h, 4);
        if (!px) continue;
        /* o que está embaixo (só a parte dentro da tela) */
        int ax0 = sx + x0, ay0 = sy + y0, ax1 = ax0 + w, ay1 = ay0 + h;
        int cx0 = ax0 < 0 ? 0 : ax0, cy0 = ay0 < 0 ? 0 : ay0;
        int cx1 = ax1 > T.W ? T.W : ax1, cy1 = ay1 > T.H ? T.H : ay1;
        if (cx1 > cx0 && cy1 > cy0) {
            int cw = cx1 - cx0, ch = cy1 - cy0;
            uint32_t *tmp = malloc((size_t)cw * ch * 4);
            if (tmp && xp_le_imagem(&T.x, T.x.raiz, cx0, cy0, cw, ch, tmp) == 0)
                for (int j = 0; j < ch; j++)
                    memcpy(px + (size_t)(cy0 - ay0 + j) * w + (cx0 - ax0), tmp + (size_t)j * cw, (size_t)cw * 4);
            free(tmp);
        }
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                int a = (int)(150 * fx[x0 + i] * fy[y0 + j]);
                px[j * w + i] = pc_sobre(px[j * w + i] | 0xff000000u, (uint32_t)(a > 255 ? 255 : a) << 24);
            }
        c->sombra_pix[f] = xp_cria_pixmap(&T.x, c->sombra, w, h, 24);
        xp_imagem(&T.x, c->sombra_pix[f], T.gc, 24, 0, 0, w, h, px, w);
        free(px);
    }
    free(fx); free(fy);
    int16_t sr[16];
    for (int f = 0; f < 4; f++)
        for (int q = 0; q < 4; q++) sr[4 * f + q] = (int16_t)r[f][q];
    xp_forma_retangulos(&T.x, c->sombra, 0, sr, 4);
    xp_move_redim(&T.x, c->sombra, sx, sy, W, H);
    xp_abaixo_de(&T.x, c->sombra, c->frame);
    xp_mapeia(&T.x, c->sombra);
    c->sombra_mapeada = 1;
}

static void sombra_expose(Cliente *c)
{
    int r[4][4];
    sombra_bordas(c, r);
    for (int f = 0; f < 4; f++)
        if (c->sombra_pix[f] && r[f][2] > 0 && r[f][3] > 0)
            xp_copia(&T.x, c->sombra_pix[f], c->sombra, T.gc, 0, 0, r[f][0], r[f][1], r[f][2], r[f][3]);
}

/* ------------------------------------------------------------ geometria */
static void envia_configure(Cliente *c)
{
    if (c->interno) return;
    uint8_t ev[32] = { 0 };
    ev[0] = XE_CONFIGURA;
    uint32_t w = c->win;
    memcpy(ev + 4, &w, 4); memcpy(ev + 8, &w, 4);
    int16_t x = (int16_t)(c->x + BORDA), y = (int16_t)(c->y + ALT_TITULO);
    uint16_t ww = (uint16_t)c->w, hh = (uint16_t)c->h;
    memcpy(ev + 16, &x, 2); memcpy(ev + 18, &y, 2); memcpy(ev + 20, &ww, 2); memcpy(ev + 22, &hh, 2);
    xp_envia_evento(&T.x, c->win, XM_ESTRUTURA, ev);
}

static void aplica_geometria(Cliente *c, int mudou_tamanho)
{
    xp_move_redim(&T.x, c->frame, c->x, c->y, fw(c), fh(c));
    if (mudou_tamanho) {
        xp_move_redim(&T.x, c->win, BORDA, ALT_TITULO, c->w, c->h);
        if (c->deco) { xp_libera_pixmap(&T.x, c->deco); c->deco = 0; }
        forma_moldura(c);
        wm_redesenha_deco(c);
        if (c->interno) {
            Interno *in = c->interno;
            tela_redim(&in->tela, c->w, c->h);
            if (in->quadro) {
                free(in->anterior);      /* outro tamanho: compara do zero */
                in->anterior = NULL;
                ui_executa(in);
            } else {
                if (in->desenha) in->desenha(in);
                tela_envia(&in->tela);
            }
        }
    }
    if (c->sombra_mapeada && T.arrasta != c) sombra_mostra(c);
    envia_configure(c);
}

static void limita_tela(Cliente *c)
{
    int maxw = T.W - 2 * BORDA, maxh = area_util_h() - ALT_TITULO - BORDA;
    if (c->w > maxw) c->w = maxw;
    if (c->h > maxh) c->h = maxh;
    if (c->w < 120) c->w = 120;
    if (c->h < 40) c->h = 40;
    if (c->x + fw(c) > T.W) c->x = T.W - fw(c);
    if (c->y + fh(c) > area_util_h()) c->y = area_util_h() - fh(c);
    if (c->x < 0) c->x = 0;
    if (c->y < 0) c->y = 0;
}

/* ------------------------------------------------------------ gerência */
static void sobrepostos_no_topo(void)
{
    XId p = painel_janela();
    if (p) xp_levanta(&T.x, p);
}

static void atualiza_agarre(Cliente *c)
{
    /* janela sem foco: clique dá foco (agarre síncrono + ReplayPointer) */
    if (c == T.foco) xp_solta_botao(&T.x, c->win, 0, 0x8000);
    else xp_agarra_botao(&T.x, c->win, 0, 0x8000, 1);
    /* Alt + arrastar move de qualquer ponto */
    xp_agarra_botao(&T.x, c->win, 1, 0x08, 0);
}

void wm_foca(Cliente *c)
{
    Cliente *antigo = T.foco;
    if (c && (c->minimizada || c->area != T.area)) {
        if (c->area != T.area) wm_muda_area(c->area);
        if (c->minimizada) { wm_restaura(c); return; }
    }
    T.foco = c;
    if (c) {
        /* vai para o começo da lista (ordem de uso recente) */
        Cliente **pp = &T.clientes;
        while (*pp && *pp != c) pp = &(*pp)->prox;
        if (*pp) { *pp = c->prox; c->prox = T.clientes; T.clientes = c; }
        xp_levanta(&T.x, c->frame);
        xp_foco(&T.x, c->win);
        uint32_t w = c->win;
        xp_prop(&T.x, T.x.raiz, T.a_net_active, 33 /* WINDOW */, 32, &w, 1);
        atualiza_agarre(c);
        wm_redesenha_deco(c);
        sobrepostos_no_topo();
    } else {
        xp_foco(&T.x, 1 /* PointerRoot */);
    }
    if (antigo && antigo != c) {
        Cliente *k;
        for (k = T.clientes; k && k != antigo; k = k->prox) {}
        if (k) {
            atualiza_agarre(antigo);
            wm_redesenha_deco(antigo);
            sombra_esconde(antigo);
        }
    }
    if (c) sombra_mostra(c);
    painel_redesenha();
}

static void foca_proximo_da_area(void)
{
    for (Cliente *c = T.clientes; c; c = c->prox)
        if (c->area == T.area && !c->minimizada) { wm_foca(c); return; }
    wm_foca(NULL);
}

Cliente *wm_gerencia(XId w, Interno *interno)
{
    if (wm_por_janela(w)) return wm_por_janela(w);
    int x, y, ww, hh;
    if (xp_geometria(&T.x, w, &x, &y, &ww, &hh) < 0) return NULL;
    Cliente *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->win = w; c->interno = interno;
    c->w = ww; c->h = hh; c->area = T.area;
    if (interno && interno->app) snprintf(c->titulo, sizeof c->titulo, "%s", interno->app->nome);
    if (interno && interno->app) { c->ic16 = interno->app->ic16; c->ic22 = interno->app->ic22; }
    if (!interno) {
        /* seleciona PropertyChange ANTES de ler: o título que o cliente
           definir daqui em diante chega como PropertyNotify */
        uint32_t m = XM_PROPRIEDADE;
        xp_muda_atributos(&T.x, w, XA_EVENTOS, &m);
    }
    le_titulo(c);
    if (!interno) le_protocolos(c);
    if (x <= 0 && y <= 0) {
        int maxpos = area_util_h() - (hh + ALT_TITULO + BORDA) - 30;
        c->x = 130 + (cascata % 8) * 34;
        c->y = 24 + (cascata % 8) * 30;
        if (maxpos > 0 && c->y > maxpos) c->y = 24;
        cascata++;
    } else {
        c->x = x - BORDA; c->y = y - ALT_TITULO;
    }
    limita_tela(c);

    uint32_t v[4] = { 0xb8c0cc, XM_SUBESTRUTURA | XM_REDIRECIONA | XM_BOTAO | XM_BOTAO_SOLTO |
                                    XM_MOVIMENTO | XM_EXPOSE | XM_SAI,
                      T.cursor };
    c->frame = xp_cria_janela(&T.x, T.x.raiz, c->x, c->y, fw(c), fh(c), 0, 0,
                              XA_FUNDO_PIXEL | XA_EVENTOS | (T.cursor ? XA_CURSOR : 0), v);
    sombra_cria(c);
    if (!interno) xp_save_set(&T.x, w, 1); /* Unmap/Destroy chegam pela moldura */
    int ovr = 0, mapeada = 0;
    xp_atributos(&T.x, w, &ovr, &mapeada);
    if (mapeada) c->ignora_unmap++;
    xp_reparent(&T.x, w, c->frame, BORDA, ALT_TITULO);
    uint32_t b0 = 0;
    xp_configura(&T.x, w, XC_BORDA, &b0);
    xp_move_redim(&T.x, w, BORDA, ALT_TITULO, c->w, c->h);
    forma_moldura(c);
    c->prox = T.clientes;
    T.clientes = c;
    xp_mapeia(&T.x, w);
    xp_mapeia(&T.x, c->frame);
    c->mapeada = 1;
    poe_wm_state(c, 1);
    envia_configure(c);
    wm_foca(c);
    LOG("gerenciando 0x%x \"%s\" %dx%d em (%d,%d)\n", w, c->titulo, c->w, c->h, c->x, c->y);
    return c;
}

static void desgerencia(Cliente *c, int destruida)
{
    Cliente **pp = &T.clientes;
    while (*pp && *pp != c) pp = &(*pp)->prox;
    if (*pp) *pp = c->prox;
    if (!destruida && !c->interno) {
        xp_reparent(&T.x, c->win, T.x.raiz, c->x + BORDA, c->y + ALT_TITULO);
        xp_save_set(&T.x, c->win, 0);
        poe_wm_state(c, 0);
    }
    xp_destroi(&T.x, c->frame);
    if (c->sombra) xp_destroi(&T.x, c->sombra);
    for (int f = 0; f < 4; f++) if (c->sombra_pix[f]) xp_libera_pixmap(&T.x, c->sombra_pix[f]);
    if (c->deco) xp_libera_pixmap(&T.x, c->deco);
    if (T.arrasta == c) { T.arrasta = NULL; xp_solta_ponteiro(&T.x); }
    int era_foco = (T.foco == c);
    if (era_foco) T.foco = NULL;
    LOG("solta 0x%x \"%s\"\n", c->win, c->titulo);
    free(c);
    if (era_foco) foca_proximo_da_area();
    else painel_redesenha();
}

static void mostra(Cliente *c, int sim)
{
    if (sim) {
        xp_mapeia(&T.x, c->frame);
    } else {
        xp_desmapeia(&T.x, c->frame);
        sombra_esconde(c);
    }
}

void wm_minimiza(Cliente *c)
{
    if (!c || c->minimizada) return;
    c->minimizada = 1;
    mostra(c, 0);
    poe_wm_state(c, 3);
    if (T.foco == c) { T.foco = NULL; foca_proximo_da_area(); }
    else painel_redesenha();
}

void wm_restaura(Cliente *c)
{
    if (!c) return;
    if (c->area != T.area) wm_muda_area(c->area);
    c->minimizada = 0;
    mostra(c, 1);
    poe_wm_state(c, 1);
    wm_foca(c);
}

void wm_maximiza(Cliente *c)
{
    if (!c) return;
    if (c->maximizada) {
        c->maximizada = 0;
        c->x = c->sx; c->y = c->sy; c->w = c->sw; c->h = c->sh;
    } else {
        c->sx = c->x; c->sy = c->y; c->sw = c->w; c->sh = c->h;
        c->maximizada = 1;
        c->x = 0; c->y = 0;
        c->w = T.W - 2 * BORDA;
        c->h = area_util_h() - ALT_TITULO - BORDA;
        sombra_esconde(c);
    }
    aplica_geometria(c, 1);
    if (!c->maximizada) sombra_mostra(c);
}

void wm_fecha(Cliente *c)
{
    if (!c) return;
    if (c->interno) {
        /* app interno: a janela some junto com a moldura; quem libera o
           Interno é o apps.c (interno_fechado), uma vez só */
        Interno *in = c->interno;
        desgerencia(c, 1);
        interno_fechado(in);
        return;
    }
    if (c->aceita_delete) {
        uint32_t d[5] = { T.a_delete, 0, 0, 0, 0 };
        xp_msg_cliente(&T.x, c->win, T.a_protocols, d);
    } else {
        xp_mata_cliente(&T.x, c->win);
    }
}

void wm_muda_area(int a)
{
    if (a < 0 || a >= T.cfg.n_areas || a == T.area) return;
    T.area = a;
    for (Cliente *c = T.clientes; c; c = c->prox) mostra(c, c->area == a && !c->minimizada);
    T.foco = NULL;
    foca_proximo_da_area();
    LOG("área de trabalho %d\n", a + 1);
}

void wm_manda_para_area(Cliente *c, int a)
{
    if (!c || a < 0 || a >= T.cfg.n_areas || c->area == a) return;
    c->area = a;
    if (a != T.area) {
        mostra(c, 0);
        if (T.foco == c) { T.foco = NULL; foca_proximo_da_area(); }
    }
    painel_redesenha();
}

void wm_ajusta_n_areas(void)
{
    for (Cliente *c = T.clientes; c; c = c->prox)
        if (c->area >= T.cfg.n_areas) c->area = T.cfg.n_areas - 1;
    if (T.area >= T.cfg.n_areas) { T.area = -1; wm_muda_area(T.cfg.n_areas - 1); }
    else {
        for (Cliente *c = T.clientes; c; c = c->prox) mostra(c, c->area == T.area && !c->minimizada);
        painel_redesenha();
    }
}

void wm_proxima_janela(void)
{
    Cliente *ini = T.foco ? T.foco->prox : T.clientes;
    for (int volta = 0; volta < 2; volta++) {
        for (Cliente *c = ini; c; c = c->prox)
            if (c->area == T.area && c != T.foco) {
                if (c->minimizada) wm_restaura(c);
                else wm_foca(c);
                /* manda o que estava em foco para o fim da fila */
                return;
            }
        ini = T.clientes;
    }
}

void wm_organiza(void)
{
    int k = 0;
    for (Cliente *c = T.clientes; c; c = c->prox) {
        if (c->area != T.area || c->minimizada) continue;
        if (c->maximizada) wm_maximiza(c);
        c->x = 130 + k * 34; c->y = 24 + k * 30;
        limita_tela(c);
        aplica_geometria(c, 0);
        k++;
    }
}

/* ------------------------------------------------------------ menu da janela */
static Cliente *alvo_menu;
static void mj_min(int a) { (void)a; Cliente *c = alvo_menu; if (wm_por_janela(c ? c->win : 0) == c) wm_minimiza(c); }
static void mj_max(int a) { (void)a; Cliente *c = alvo_menu; if (wm_por_janela(c ? c->win : 0) == c) wm_maximiza(c); }
static void mj_area(int a) { Cliente *c = alvo_menu; if (wm_por_janela(c ? c->win : 0) == c) wm_manda_para_area(c, a); }
static void mj_fecha(int a) { (void)a; Cliente *c = alvo_menu; if (wm_por_janela(c ? c->win : 0) == c) wm_fecha(c); }

void wm_menu_janela(Cliente *c, int x, int y)
{
    static char rot[MAX_AREAS][40];
    ItemPopup it[12]; int n = 0;
    alvo_menu = c;
    it[n++] = (ItemPopup){ "Minimizar", NULL, mj_min, 0, 0 };
    it[n++] = (ItemPopup){ c->maximizada ? "Restaurar tamanho" : "Maximizar", NULL, mj_max, 0, 0 };
    it[n++] = (ItemPopup){ NULL, NULL, NULL, 0, 1 };
    for (int a = 0; a < T.cfg.n_areas; a++) {
        snprintf(rot[a], sizeof rot[a], "Mover para a área %d%s", a + 1, a == c->area ? "  ·" : "");
        it[n++] = (ItemPopup){ rot[a], &ic_areas_16, mj_area, a, 0 };
    }
    it[n++] = (ItemPopup){ NULL, NULL, NULL, 0, 1 };
    it[n++] = (ItemPopup){ "Fechar", &ic_sair_16, mj_fecha, 0, 0 };
    popup_abre(x, y, it, n);
}

/* ------------------------------------------------------------ eventos */
static int botao_em(Cliente *c, int x, int y)
{
    if (y < 0 || y >= ALT_TITULO) return 0;
    if (x < 28) return BT_MENU;
    for (int b = BT_FECHAR; b <= BT_MIN; b++) {
        int cx = botao_x(c, b);
        if (x >= cx - BOTAO_R - 2 && x <= cx + BOTAO_R + 2) return b;
    }
    return 0;
}

static long ultimo_clique_titulo = 0;
static Cliente *cliente_ultimo_clique = NULL;

static void comeca_arrasto(Cliente *c, int modo, int rx, int ry)
{
    T.arrasta = c; T.arr_modo = modo;
    T.arr_px = rx; T.arr_py = ry;
    T.arr_x = c->x; T.arr_y = c->y; T.arr_w = c->w; T.arr_h = c->h;
    sombra_esconde(c);
    xp_agarra_ponteiro(&T.x, c->frame, XM_BOTAO_SOLTO | XM_MOVIMENTO);
}

static void arrasta(int rx, int ry, int final)
{
    Cliente *c = T.arrasta;
    int dx = rx - T.arr_px, dy = ry - T.arr_py;
    if (T.arr_modo == ARR_MOVE) {
        if (c->maximizada) {
            if (abs(dx) + abs(dy) < 12) return;
            /* arrastar uma janela maximizada a restaura sob o ponteiro */
            wm_maximiza(c);
            T.arr_x = rx - c->w / 2; T.arr_y = ry - ALT_TITULO / 2;
            T.arr_px = rx; T.arr_py = ry; dx = dy = 0;
        }
        c->x = T.arr_x + dx; c->y = T.arr_y + dy;
        if (c->y < 0) c->y = 0;
        if (c->y > area_util_h() - ALT_TITULO) c->y = area_util_h() - ALT_TITULO;
        xp_move_redim(&T.x, c->frame, c->x, c->y, fw(c), fh(c));
        if (final) envia_configure(c);
        return;
    }
    int x = T.arr_x, w = T.arr_w, h = T.arr_h;
    if (T.arr_modo & ARR_DIR) w = T.arr_w + dx;
    if (T.arr_modo & ARR_ESQ) { w = T.arr_w - dx; x = T.arr_x + dx; }
    if (T.arr_modo & ARR_BAIXO) h = T.arr_h + dy;
    if (w < 140) { if (T.arr_modo & ARR_ESQ) x -= 140 - w; w = 140; }
    if (h < 60) h = 60;
    if (!final && agora_ms() - ultimo_redim < 50) return;
    ultimo_redim = agora_ms();
    if (w == c->w && h == c->h && x == c->x) return;
    c->x = x; c->w = w; c->h = h;
    aplica_geometria(c, 1);
}

static void evento_moldura(Cliente *c, XEvento *e)
{
    int W = fw(c), H = fh(c);
    switch (e->tipo) {
    case XE_EXPOSE:
        if (c->deco && e->y < ALT_TITULO)
            xp_copia(&T.x, c->deco, c->frame, T.gc, 0, 0, 0, 0, W, ALT_TITULO);
        break;
    case XE_MOVIMENTO: {
        if (T.arrasta == c) { arrasta(e->rx, e->ry, 0); break; }
        int b = botao_em(c, e->x, e->y);
        if (b != c->hover_botao) { c->hover_botao = b; wm_redesenha_deco(c); }
        break;
    }
    case XE_SAI:
        if (c->hover_botao && T.arrasta != c) { c->hover_botao = 0; wm_redesenha_deco(c); }
        break;
    case XE_BOTAO: {
        if (c != T.foco) wm_foca(c);
        if (e->det == 4 || e->det == 5) break;
        int b = botao_em(c, e->x, e->y);
        if (e->det == 3 && e->y < ALT_TITULO) { wm_menu_janela(c, e->rx, e->ry); break; }
        if (b == BT_MENU) { wm_menu_janela(c, e->rx - e->x + 4, e->ry - e->y + ALT_TITULO); break; }
        if (b) break; /* age no ButtonRelease, como os botões do KDE */
        if (e->y < ALT_TITULO) {
            long t = (long)e->tempo;
            if (cliente_ultimo_clique == c && t - ultimo_clique_titulo < 450) {
                ultimo_clique_titulo = 0;
                wm_maximiza(c);
                break;
            }
            ultimo_clique_titulo = t; cliente_ultimo_clique = c;
            comeca_arrasto(c, ARR_MOVE, e->rx, e->ry);
        } else if (!c->maximizada) {
            int modo = 0;
            if (e->x < BORDA + 10) modo |= ARR_ESQ;
            if (e->x >= W - BORDA - 10) modo |= ARR_DIR;
            if (e->y >= H - BORDA - 2) modo |= ARR_BAIXO;
            if (e->y >= H - 18 && e->x < 18) modo |= ARR_ESQ | ARR_BAIXO;
            if (e->y >= H - 18 && e->x >= W - 18) modo |= ARR_DIR | ARR_BAIXO;
            if (modo) comeca_arrasto(c, modo, e->rx, e->ry);
        }
        break;
    }
    case XE_BOTAO_SOLTO:
        if (T.arrasta == c) {
            arrasta(e->rx, e->ry, 1);
            T.arrasta = NULL;
            xp_solta_ponteiro(&T.x);
            sombra_mostra(c);
            break;
        }
        if (e->det == 1) {
            int b = botao_em(c, e->x, e->y);
            if (b == BT_FECHAR) wm_fecha(c);
            else if (b == BT_MAX) wm_maximiza(c);
            else if (b == BT_MIN) wm_minimiza(c);
        }
        break;
    }
}

void wm_evento(XEvento *e)
{
    Cliente *c;
    switch (e->tipo) {
    case XE_PEDE_MAPA:
        c = wm_por_janela(e->janela);
        if (c) { if (c->minimizada) wm_restaura(c); else wm_foca(c); }
        else wm_gerencia(e->janela, NULL);
        break;
    case XE_PEDE_CONFIG:
        c = wm_por_janela(e->janela);
        if (c && c->win == e->janela) {
            if (!c->maximizada) {
                int muda = 0;
                if (e->mascara & XC_W) { c->w = e->w; muda = 1; }
                if (e->mascara & XC_H) { c->h = e->h; muda = 1; }
                if (e->mascara & XC_X) c->x = e->x - BORDA;
                if (e->mascara & XC_Y) c->y = e->y - ALT_TITULO;
                limita_tela(c);
                aplica_geometria(c, muda);
            } else {
                envia_configure(c);
            }
        } else {
            uint32_t v[7]; int n = 0;
            if (e->mascara & XC_X) v[n++] = (uint32_t)e->x;
            if (e->mascara & XC_Y) v[n++] = (uint32_t)e->y;
            if (e->mascara & XC_W) v[n++] = (uint32_t)e->w;
            if (e->mascara & XC_H) v[n++] = (uint32_t)e->h;
            if (e->mascara & XC_BORDA) v[n++] = (uint32_t)(int16_t)(e->raw[24] | (e->raw[25] << 8));
            if (e->mascara & XC_IRMAO) v[n++] = e->filha;
            if (e->mascara & XC_PILHA) v[n++] = e->det;
            xp_configura(&T.x, e->janela, e->mascara & 0x7f, v);
        }
        break;
    case XE_DESMAPEIA:
        c = wm_por_janela(e->janela);
        if (c && c->win == e->janela) {
            if (c->ignora_unmap > 0) c->ignora_unmap--;
            else desgerencia(c, 0);
        }
        break;
    case XE_DESTROI:
        c = wm_por_janela(e->janela);
        if (c && c->win == e->janela) desgerencia(c, 1);
        break;
    case XE_PROPRIEDADE:
        c = wm_por_janela(e->janela);
        if (c && c->win == e->janela) {
            if (e->atomo == T.a_wm_name || e->atomo == T.a_net_name) {
                le_titulo(c);
                wm_redesenha_deco(c);
                painel_redesenha();
            } else if (e->atomo == T.a_protocols) {
                le_protocolos(c);
            }
        }
        break;
    case XE_BOTAO:
        c = wm_por_janela(e->janela);
        if (c && c->win == e->janela) {
            /* clique numa janela sem foco (agarre síncrono) ou Alt+arrastar */
            if (e->det == 1 && (e->estado & 0x08)) {
                xp_permite(&T.x, 1 /* AsyncPointer */);
                wm_foca(c);
                comeca_arrasto(c, ARR_MOVE, e->rx, e->ry);
                break;
            }
            wm_foca(c);
            xp_permite(&T.x, 2 /* ReplayPointer */);
        } else if (c) {
            evento_moldura(c, e);
        }
        break;
    case XE_BOTAO_SOLTO: case XE_MOVIMENTO: case XE_SAI:
        c = wm_por_janela(e->janela);
        if (c && c->frame == e->janela) evento_moldura(c, e);
        else if (T.arrasta && e->tipo != XE_SAI) {
            if (e->tipo == XE_MOVIMENTO) arrasta(e->rx, e->ry, 0);
            else { Cliente *a = T.arrasta; arrasta(e->rx, e->ry, 1); T.arrasta = NULL; xp_solta_ponteiro(&T.x); sombra_mostra(a); }
        }
        break;
    case XE_EXPOSE:
        c = wm_por_janela(e->janela);
        if (c && c->frame == e->janela) evento_moldura(c, e);
        else if (c && c->sombra == e->janela) sombra_expose(c);
        break;
    case XE_MSG_CLIENTE:
        /* _NET_ACTIVE_WINDOW de outros clientes */
        c = wm_por_janela(e->janela);
        if (c && e->atomo == T.a_net_active) wm_restaura(c);
        break;
    default:
        break;
    }
}

void wm_inicia(void)
{
    uint32_t m = XM_REDIRECIONA | XM_SUBESTRUTURA | XM_BOTAO | XM_PROPRIEDADE | XM_ESTRUTURA;
    int erros = T.x.erros;
    xp_muda_atributos(&T.x, T.x.raiz, XA_EVENTOS | (T.cursor ? XA_CURSOR : 0), (uint32_t[]){ m, T.cursor });
    xp_sync(&T.x);
    if (T.x.erros > erros) LOG("AVISO: outro gerenciador de janelas já está rodando\n");
    /* anúncio EWMH mínimo */
    XId chk = xp_cria_janela(&T.x, T.x.raiz, -10, -10, 1, 1, 0, 0, XA_OVERRIDE, (uint32_t[]){ 1 });
    xp_prop(&T.x, T.x.raiz, T.a_check, 33, 32, &chk, 1);
    xp_prop(&T.x, chk, T.a_check, 33, 32, &chk, 1);
    xp_prop(&T.x, chk, T.a_net_name, T.a_utf8, 8, "Toca", 4);
    uint32_t sup[3] = { T.a_net_active, T.a_net_name, T.a_check };
    xp_prop(&T.x, T.x.raiz, T.a_supported, 4, 32, sup, 3);
}

void wm_adota_existentes(void)
{
    XId f[256];
    int n = xp_arvore(&T.x, T.x.raiz, f, 256);
    for (int i = 0; i < n; i++) {
        int ovr = 0, map = 0;
        if (xp_atributos(&T.x, f[i], &ovr, &map) < 0) continue;
        if (ovr || !map) continue;
        if (f[i] == painel_janela()) continue;
        wm_gerencia(f[i], NULL);
    }
}
