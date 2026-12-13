/* menu.c — menu de aplicativos do Pytin e menus pop-up.
 *
 * O menu principal junta a faixa vertical lateral do KDE 3 com o
 * cabeçalho e as descrições do Kickoff do KDE 4. Os dois tipos de menu
 * agarram ponteiro e teclado: clicar fora ou teclar Esc fecha.
 */
#include "toca.h"

#include <stdlib.h>
#include <string.h>

#define MENU_W 352
#define FAIXA 30
#define CAB_H 78
#define ITEM_H 46
#define SEP_H 11
#define RODAPE_H 40

static const char *ordem[] = { "terminal", "arquivos", "notas", "monitor", "config", "executar", "sobre" };
#define N_ORDEM 7

static Tela tm;
static int aberto, hover = -1, sel_teclado = -1;
static int aba, hover_aba = -1, rol_apps;
#define ABA_H 34
#define LIN_APP 30
static int item_y[N_ORDEM + 1];
/* aba Aplicativos: linhas desenhadas neste quadro (y e app; -1 = título) */
static int ap_y[48], ap_app[48], ap_n, ap_y0, ap_y1, ap_total;

int menu_aberto(void) { return aberto; }

static int total_itens(void) { return N_ORDEM + 1; } /* + reiniciar */

static void desenha_menu(void)
{
    Sup *s = tm.s;
    int W = s->w, H = s->h;
    sup_limpa(s, 0);
    const Destaque *d = &destaques[T.cfg.destaque];
    uint32_t vidro1 = T.cfg.transparencia ? 0xeef4f6fau : 0xfff4f6fau;
    uint32_t vidro2 = T.cfg.transparencia ? 0xf2e4e9f0u : 0xffe4e9f0u;
    pc_arredondado(s, 0, 0, W, H, 8, pc_pre(vidro1), pc_pre(vidro2));
    pc_contorno_arred(s, 0, 0, W, H, 8, pc_pre(0x70283040u));
    /* faixa lateral (KDE 3) com o nome do sistema girado */
    pc_arredondado(s, 1, 1, FAIXA, H - 2, 7, d->c2, d->escuro);
    pc_retangulo(s, FAIXA - 6, 1, 7, H - 2, d->escuro);
    pc_degrade(s, 1, 1, FAIXA, H / 3, pc_pre(0x40ffffffu), 0);
    pc_texto_vertical(s, &fonte_titulo, 4, H - 14, "TipOS", pc_pre(0xf0ffffffu));
    int lw = pc_largura(&fonte_titulo, "TipOS");
    pc_texto_vertical(s, &fonte_ui, 8, H - 22 - lw, "Toca " TOCA_VERSAO, pc_pre(0xa0ffffffu));
    pc_icone(s, &ic_pytin_22, 4, 8, 255);

    /* cabeçalho (KDE 4 Kickoff) */
    int x0 = FAIXA + 10;
    pc_arredondado(s, x0, 10, W - x0 - 10, CAB_H - 16, 8, pc_pre(0xffffffffu), pc_pre(0xfff0f3f8u));
    pc_contorno_arred(s, x0, 10, W - x0 - 10, CAB_H - 16, 8, pc_pre(0x30283040u));
    pc_icone(s, &ic_pytin_48, x0 + 8, 17, 255);
    pc_texto(s, &fonte_titulo, x0 + 66, 38, "Olá, user!", 0xff222a38u);
    pc_texto(s, &fonte_pequena, x0 + 67, 56, "TipOS · kernel OvsbK · Toca Desktop", 0xff5c6678u);

    /* abas (Kickoff): Favoritos | Aplicativos */
    static const char *rot_abas[] = { "Favoritos", "Aplicativos" };
    int ay = CAB_H + 2, aw = (W - x0 - 10) / 2;
    for (int k = 0; k < 2; k++) {
        int ax = x0 + k * aw;
        if (k == aba) {
            pc_arredondado(s, ax + 2, ay, aw - 4, ABA_H - 4, 6, d->c1, d->c2);
            pc_arredondado(s, ax + 3, ay + 1, aw - 6, (ABA_H - 4) / 2, 5, pc_pre(0x50ffffffu), pc_pre(0x10ffffffu));
        } else if (k == hover_aba) {
            pc_arredondado(s, ax + 2, ay, aw - 4, ABA_H - 4, 6, pc_pre(0x30283040u), pc_pre(0x18283040u));
        }
        int tw = pc_largura(&fonte_ui_negrito, rot_abas[k]);
        pc_texto(s, &fonte_ui_negrito, ax + (aw - tw) / 2, ay + 20, rot_abas[k], k == aba ? 0xffffffffu : 0xff222a38u);
    }
    int y = CAB_H + 2 + ABA_H;
    int y_rodape = H - 10 - RODAPE_H - SEP_H;
    if (aba == 1) {
        /* todos os apps, por categoria, com rolagem */
        ap_y0 = y; ap_y1 = y_rodape; ap_n = 0;
        pc_recorte(s, x0, ap_y0, W - x0 - 4, ap_y1 - ap_y0);
        const char *cat = NULL;
        int yy = ap_y0 - rol_apps;
        for (int i = 0; i < n_apps; i++) {
            if (!cat || strcmp(cat, apps[i].categoria)) {
                cat = apps[i].categoria;
                pc_texto(s, &fonte_pequena, x0 + 6, yy + 16, cat, 0xff6a7486u);
                pc_linha_h(s, x0 + 8 + pc_largura(&fonte_pequena, cat) + 6, yy + 11, W - x0 - 30 - pc_largura(&fonte_pequena, cat), pc_pre(0x30283040u));
                yy += 22;
            }
            if (ap_n < 48) { ap_y[ap_n] = yy; ap_app[ap_n] = i; ap_n++; }
            int hov = hover == 100 + i;
            if (hov) {
                pc_arredondado(s, x0, yy + 1, W - x0 - 10, LIN_APP - 2, 6, d->c1, d->c2);
                pc_arredondado(s, x0 + 1, yy + 2, W - x0 - 12, (LIN_APP - 2) / 2, 5, pc_pre(0x50ffffffu), pc_pre(0x10ffffffu));
            }
            const char *bloq = app_bloqueio(&apps[i]);
            if (bloq) pc_icone_cinza(s, apps[i].ic22, x0 + 10, yy + 4, 200);
            else pc_icone(s, apps[i].ic22, x0 + 10, yy + 4, 255);
            pc_texto(s, &fonte_ui_negrito, x0 + 42, yy + 20, apps[i].nome, hov ? 0xffffffffu : 0xff222a38u);
            int nw = pc_largura(&fonte_ui_negrito, apps[i].nome);
            pc_texto_corte(s, &fonte_pequena, x0 + 50 + nw, yy + 20, bloq ? "em uso" : apps[i].desc,
                           hov ? pc_pre(0xd8ffffffu) : 0xff6a7486u, W - x0 - 66 - nw);
            yy += LIN_APP;
        }
        ap_total = yy + rol_apps - ap_y0;
        pc_sem_recorte(s);
        if (ap_total > ap_y1 - ap_y0) {
            int th = (ap_y1 - ap_y0) * (ap_y1 - ap_y0) / ap_total;
            int ty = ap_y0 + (ap_y1 - ap_y0 - th) * rol_apps / (ap_total - (ap_y1 - ap_y0));
            pc_arredondado(s, W - 9, ty, 5, th, 2, pc_pre(0x60283040u), pc_pre(0x60283040u));
        }
        y = y_rodape;
    }
    for (int i = aba == 1 ? N_ORDEM : 0; i < total_itens(); i++) {
        if (i == N_ORDEM) {
            y = y_rodape;
            pc_linha_h(s, x0 + 6, y + SEP_H / 2, W - x0 - 22, pc_pre(0x30283040u));
            y += SEP_H;
        }
        item_y[i] = y;
        int h = i == N_ORDEM ? RODAPE_H : ITEM_H;
        int hov = (i == hover) || (i == sel_teclado);
        const App *a = i < N_ORDEM ? app_por_id(ordem[i]) : NULL;
        const char *bloq = a ? app_bloqueio(a) : NULL;
        if (hov) {
            pc_arredondado(s, x0, y + 1, W - x0 - 10, h - 2, 6, d->c1, d->c2);
            pc_arredondado(s, x0 + 1, y + 2, W - x0 - 12, (h - 2) / 2, 5, pc_pre(0x50ffffffu), pc_pre(0x10ffffffu));
        }
        uint32_t ct = hov ? 0xffffffffu : 0xff222a38u;
        uint32_t cd = hov ? pc_pre(0xd8ffffffu) : 0xff6a7486u;
        if (a) {
            if (bloq) pc_icone_cinza(s, a->ic32, x0 + 8, y + (h - 32) / 2, 200);
            else pc_icone(s, a->ic32, x0 + 8, y + (h - 32) / 2, 255);
            pc_texto(s, &fonte_ui_negrito, x0 + 50, y + 20, a->nome, ct);
            pc_texto_corte(s, &fonte_pequena, x0 + 50, y + 36, bloq ? bloq : a->desc, cd, W - x0 - 70);
        } else {
            pc_icone(s, &ic_sair_22, x0 + 13, y + (h - 22) / 2, 255);
            pc_texto(s, &fonte_ui_negrito, x0 + 50, y + 18, "Desligar…", ct);
            pc_texto(s, &fonte_pequena, x0 + 50, y + 32, "Desligar, reiniciar ou recarregar o Toca", cd);
        }
        y += h;
    }
    tela_suja_tudo(&tm);
}

