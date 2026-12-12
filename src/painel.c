/* painel.c — painel inferior: botão do Pytin, atalhos, tarefas,
 * paginador das áreas de trabalho, sino de notificações e relógio. */
#include "toca.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { Z_NADA, Z_MENU, Z_ATALHO, Z_TAREFA, Z_AREA, Z_SINO, Z_RELOGIO };
typedef struct { int tipo, idx; Ret r; Cliente *c; } Zona;

static Tela tela;
static Zona zonas[64];
static int nz;
static int hover_z = -1;
static int ativo;
static long ultimo_relogio = -1;

static const char *atalhos[] = { "terminal", "config", "monitor" };
#define N_ATALHOS 3

XId painel_janela(void) { return ativo ? tela.win : 0; }

static int add_zona(int tipo, int idx, int x, int y, int w, int h, Cliente *c)
{
    if (nz >= 64) return -1;
    zonas[nz] = (Zona){ tipo, idx, { x, y, w, h }, c };
    return nz++;
}

static int eh_hover(int tipo, int idx)
{
    return hover_z >= 0 && hover_z < nz && zonas[hover_z].tipo == tipo && zonas[hover_z].idx == idx;
}

static void hora_texto(char *hora, int nh, char *data, int nd)
{
    time_t t = time(NULL);
    if (t < 946684800) {
        /* OvsbK sem RTC: time() conta desde o boot */
        long s = (long)t;
        if (T.cfg.segundos) snprintf(hora, nh, "%02ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
        else snprintf(hora, nh, "%02ld:%02ld", s / 3600, (s / 60) % 60);
        snprintf(data, nd, "desde o boot");
        return;
    }
    struct tm tm;
    gmtime_r(&t, &tm);
    static const char *dias[] = { "dom", "seg", "ter", "qua", "qui", "sex", "sáb" };
    static const char *meses[] = { "jan", "fev", "mar", "abr", "mai", "jun", "jul", "ago", "set", "out", "nov", "dez" };
    if (T.cfg.segundos) snprintf(hora, nh, "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
    else snprintf(hora, nh, "%02d:%02d", tm.tm_hour, tm.tm_min);
    snprintf(data, nd, "%s, %d %s", dias[tm.tm_wday], tm.tm_mday, meses[tm.tm_mon]);
}

static void desenha(void)
{
    Sup *s = tela.s;
    int W = s->w, H = s->h;
    nz = 0;
    sup_limpa(s, 0);
    /* vidro escuro com brilho em cima (estilo Plasma/Oxygen) */
    uint32_t a1 = T.cfg.transparencia ? 0xd0182030u : 0xff1e2636u;
    uint32_t a2 = T.cfg.transparencia ? 0xe80c1018u : 0xff10141cu;
    pc_degrade(s, 0, 0, W, H, pc_pre(a1), pc_pre(a2));
    pc_degrade(s, 0, 1, W, H / 2, pc_pre(0x22ffffffu), pc_pre(0x04ffffffu));
    pc_linha_h(s, 0, 0, W, pc_pre((cor_destaque(1) & 0xffffff) | 0x90000000u));

    /* botão do Pytin (menu de aplicativos) */
    int z = add_zona(Z_MENU, 0, 0, 0, 48, H, NULL);
    if (eh_hover(Z_MENU, 0) || menu_aberto())
        pc_brilho(s, 24, H / 2 + 2, 30, 22, pc_pre((cor_destaque(1) & 0xffffff) | 0xb0000000u));
    pc_icone(s, &ic_pytin_32, 8, (H - 32) / 2, 255);
    (void)z;
    pc_linha_v(s, 50, 8, H - 16, pc_pre(0x30ffffffu));

    /* atalhos rápidos */
    int x = 58;
    for (int i = 0; i < N_ATALHOS; i++) {
        const App *a = app_por_id(atalhos[i]);
        add_zona(Z_ATALHO, i, x, 4, 30, H - 8, NULL);
        if (eh_hover(Z_ATALHO, i)) pc_arredondado(s, x, 5, 30, H - 10, 6, pc_pre(0x40ffffffu), pc_pre(0x18ffffffu));
        if (a) pc_icone(s, a->ic22, x + 4, (H - 22) / 2, 255);
        x += 32;
    }
    pc_linha_v(s, x + 4, 8, H - 16, pc_pre(0x30ffffffu));
    int tx0 = x + 12;

    /* lado direito: relógio, sino, paginador */
    char hora[16], data[32];
    hora_texto(hora, sizeof hora, data, sizeof data);
    int rw = pc_largura(&fonte_pequena, data);
    int hw = pc_largura(&fonte_ui_negrito, hora);
    if (hw > rw) rw = hw;
    rw += 18;
    int rx = W - rw;
    add_zona(Z_RELOGIO, 0, rx, 0, rw, H, NULL);
    if (eh_hover(Z_RELOGIO, 0)) pc_arredondado(s, rx + 2, 4, rw - 6, H - 8, 6, pc_pre(0x30ffffffu), pc_pre(0x10ffffffu));
    pc_texto(s, &fonte_ui_negrito, rx + (rw - hw) / 2 - 2, 18, hora, 0xffffffffu);
    int dw = pc_largura(&fonte_pequena, data);
    pc_texto(s, &fonte_pequena, rx + (rw - dw) / 2 - 2, 32, data, pc_pre(0xc0dfe6f0u));

    int sx = rx - 36;
    add_zona(Z_SINO, 0, sx, 4, 32, H - 8, NULL);
    if (eh_hover(Z_SINO, 0)) pc_arredondado(s, sx, 5, 32, H - 10, 6, pc_pre(0x40ffffffu), pc_pre(0x18ffffffu));
    pc_icone(s, &ic_sino_22, sx + 5, (H - 22) / 2, T.cfg.notificacoes ? 255 : 110);
    int nn = notif_contagem();
    if (nn > 0) {
        char b[8]; snprintf(b, sizeof b, "%d", nn > 9 ? 9 : nn);
        pc_circulo(s, sx + 25, 11, 7, cor_destaque(0));
        pc_circulo(s, sx + 25, 11, 7, pc_pre(0x30ffffffu));
        pc_texto(s, &fonte_pequena, sx + 25 - pc_largura(&fonte_pequena, b) / 2, 15, b, 0xffffffffu);
    }

    int na = T.cfg.n_areas;
    int pw = 36, ph = 26, gap = 4;
    int px0 = sx - 8 - na * (pw + gap);
    for (int a = 0; a < na; a++) {
        int ax = px0 + a * (pw + gap), ay = (H - ph) / 2;
        add_zona(Z_AREA, a, ax, ay, pw, ph, NULL);
        uint32_t f1 = a == T.area ? ((cor_destaque(1) & 0xffffff) | 0xd0000000u) : 0x30ffffffu;
        uint32_t f2 = a == T.area ? ((cor_destaque(0) & 0xffffff) | 0xd0000000u) : 0x18ffffffu;
        if (eh_hover(Z_AREA, a) && a != T.area) { f1 = 0x50ffffffu; f2 = 0x30ffffffu; }
        pc_arredondado(s, ax, ay, pw, ph, 4, pc_pre(f1), pc_pre(f2));
        pc_contorno_arred(s, ax, ay, pw, ph, 4, pc_pre(0x50ffffffu));
        int tem = 0;
        for (Cliente *c = T.clientes; c; c = c->prox) {
            if (c->area != a || c->minimizada) continue;
            tem = 1;
            int mx = ax + 2 + c->x * (pw - 4) / T.W, my = ay + 2 + c->y * (ph - 4) / T.H;
            int mw = (c->w + 2 * BORDA) * (pw - 4) / T.W, mh = (c->h + ALT_TITULO) * (ph - 4) / T.H;
            if (mw < 3) mw = 3;
            if (mh < 3) mh = 3;
            pc_retangulo(s, mx, my, mw, mh, pc_pre(c == T.foco ? 0xe0ffffffu : 0x90ffffffu));
        }
        if (!tem) {
            char n[4]; snprintf(n, sizeof n, "%d", a + 1);
            pc_texto(s, &fonte_pequena, ax + (pw - pc_largura(&fonte_pequena, n)) / 2, ay + 17, n, pc_pre(0xb0ffffffu));
        }
    }
    int tx1 = px0 - 10;
    pc_linha_v(s, tx1 + 4, 8, H - 16, pc_pre(0x30ffffffu));

    /* barra de tarefas: janelas da área atual */
    int n = 0;
    for (Cliente *c = T.clientes; c; c = c->prox) if (c->area == T.area) n++;
    if (n > 0) {
        int bw = (tx1 - tx0) / n;
        if (bw > 200) bw = 200;
        /* ordem estável: pela ordem de criação (fim da lista = mais antigo) */
        Cliente *ord[64]; int k = 0;
        for (Cliente *c = T.clientes; c && k < 64; c = c->prox) if (c->area == T.area) ord[k++] = c;
        /* ordena pelo id da janela (estável entre trocas de foco) */
        for (int i = 1; i < k; i++)
            for (int j = i; j > 0 && ord[j - 1]->frame > ord[j]->frame; j--) {
                Cliente *t = ord[j]; ord[j] = ord[j - 1]; ord[j - 1] = t;
            }
        for (int i = 0; i < k; i++) {
            Cliente *c = ord[i];
            int bx = tx0 + i * bw, by = 5, bh = H - 10;
            add_zona(Z_TAREFA, i, bx, by, bw - 4, bh, c);
            int foco = (c == T.foco && !c->minimizada);
            if (foco)
                pc_arredondado(s, bx, by, bw - 4, bh, 6, cor_destaque(1) | 0, cor_destaque(0));
            else if (eh_hover(Z_TAREFA, i))
                pc_arredondado(s, bx, by, bw - 4, bh, 6, pc_pre(0x40ffffffu), pc_pre(0x20ffffffu));
            else
                pc_arredondado(s, bx, by, bw - 4, bh, 6, pc_pre(0x1effffffu), pc_pre(0x0cffffffu));
            if (foco) pc_arredondado(s, bx + 1, by + 1, bw - 6, bh / 2, 5, pc_pre(0x40ffffffu), pc_pre(0x08ffffffu));
            const Icone *ic = c->ic16 ? c->ic16 : &ic_janela_16;
            if (c->minimizada) pc_icone_cinza(s, ic, bx + 8, by + (bh - 16) / 2, 180);
            else pc_icone(s, ic, bx + 8, by + (bh - 16) / 2, 255);
            uint32_t ct = c->minimizada ? pc_pre(0x90ffffffu) : 0xffffffffu;
            pc_texto_corte(s, &fonte_ui, bx + 30, by + bh / 2 + 5, c->titulo, ct, bw - 44);
        }
    }
    tela_suja_tudo(&tela);
}

void painel_novo_fundo(void)
{
    if (!ativo) return;
    if (T.cfg.transparencia) tela_captura(&tela, T.fundo_pix, T.W, ALT_PAINEL);
    painel_redesenha();
}

void painel_redesenha(void)
{
    if (!ativo) return;
    desenha();
    tela_envia(&tela);
}

void painel_inicia(void)
{
    tela.fundo = 0xff10141cu;
    tela_cria(&tela, T.x.raiz, 0, T.H - ALT_PAINEL, T.W, ALT_PAINEL, 2, 1,
              XM_BOTAO | XM_BOTAO_SOLTO | XM_MOVIMENTO | XM_SAI | XM_EXPOSE);
    ativo = 1;
    desenha();
    xp_mapeia(&T.x, tela.win);
    tela_envia(&tela);
    xp_flush(&T.x);
}

static int zona_em(int x, int y)
{
    for (int i = 0; i < nz; i++) {
        Ret r = zonas[i].r;
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
    }
    return -1;
}

/* ---------------------------------------------------- lista de notificações */
static void nada(int a) { (void)a; }
static void abre_config(int a) { (void)a; app_abre(app_por_id("config")); }
static void liga_notif(int a)
{
    (void)a;
    T.cfg.notificacoes = !T.cfg.notificacoes;
    conf_grava(&T.cfg, CONF_ARQUIVO);
    painel_redesenha();
}

extern int notif_historico(const char **titulos, int max);

static void menu_sino(void)
{
    static const char *tit[8];
    static char linhas[8][96];
    ItemPopup it[12]; int n = 0;
    int k = notif_historico(tit, 6);
    if (!k) it[n++] = (ItemPopup){ "Nenhuma notificação por enquanto", &ic_sino_16, nada, 0, 0 };
    for (int i = 0; i < k; i++) {
        snprintf(linhas[i], sizeof linhas[i], "%s", tit[i]);
        it[n++] = (ItemPopup){ linhas[i], &ic_sino_16, nada, 0, 0 };
    }
    it[n++] = (ItemPopup){ NULL, NULL, NULL, 0, 1 };
    it[n++] = (ItemPopup){ T.cfg.notificacoes ? "Silenciar notificações" : "Ativar notificações", &ic_sino_16, liga_notif, 0, 0 };
    it[n++] = (ItemPopup){ "Configurar…", &ic_config_16, abre_config, 0, 0 };
    popup_abre(T.W - 300, T.H - ALT_PAINEL, it, n);
}

int painel_evento(XEvento *e)
{
    if (!ativo || e->janela != tela.win) return 0;
    switch (e->tipo) {
    case XE_EXPOSE:
        tela_expose(&tela, e->x, e->y, e->w, e->h);
        break;
    case XE_MOVIMENTO: {
        int z = zona_em(e->x, e->y);
        if (z != hover_z) { hover_z = z; painel_redesenha(); }
        break;
    }
    case XE_SAI:
        if (hover_z != -1) { hover_z = -1; painel_redesenha(); }
        break;
    case XE_BOTAO: {
        int z = zona_em(e->x, e->y);
        if (z < 0) break;
        Zona zz = zonas[z];
        if (zz.tipo == Z_MENU && e->det == 1) { if (menu_aberto()) menu_fecha(); else menu_abre(); }
        else if (zz.tipo == Z_ATALHO && e->det == 1) app_abre(app_por_id(atalhos[zz.idx]));
        else if (zz.tipo == Z_AREA && e->det == 1) wm_muda_area(zz.idx);
        else if (zz.tipo == Z_SINO) menu_sino();
        else if (zz.tipo == Z_RELOGIO && e->det == 1) {
            T.cfg.segundos = !T.cfg.segundos;
            conf_grava(&T.cfg, CONF_ARQUIVO);
            painel_redesenha();
        } else if (zz.tipo == Z_TAREFA && zz.c && wm_por_janela(zz.c->win) == zz.c) {
            Cliente *c = zz.c;
            if (e->det == 3) wm_menu_janela(c, e->rx, T.H - ALT_PAINEL);
            else if (e->det == 2) wm_fecha(c);
            else if (c == T.foco && !c->minimizada) wm_minimiza(c);
            else wm_restaura(c);
        } else if (e->det == 4 || e->det == 5) {
            /* rodinha no painel troca de área, como no KDE */
            int a = T.area + (e->det == 5 ? 1 : -1);
            if (a >= 0 && a < T.cfg.n_areas) wm_muda_area(a);
        }
        break;
    }
    default:
        break;
    }
    return 1;
}

void painel_tick(void)
{
    long s = (long)time(NULL);
    long chave = T.cfg.segundos ? s : s / 60;
    if (chave != ultimo_relogio) { ultimo_relogio = chave; painel_redesenha(); }
}
