/* paint.c — Toca Paint: desenho e pintura (inspirado no KolourPaint).
 *
 * Ferramentas: lápis, pincel, borracha, balde (preenchimento), linha,
 * retângulo, elipse (vazados ou cheios) e conta-gotas. Cores pela paleta
 * ou RGB, espessura, desfazer/refazer (16 passos), abrir PNG/PPM/BMP e
 * salvar PNG. Ctrl+C/Ctrl+V copiam e colam a imagem entre apps do Toca.
 * Lembrete do TipOS: só o /tmp grava, até 64 KB por arquivo — o PNG
 * compactado de um desenho de 400×300 costuma caber com folga.
 */
#include "../toca.h"
#include "../fs.h"
#include "../img.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { F_LAPIS, F_PINCEL, F_BORRACHA, F_BALDE, F_LINHA, F_RET, F_ELIPSE, F_GOTAS, N_FERR };
static const char *nomes_ferr[N_FERR] = { "Lápis", "Pincel", "Borracha", "Balde", "Linha", "Retângulo", "Elipse", "Conta-gotas" };
#define DESFAZER 16

typedef struct {
    Sup *tela;                  /* o desenho */
    Sup *base;                  /* cópia ao começar uma forma (prévia) */
    Sup *pilha[DESFAZER];       /* desfazer */
    int np;
    Sup *refaz[DESFAZER];
    int nr;
    int ferr, esp, cheio;
    uint32_t cor;
    int desenhando, x0, y0, ux, uy;
    char caminho[256];
    int mudou;
} Paint;

static Interno *P_in;
static Paint *P;

static Sup *copia(const Sup *s)
{
    Sup *c = sup_nova(s->w, s->h);
    if (c) memcpy(c->px, s->px, (size_t)s->w * s->h * 4);
    return c;
}

static void guarda(void)
{
    if (P->np == DESFAZER) { sup_libera(P->pilha[0]); memmove(P->pilha, P->pilha + 1, sizeof(Sup *) * (DESFAZER - 1)); P->np--; }
    P->pilha[P->np++] = copia(P->tela);
    for (int i = 0; i < P->nr; i++) sup_libera(P->refaz[i]);
    P->nr = 0;
    P->mudou = 1;
}

static void desfaz(void)
{
    if (!P->np) return;
    if (P->nr < DESFAZER) P->refaz[P->nr++] = P->tela; else sup_libera(P->tela);
    P->tela = P->pilha[--P->np];
}

static void refaz(void)
{
    if (!P->nr) return;
    if (P->np < DESFAZER) P->pilha[P->np++] = P->tela; else sup_libera(P->tela);
    P->tela = P->refaz[--P->nr];
}

static void novo(int w, int h)
{
    sup_libera(P->tela);
    P->tela = sup_nova(w, h);
    sup_limpa(P->tela, 0xffffffffu);
    for (int i = 0; i < P->np; i++) sup_libera(P->pilha[i]);
    for (int i = 0; i < P->nr; i++) sup_libera(P->refaz[i]);
    P->np = P->nr = 0;
    P->caminho[0] = 0;
    P->mudou = 0;
    interno_titulo(P_in, "Sem título — Paint");
}

/* ------------------------------------------------------------ desenho na tela */
static void ponto(int x, int y, uint32_t c, int r)
{
    Sup *s = P->tela;
    if (r <= 1) {
        if (x >= 0 && y >= 0 && x < s->w && y < s->h) s->px[(size_t)y * s->w + x] = c;
        return;
    }
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++)
            if (i * i + j * j <= r * r) {
                int xx = x + i, yy = y + j;
                if (xx >= 0 && yy >= 0 && xx < s->w && yy < s->h) s->px[(size_t)yy * s->w + xx] = c;
            }
}

static void reta(int x0, int y0, int x1, int y1, uint32_t c, int r)
{
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
        ponto(x0, y0, c, r);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}

static void retangulo(int x0, int y0, int x1, int y1, uint32_t c, int r, int cheio)
{
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    if (cheio) { for (int y = y0; y <= y1; y++) reta(x0, y, x1, y, c, 1); return; }
    reta(x0, y0, x1, y0, c, r); reta(x1, y0, x1, y1, c, r);
    reta(x1, y1, x0, y1, c, r); reta(x0, y1, x0, y0, c, r);
}

