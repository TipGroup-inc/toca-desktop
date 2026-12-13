/* imagens.c — Toca Imagens: visualizador (PNG, PPM/PGM/PBM, BMP).
 *
 * Zoom (ajustar à janela, 100%, mais/menos e rodinha), rotação de 90°,
 * anterior/próxima entre as imagens da mesma pasta e fundo xadrez para a
 * transparência. Arraste um arquivo do Toca Arquivos para cá para abrir.
 */
#include "../toca.h"
#include "../fs.h"
#include "../img.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    char caminho[256];
    Sup *img;
    char erro[200];
    int zoom;                   /* em %; 0 = ajustar à janela */
    char lista[64][96];
    int n, atual;
} Img;

static Interno *I_in;
static Img *I;

static void lista_pasta(void)
{
    I->n = 0; I->atual = -1;
    char d[256]; snprintf(d, sizeof d, "%s", I->caminho); fs_pai(d);
    Entrada *e; int n = fs_lista(d, &e);
    if (n < 0) return;
    for (int i = 0; i < n && I->n < 64; i++) {
        if (e[i].dir || !img_eh_imagem(e[i].nome)) continue;
        snprintf(I->lista[I->n], sizeof I->lista[0], "%s", e[i].nome);
        if (!strcmp(e[i].nome, fs_nome(I->caminho))) I->atual = I->n;
        I->n++;
    }
    free(e);
}

static void carrega(const char *p)
{
    sup_libera(I->img);
    I->img = NULL;
    snprintf(I->caminho, sizeof I->caminho, "%s", p);
    I->img = img_carrega(p, I->erro, sizeof I->erro);
    I->zoom = 0;
    lista_pasta();
    char t[300]; snprintf(t, sizeof t, "%s — Imagens", fs_nome(p));
    interno_titulo(I_in, t);
    if (I->img) LOG("imagens: abriu %s (%dx%d)\n", p, I->img->w, I->img->h);
    else LOG("imagens: erro ao abrir %s: %s\n", p, I->erro);
}

static void vizinha(int d)
{
    if (I->n < 2 || I->atual < 0) return;
    int i = (I->atual + d + I->n) % I->n;
    char dir[256]; snprintf(dir, sizeof dir, "%s", I->caminho); fs_pai(dir);
    char p[512]; fs_junta(p, sizeof p, dir, I->lista[i]);
    carrega(p);
}

static void gira(int horario)
{
    if (!I->img) return;
    Sup *o = I->img, *n = sup_nova(o->h, o->w);
    if (!n) return;
    for (int y = 0; y < o->h; y++)
        for (int x = 0; x < o->w; x++) {
            int nx = horario ? o->h - 1 - y : y, ny = horario ? x : o->w - 1 - x;
            n->px[(size_t)ny * n->w + nx] = o->px[(size_t)y * o->w + x];
        }
    sup_libera(o);
    I->img = n;
}

static void resp_abrir(Interno *in, int ok, const char *p) { (void)in; if (ok) carrega(p); }