static int altura_menu(void) { return CAB_H + 2 + ABA_H + N_ORDEM * ITEM_H + SEP_H + RODAPE_H + 10; }

static void executa_item(int i)
{
    menu_fecha();
    if (i >= 100 && i < 100 + n_apps) app_abre(&apps[i - 100]);
    else if (i < N_ORDEM) app_abre(app_por_id(ordem[i]));
    else sair_abre();
}

void menu_abre(void)
{
    if (aberto) return;
    popup_fecha();
    int h = altura_menu();
    tm.fundo = 0xfff4f6fau;
    if (tela_cria(&tm, T.x.raiz, 4, T.H - ALT_PAINEL - h - 4, MENU_W, h, 1, 1,
                  XM_BOTAO | XM_BOTAO_SOLTO | XM_MOVIMENTO | XM_EXPOSE | XM_TECLA) < 0) return;
    if (tm.prof == 32) {
        /* cantos arredondados de verdade: o ARGB já é transparente fora */
    } else if (T.x.shape_op) {
        /* até 5 linhas de canto x 2 (cima e baixo) + o miolo = 11 retângulos
           (era r[4*9]: estourava a pilha — crash 0x3a08bafa, 12/12/2026) */
        int16_t r[4 * 11]; int n = 0;
        for (int j = 0; j < 5; j++) {
            int in = j < 2 ? 4 - j * 2 : (j < 5 ? 1 : 0);
            if (!in) continue;
            r[4 * n] = in; r[4 * n + 1] = j; r[4 * n + 2] = MENU_W - 2 * in; r[4 * n + 3] = 1; n++;
            r[4 * n] = in; r[4 * n + 1] = h - 1 - j; r[4 * n + 2] = MENU_W - 2 * in; r[4 * n + 3] = 1; n++;
        }
        r[4 * n] = 0; r[4 * n + 1] = 5; r[4 * n + 2] = MENU_W; r[4 * n + 3] = h - 10; n++;
        xp_forma_retangulos(&T.x, tm.win, 0, r, n);
    }
    aberto = 1; hover = -1; sel_teclado = -1; hover_aba = -1; rol_apps = 0;
    desenha_menu();
    xp_mapeia(&T.x, tm.win);
    tela_envia(&tm);
    xp_agarra_ponteiro(&T.x, tm.win, XM_BOTAO | XM_BOTAO_SOLTO | XM_MOVIMENTO);
    xp_agarra_teclado(&T.x, tm.win);
    painel_redesenha();
}