static void elipse(int x0, int y0, int x1, int y1, uint32_t c, int r, int cheio)
{
    float cx = (x0 + x1) / 2.0f, cy = (y0 + y1) / 2.0f, rx = fabsf((float)(x1 - x0)) / 2.0f, ry = fabsf((float)(y1 - y0)) / 2.0f;
    if (rx < 1 || ry < 1) { reta(x0, y0, x1, y1, c, r); return; }
    if (cheio) {
        for (int y = (int)(cy - ry); y <= (int)(cy + ry); y++) {
            float t = (y - cy) / ry, k = 1 - t * t;
            if (k < 0) continue;
            int hw = (int)(rx * sqrtf(k));
            reta((int)cx - hw, y, (int)cx + hw, y, c, 1);
        }
        return;
    }
    int passos = (int)((rx + ry) * 4) + 16, px = 0, py = 0;
    for (int i = 0; i <= passos; i++) {
        float a = i * 2 * (float)M_PI / passos;
        int x = (int)(cx + rx * cosf(a)), y = (int)(cy + ry * sinf(a));
        if (i) reta(px, py, x, y, c, r);
        px = x; py = y;
    }
}

static void balde(int x, int y, uint32_t c)
{
    Sup *s = P->tela;
    if (x < 0 || y < 0 || x >= s->w || y >= s->h) return;
    uint32_t alvo = s->px[(size_t)y * s->w + x];
    if (alvo == c) return;
    int cap = s->w * s->h, n = 0;
    int *pilha = malloc(sizeof(int) * (size_t)cap);
    if (!pilha) return;
    pilha[n++] = y * s->w + x;
    while (n) {
        int p = pilha[--n], px = p % s->w, py = p / s->w;
        /* varre a linha para a esquerda e para a direita */
        int l = px, r = px;
        while (l > 0 && s->px[(size_t)py * s->w + l - 1] == alvo) l--;
        while (r < s->w - 1 && s->px[(size_t)py * s->w + r + 1] == alvo) r++;
        for (int i = l; i <= r; i++) {
            s->px[(size_t)py * s->w + i] = c;
            if (py > 0 && s->px[(size_t)(py - 1) * s->w + i] == alvo && n < cap) pilha[n++] = (py - 1) * s->w + i;
            if (py < s->h - 1 && s->px[(size_t)(py + 1) * s->w + i] == alvo && n < cap) pilha[n++] = (py + 1) * s->w + i;
        }
    }
    free(pilha);
}

/* ------------------------------------------------------------ arquivos */
static void titulo(void)
{
    char t[300];
    snprintf(t, sizeof t, "%s%s — Paint", P->mudou ? "*" : "", P->caminho[0] ? fs_nome(P->caminho) : "Sem título");
    interno_titulo(P_in, t);
}

static void abre(const char *p)
{
    char e[200];
    Sup *s = img_carrega(p, e, sizeof e);
    if (!s) { dlg_mensagem(P_in, "Abrir imagem", e); return; }
    novo(1, 1);
    sup_libera(P->tela);
    P->tela = s;
    snprintf(P->caminho, sizeof P->caminho, "%s", p);
    titulo();
    LOG("paint: abriu %s (%dx%d)\n", p, s->w, s->h);
}

static void salva_em(const char *destino)
{
    char p[256];
    snprintf(p, sizeof p, "%s", destino);
    if (strcasecmp(fs_ext(p), "png")) strncat(p, ".png", sizeof p - strlen(p) - 1);
    int r = img_salva_png(P->tela, p);
    if (r < 0) {
        char m[400];
        uint8_t *d; long n = img_png(P->tela, &d);
        if (n > 0) free(d);
        snprintf(m, sizeof m, "Não consegui salvar %s.\n%s%s", p, fs_erro(r),
                 r == -27 ? "\nDica: diminua a imagem ou use menos detalhes." : "");
        if (r == -27) snprintf(m + strlen(m), sizeof m - strlen(m), "\nEste PNG ficaria com %ld bytes.", n);
        dlg_mensagem(P_in, "Salvar", m);
        return;
    }
    snprintf(P->caminho, sizeof P->caminho, "%s", p);
    P->mudou = 0;
    titulo();
    LOG("paint: salvou %s\n", p);
}

static void resp_salvar(Interno *in, int ok, const char *p) { (void)in; if (ok) salva_em(p); }
static void resp_abrir(Interno *in, int ok, const char *p) { (void)in; if (ok) abre(p); }
static void resp_novo(Interno *in, int ok, const char *t)
{
    (void)in;
    if (!ok) return;
    int w = 0, h = 0;
    if (sscanf(t, "%dx%d", &w, &h) != 2 && sscanf(t, "%d %d", &w, &h) != 2) { dlg_mensagem(P_in, "Novo", "Use o formato LARGURAxALTURA, por exemplo 400x300."); return; }
    if (w < 8 || h < 8 || w > 1024 || h > 768) { dlg_mensagem(P_in, "Novo", "Tamanho entre 8x8 e 1024x768."); return; }
    novo(w, h);
}