static void quadro(Interno *in, Ui *ui)
{
    (void)in;
    Sup *s = ui->s;
    int W = s->w, H = s->h;
    ui_fundo(ui);
    pc_degrade(s, 0, 0, W, 40, 0xfffbfcfdu, 0xffe6ebf1u);
    pc_linha_h(s, 0, 40, W, 0xffd0d6de);
    int x = 6;
    if (ui_botao(ui, x, 5, 70, 30, "Abrir…", NULL)) {
        char d[256]; snprintf(d, sizeof d, "%s", I->caminho[0] ? I->caminho : "/share/x"); fs_pai(d);
        dlg_arquivo(I_in, 0, d, NULL, "png,ppm,pgm,pbm,bmp", resp_abrir);
    }
    x += 80;
    if (ui_botao(ui, x, 5, 30, 30, "<", NULL)) vizinha(-1);
    x += 32;
    if (ui_botao(ui, x, 5, 30, 30, ">", NULL)) vizinha(1);
    x += 40;
    if (ui_botao(ui, x, 5, 70, 30, "Ajustar", NULL)) I->zoom = 0;
    x += 72;
    if (ui_botao(ui, x, 5, 54, 30, "100%", NULL)) I->zoom = 100;
    x += 56;
    if (ui_botao(ui, x, 5, 30, 30, "-", NULL)) I->zoom = (I->zoom ? I->zoom : 100) * 2 / 3;
    x += 32;
    if (ui_botao(ui, x, 5, 30, 30, "+", NULL)) I->zoom = (I->zoom ? I->zoom : 100) * 3 / 2;
    x += 40;
    if (ui_botao(ui, x, 5, 86, 30, "Girar esq.", NULL)) gira(0);
    x += 88;
    if (ui_botao(ui, x, 5, 86, 30, "Girar dir.", NULL)) gira(1);
    if (I->zoom && I->zoom < 5) I->zoom = 5;
    if (I->zoom > 1600) I->zoom = 1600;
    /* área da imagem: xadrez + imagem escalada (vizinho mais próximo) */
    int ay = 41, ah = H - 41 - 24;
    pc_retangulo(s, 0, ay, W, ah, 0xff2a3040u);
    if (I->img) {
        Sup *im = I->img;
        int z = I->zoom;
        if (!z) {
            z = (W - 20) * 100 / im->w;
            int zh = (ah - 20) * 100 / im->h;
            if (zh < z) z = zh;
            if (z > 100) z = 100;
            if (z < 1) z = 1;
        }
        if (!ui->bloqueado && ui->roda && ui_dentro(ui, 0, ay, W, ah)) {
            I->zoom = z * (ui->roda < 0 ? 5 : 4) / (ui->roda < 0 ? 4 : 5);
            z = I->zoom;
        }
        int dw = im->w * z / 100, dh = im->h * z / 100;
        int ox = (W - dw) / 2, oy = ay + (ah - dh) / 2;
        int x0 = ox < 0 ? 0 : ox, y0 = oy < ay ? ay : oy;
        int x1 = ox + dw > W ? W : ox + dw, y1 = oy + dh > ay + ah ? ay + ah : oy + dh;
        for (int yy = y0; yy < y1; yy++) {
            int sy = (yy - oy) * 100 / z;
            if (sy >= im->h) sy = im->h - 1;
            uint32_t *l = s->px + (size_t)yy * W;
            for (int xx = x0; xx < x1; xx++) {
                int sx = (xx - ox) * 100 / z;
                if (sx >= im->w) sx = im->w - 1;
                uint32_t xadrez = (((xx >> 3) ^ (yy >> 3)) & 1) ? 0xffcfd4dau : 0xffeef1f4u;
                l[xx] = pc_sobre(xadrez, im->px[(size_t)sy * im->w + sx]);
            }
        }
        char st[300];
        snprintf(st, sizeof st, "%s · %d × %d · %d%%%s · %d de %d nesta pasta", fs_nome(I->caminho), im->w, im->h, z,
                 I->zoom ? "" : " (ajustado)", I->atual + 1, I->n);
        pc_texto_corte(s, &fonte_pequena, 10, H - 8, st, ui_cor_suave(), W - 20);
    } else {
        const char *m = I->erro[0] ? I->erro : "Abra uma imagem (PNG, PPM, PGM, PBM ou BMP) ou arraste uma para cá.";
        int tw = pc_largura(&fonte_ui, m);
        pc_texto(s, &fonte_ui, (W - tw) / 2, ay + ah / 2, m, 0xffdfe4eau);
    }
    if (!ui->bloqueado && !ui->foco_texto) {
        if (ui->ks == UI_TECLA_DIR || ui->ks == ' ') vizinha(1);
        else if (ui->ks == UI_TECLA_ESQ || ui->ks == UI_TECLA_BS) vizinha(-1);
        else if (ui->ch == '+') I->zoom = (I->zoom ? I->zoom : 100) * 3 / 2;
        else if (ui->ch == '-') I->zoom = (I->zoom ? I->zoom : 100) * 2 / 3;
        else if (ui->ch == '0') I->zoom = 0;
        else if (ui->ch == '1') I->zoom = 100;
        else if (ui->ch == 'r') gira(1);
        else if (ui->ch == 'R') gira(0);
        else if (ui_atalho(ui, 4, 'c') && I->img) clip_imagem(I->img);
    }
}

static void fechando(Interno *in) { (void)in; if (I) { sup_libera(I->img); free(I); } I = NULL; I_in = NULL; }

static void soltar(Interno *in, int tipo, const char *dados, int x, int y)
{
    (void)in; (void)x; (void)y;
    if (tipo == DND_ARQUIVOS) carrega(dados);
}

static int janela(void)
{
    if (I_in && interno_cliente(I_in)) { wm_restaura(interno_cliente(I_in)); return 1; }
    Interno *in = interno_novo(app_por_id("imagens"), 760, 520);
    if (!in) return 0;
    I = calloc(1, sizeof *I);
    if (!I) return 0;
    I_in = in;
    in->estado = I;
    in->quadro = quadro;
    in->fechando = fechando;
    in->soltar = soltar;
    interno_mostra(in);
    return 1;
}

void imagens_abre(void)
{
    if (!janela()) return;
    if (!I->img && fs_existe("/share/wallpaper.png")) carrega("/share/wallpaper.png");
    interno_redesenha(I_in);
}

void imagens_abre_arquivo(const char *p)
{
    if (!janela()) return;
    carrega(p);
    interno_redesenha(I_in);
}