void menu_fecha(void)
{
    if (!aberto) return;
    aberto = 0;
    xp_solta_ponteiro(&T.x);
    xp_solta_teclado(&T.x);
    tela_destroi(&tm);
    painel_redesenha();
}

static int aba_em(int x, int y)
{
    int x0 = FAIXA + 10, aw = (MENU_W - x0 - 10) / 2;
    if (y < CAB_H + 2 || y >= CAB_H + 2 + ABA_H || x < x0 || x >= x0 + 2 * aw) return -1;
    return (x - x0) / aw;
}

static int item_em(int x, int y)
{
    if (x < FAIXA || x >= MENU_W || y < CAB_H + 2 + ABA_H) return -1;
    if (aba == 1 && y >= ap_y0 && y < ap_y1) {
        for (int k = 0; k < ap_n; k++)
            if (y >= ap_y[k] && y < ap_y[k] + LIN_APP) return 100 + ap_app[k];
        return -1;
    }
    for (int i = aba == 1 ? N_ORDEM : 0; i < total_itens(); i++) {
        int h = i == N_ORDEM ? RODAPE_H : ITEM_H;
        if (y >= item_y[i] && y < item_y[i] + h) return i;
    }
    return -1;
}

int menu_evento(XEvento *e)
{
    if (!aberto) return 0;
    if (e->janela != tm.win) {
        /* com o agarre ativo, tudo vem para cá; só por segurança */
        return 0;
    }
    int h = tm.s->h;
    switch (e->tipo) {
    case XE_EXPOSE:
        tela_expose(&tm, e->x, e->y, e->w, e->h);
        break;
    case XE_MOVIMENTO: {
        int i = item_em(e->x, e->y), a = aba_em(e->x, e->y);
        if (i != hover || a != hover_aba) { hover = i; hover_aba = a; sel_teclado = -1; desenha_menu(); tela_envia(&tm); }
        break;
    }
    case XE_BOTAO:
        if ((e->det == 4 || e->det == 5) && aba == 1) {
            rol_apps += e->det == 5 ? 60 : -60;
            int max = ap_total - (ap_y1 - ap_y0);
            if (rol_apps > max) rol_apps = max;
            if (rol_apps < 0) rol_apps = 0;
            hover = item_em(e->x, e->y);
            desenha_menu(); tela_envia(&tm);
            break;
        }
        if (aba_em(e->x, e->y) >= 0 && e->det == 1) {
            aba = aba_em(e->x, e->y); rol_apps = 0; hover = -1;
            desenha_menu(); tela_envia(&tm);
            break;
        }
        if (e->x < 0 || e->y < 0 || e->x >= MENU_W || e->y >= h) {
            /* clique fora: fecha (no botão do Pytin, só fecha) */
            menu_fecha();
        }
        break;
    case XE_BOTAO_SOLTO: {
        if (e->det != 1) break;
        int i = item_em(e->x, e->y);
        if (i >= 0) executa_item(i);
        break;
    }
    case XE_TECLA: {
        uint32_t ks = xp_keysym(&T.x, e->det, 0);
        if (ks == 0xff1b) menu_fecha();                  /* Esc */
        else if (ks == 0xff54) { sel_teclado = (sel_teclado + 1) % total_itens(); hover = -1; desenha_menu(); tela_envia(&tm); }
        else if (ks == 0xff52) { sel_teclado = sel_teclado <= 0 ? total_itens() - 1 : sel_teclado - 1; hover = -1; desenha_menu(); tela_envia(&tm); }
        else if ((ks == 0xff0d || ks == 0xff8d) && (sel_teclado >= 0 || hover >= 0)) executa_item(sel_teclado >= 0 ? sel_teclado : hover);
        break;
    }
    default:
        break;
    }
    return 1;
}