static void salvar(void)
{
    if (P->caminho[0] && fs_gravavel(P->caminho) && !strcasecmp(fs_ext(P->caminho), "png")) salva_em(P->caminho);
    else dlg_arquivo(P_in, 1, "/tmp", P->caminho[0] ? fs_nome(P->caminho) : "desenho.png", "png", resp_salvar);
}

/* ------------------------------------------------------------ tela */
static void quadro(Interno *in, Ui *ui)
{
    (void)in;
    Sup *s = ui->s;
    int W = s->w, H = s->h;
    ui_fundo(ui);
    pc_degrade(s, 0, 0, W, 40, 0xfffbfcfdu, 0xffe6ebf1u);
    pc_linha_h(s, 0, 40, W, 0xffd0d6de);
    int x = 6;
    if (ui_botao(ui, x, 5, 56, 30, "Novo", NULL)) dlg_texto(P_in, "Novo desenho", "Tamanho (largura x altura):", "400x300", resp_novo);
    x += 60;
    if (ui_botao(ui, x, 5, 64, 30, "Abrir…", NULL)) dlg_arquivo(P_in, 0, "/tmp", NULL, "png,ppm,pgm,pbm,bmp", resp_abrir);
    x += 68;
    if (ui_botao(ui, x, 5, 64, 30, "Salvar", NULL)) salvar();
    x += 74;
    if (ui_botao(ui, x, 5, 80, 30, "Desfazer", NULL)) desfaz();
    x += 84;
    if (ui_botao(ui, x, 5, 72, 30, "Refazer", NULL)) refaz();
    /* caixa de ferramentas */
    int px = 6, py = 50;
    pc_texto(s, &fonte_pequena, px, py + 8, "FERRAMENTAS", ui_cor_suave());
    for (int i = 0; i < N_FERR; i++) {
        int bx = px + (i % 2) * 84, by = py + 16 + (i / 2) * 32;
        if (P->ferr == i) ui_botao_forte(ui, bx, by, 80, 28, nomes_ferr[i]);
        else if (ui_botao(ui, bx, by, 80, 28, nomes_ferr[i], NULL)) P->ferr = i;
    }
    py += 16 + 4 * 32 + 6;
    ui_caixa(ui, px, py, "Forma cheia", &P->cheio);
    py += 26;
    char e[32]; snprintf(e, sizeof e, "Espessura: %d", P->esp);
    pc_texto(s, &fonte_pequena, px, py + 10, e, ui_cor_texto());
    ui_deslizador(ui, px + 4, py + 16, 150, &P->esp, 1, 20);
    py += 44;
    pc_texto(s, &fonte_pequena, px, py + 8, "COR", ui_cor_suave());
    ui_cores(ui, px, py + 16, &P->cor);
    /* área de desenho: escala para caber (só reduz) */
    int ax = 180, ay = 48, aw = W - ax - 8, ah = H - ay - 30;
    pc_retangulo(s, ax, ay, aw, ah, 0xff8a94a3u);
    Sup *t = P->tela;
    int z = 100;
    if (t->w > aw - 8 || t->h > ah - 8) {
        z = (aw - 8) * 100 / t->w;
        int zh = (ah - 8) * 100 / t->h;
        if (zh < z) z = zh;
        if (z < 5) z = 5;
    }
    int dw = t->w * z / 100, dh = t->h * z / 100, ox = ax + (aw - dw) / 2, oy = ay + (ah - dh) / 2;
    pc_sombra(s, ox, oy, dw, dh, 8, 2, 90);
    for (int yy = 0; yy < dh; yy++) {
        uint32_t *l = s->px + (size_t)(oy + yy) * W + ox;
        const uint32_t *src = t->px + (size_t)(yy * 100 / z) * t->w;
        for (int xx = 0; xx < dw; xx++) {
            uint32_t xadrez = (((xx >> 3) ^ (yy >> 3)) & 1) ? 0xffd8dce2u : 0xfff4f6f8u;
            l[xx] = pc_sobre(xadrez, src[xx * 100 / z]);
        }
    }
    /* interação com o desenho */
    int cx = (ui->mx - ox) * 100 / z, cy = (ui->my - oy) * 100 / z;
    int dentro = !ui->bloqueado && ui_dentro(ui, ox, oy, dw, dh);
    int id = ui_id(ui);
    if (dentro) ui->quente = id;
    uint32_t cor = P->ferr == F_BORRACHA ? 0xffffffffu : P->cor;
    int r = P->ferr == F_LAPIS ? 1 : P->esp;
    if (dentro && ui->apertou == 1) {
        ui->ativo = id;
        if (P->ferr == F_GOTAS) {
            P->cor = t->px[(size_t)cy * t->w + cx] | 0xff000000u;
        } else if (P->ferr == F_BALDE) {
            guarda(); balde(cx, cy, cor); titulo();
        } else {
            guarda();
            P->desenhando = 1; P->x0 = P->ux = cx; P->y0 = P->uy = cy;
            sup_libera(P->base);
            P->base = copia(P->tela);
            if (P->ferr <= F_BORRACHA) ponto(cx, cy, cor, r);
        }
    }
    if (P->desenhando && ui->ativo == id) {
        if (P->ferr <= F_BORRACHA) {
            if (cx != P->ux || cy != P->uy) { reta(P->ux, P->uy, cx, cy, cor, r); P->ux = cx; P->uy = cy; }
        } else if (P->base) {
            memcpy(P->tela->px, P->base->px, (size_t)t->w * t->h * 4);
            if (P->ferr == F_LINHA) reta(P->x0, P->y0, cx, cy, cor, r);
            else if (P->ferr == F_RET) retangulo(P->x0, P->y0, cx, cy, cor, r, P->cheio);
            else if (P->ferr == F_ELIPSE) elipse(P->x0, P->y0, cx, cy, cor, r, P->cheio);
        }
        if (ui->soltou == 1) { P->desenhando = 0; ui->ativo = 0; titulo(); }
    }
    /* atalhos */
    if (!ui->bloqueado && !ui->foco_texto) {
        if (ui_atalho(ui, 4, 'z')) desfaz();
        else if (ui_atalho(ui, 4, 'y')) refaz();
        else if (ui_atalho(ui, 4, 's')) salvar();
        else if (ui_atalho(ui, 4, 'c')) clip_imagem(P->tela);
        else if (ui_atalho(ui, 4, 'v') && clip_pega_imagem()) {
            const Sup *c = clip_pega_imagem();
            guarda();
            for (int yy = 0; yy < c->h && yy < t->h; yy++)
                for (int xx = 0; xx < c->w && xx < t->w; xx++)
                    t->px[(size_t)yy * t->w + xx] = pc_sobre(t->px[(size_t)yy * t->w + xx], c->px[(size_t)yy * c->w + xx]);
            titulo();
        }
    }
    char st[200];
    snprintf(st, sizeof st, "%d × %d · %d%% · %s%s", t->w, t->h, z, nomes_ferr[P->ferr],
             dentro ? "" : " · salvar grava PNG no /tmp (até 64 KB)");
    if (dentro) snprintf(st + strlen(st), sizeof st - strlen(st), " · (%d, %d)", cx, cy);
    pc_texto_corte(s, &fonte_pequena, ax, H - 10, st, ui_cor_suave(), W - ax - 10);
    ui->precisa_tick = 0;
}

static void fechando(Interno *in)
{
    (void)in;
    if (P) {
        sup_libera(P->tela); sup_libera(P->base);
        for (int i = 0; i < P->np; i++) sup_libera(P->pilha[i]);
        for (int i = 0; i < P->nr; i++) sup_libera(P->refaz[i]);
        free(P);
    }
    P = NULL; P_in = NULL;
}

static void soltar(Interno *in, int tipo, const char *dados, int x, int y)
{
    (void)in; (void)x; (void)y;
    if (tipo == DND_ARQUIVOS && img_eh_imagem(dados)) abre(dados);
}

static int janela(void)
{
    if (P_in && interno_cliente(P_in)) { wm_restaura(interno_cliente(P_in)); return 1; }
    Interno *in = interno_novo(app_por_id("paint"), 760, 520);
    if (!in) return 0;
    P = calloc(1, sizeof *P);
    if (!P) return 0;
    P_in = in;
    P->esp = 4;
    P->cor = 0xff2b74d6u;
    in->estado = P;
    in->quadro = quadro;
    in->fechando = fechando;
    in->soltar = soltar;
    novo(400, 300);
    interno_mostra(in);
    return 1;
}

void paint_abre(void) { janela(); }

void paint_abre_arquivo(const char *p)
{
    if (!janela()) return;
    abre(p);
    interno_redesenha(P_in);
}