/* ================================================================ pop-up */
static Tela tp;
static int p_aberto, p_hover = -1, p_n;
static long p_t0;
static ItemPopup p_itens[24];
#define P_ITEM 28
#define P_SEP 9

static int p_y(int i)
{
    int y = 5;
    for (int k = 0; k < i; k++) y += p_itens[k].separador ? P_SEP : P_ITEM;
    return y;
}

static void desenha_popup(void)
{
    Sup *s = tp.s;
    int W = s->w, H = s->h;
    const Destaque *d = &destaques[T.cfg.destaque];
    sup_limpa(s, 0);
    pc_arredondado(s, 0, 0, W, H, 6, pc_pre(0xf4f7f9fcu), pc_pre(0xf4e8edf3u));
    pc_contorno_arred(s, 0, 0, W, H, 6, pc_pre(0x70283040u));
    for (int i = 0; i < p_n; i++) {
        int y = p_y(i);
        if (p_itens[i].separador) { pc_linha_h(s, 10, y + P_SEP / 2, W - 20, pc_pre(0x30283040u)); continue; }
        int hov = i == p_hover && p_itens[i].acao;
        if (hov) {
            pc_arredondado(s, 4, y, W - 8, P_ITEM, 5, d->c1, d->c2);
            pc_arredondado(s, 5, y + 1, W - 10, P_ITEM / 2, 4, pc_pre(0x50ffffffu), pc_pre(0x10ffffffu));
        }
        if (p_itens[i].ic) pc_icone(s, p_itens[i].ic, 12, y + (P_ITEM - 16) / 2, 255);
        pc_texto_corte(s, &fonte_ui, 36, y + 18, p_itens[i].rotulo, hov ? 0xffffffffu : 0xff222a38u, W - 48);
    }
    tela_suja_tudo(&tp);
}

void popup_abre(int x, int y, const ItemPopup *itens, int n)
{
    popup_fecha();
    if (aberto) menu_fecha();
    if (n > 24) n = 24;
    memcpy(p_itens, itens, sizeof(ItemPopup) * n);
    p_n = n; p_hover = -1;
    int w = 180;
    for (int i = 0; i < n; i++)
        if (itens[i].rotulo) { int lw = pc_largura(&fonte_ui, itens[i].rotulo) + 60; if (lw > w) w = lw; }
    if (w > 420) w = 420;
    int h = p_y(n) + 5;
    if (x + w > T.W) x = T.W - w - 2;
    if (y + h > T.H - ALT_PAINEL && y >= T.H - ALT_PAINEL) y = T.H - ALT_PAINEL - h - 2;
    else if (y + h > T.H - ALT_PAINEL) y = y - h;
    if (y < 0) y = 0;
    tp.fundo = 0xfff4f7f9u;
    if (tela_cria(&tp, T.x.raiz, x, y, w, h, 1, 1, XM_BOTAO | XM_BOTAO_SOLTO | XM_MOVIMENTO | XM_EXPOSE | XM_TECLA) < 0)
        return;
    p_aberto = 1;
    p_t0 = agora_ms();
    desenha_popup();
    xp_mapeia(&T.x, tp.win);
    tela_envia(&tp);
    xp_agarra_ponteiro(&T.x, tp.win, XM_BOTAO | XM_BOTAO_SOLTO | XM_MOVIMENTO);
    xp_agarra_teclado(&T.x, tp.win);
}

void popup_fecha(void)
{
    if (!p_aberto) return;
    p_aberto = 0;
    xp_solta_ponteiro(&T.x);
    xp_solta_teclado(&T.x);
    tela_destroi(&tp);
}

static int p_item_em(int x, int y)
{
    if (x < 0 || x >= tp.s->w) return -1;
    for (int i = 0; i < p_n; i++) {
        int y0 = p_y(i), h = p_itens[i].separador ? P_SEP : P_ITEM;
        if (y >= y0 && y < y0 + h) return p_itens[i].separador ? -1 : i;
    }
    return -1;
}

int popup_evento(XEvento *e)
{
    if (!p_aberto || e->janela != tp.win) return 0;
    switch (e->tipo) {
    case XE_EXPOSE: tela_expose(&tp, e->x, e->y, e->w, e->h); break;
    case XE_MOVIMENTO: {
        int i = p_item_em(e->x, e->y);
        if (i != p_hover) { p_hover = i; desenha_popup(); tela_envia(&tp); }
        break;
    }
    case XE_BOTAO:
        if (e->x < 0 || e->y < 0 || e->x >= tp.s->w || e->y >= tp.s->h) popup_fecha();
        break;
    case XE_BOTAO_SOLTO: {
        /* o soltar do clique que abriu o menu não escolhe nada */
        if (agora_ms() - p_t0 < 300) break;
        int i = p_item_em(e->x, e->y);
        if (i >= 0 && e->y >= 0 && e->y < tp.s->h && p_itens[i].acao) {
            void (*acao)(int) = p_itens[i].acao;
            int arg = p_itens[i].arg;
            popup_fecha();
            acao(arg);
        }
        break;
    }
    case XE_TECLA:
        if (xp_keysym(&T.x, e->det, 0) == 0xff1b) popup_fecha();
        break;
    default: break;
    }
    return 1;
}
