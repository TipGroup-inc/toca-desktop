/* fundo.c — papel de parede procedural e ícones da área de trabalho.
 *
 * O papel é calculado pixel a pixel (sem imagem gigante na memória: a
 * arena do OvsbK é pequena) e vai para um pixmap que vira o fundo da
 * janela raiz. Assim o servidor X repinta sozinho quando algo se move.
 */
#include "toca.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *app; const char *rotulo; } IconeMesa;
static const IconeMesa mesa[] = {
    { "monitor", "Meu computador" },
    { "terminal", "Terminal" },
    { "editor", "Editor de texto" },
    { "config", "Configurações" },
    { "sobre", "Sobre o TipOS" },
};
#define N_MESA ((int)(sizeof mesa / sizeof mesa[0]))
#define CEL_W 92
#define CEL_H 92
#define MESA_X 14
#define MESA_Y 14

static int selecionado = -1;

static uint32_t hash(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16;
    return x;
}

static uint32_t rgb(float r, float g, float b)
{
    int R = (int)(r + 0.5f), G = (int)(g + 0.5f), B = (int)(b + 0.5f);
    R = R < 0 ? 0 : R > 255 ? 255 : R;
    G = G < 0 ? 0 : G > 255 ? 255 : G;
    B = B < 0 ? 0 : B > 255 ? 255 : B;
    return 0xff000000u | (uint32_t)(R << 16) | (uint32_t)(G << 8) | (uint32_t)B;
}

/* Parte suave de cada papel (cara: exp/sin). É calculada numa grade de
   4x4 pixels e interpolada; os detalhes finos vêm por pixel depois. */
static uint32_t base_aurora(float x, float y)
{
    float W = (float)T.W, H = (float)T.H, t = y / H;
    float r = 10 + 10 * t, g = 24 + 40 * t, b = 58 + 40 * t;
    static const float cor[3][3] = { { 59, 227, 192 }, { 74, 163, 255 }, { 167, 123, 255 } };
    for (int k = 0; k < 3; k++) {
        float yc = H * (0.28f + 0.09f * k) + 46 * sinf(x * 0.0058f + k * 1.7f) + 18 * sinf(x * 0.017f + k);
        float d = (y - yc) / (34.0f + 10 * k);
        float i = expf(-d * d) * (0.45f + 0.35f * sinf(x * 0.0041f + k * 2.1f));
        if (y > yc) i *= expf(-(y - yc) / 140.0f) * 1.2f; /* cortina caindo */
        r += cor[k][0] * i * 0.55f; g += cor[k][1] * i * 0.55f; b += cor[k][2] * i * 0.55f;
    }
    /* brilho laranja no horizonte, cor da cenoura do Pytin */
    float dx = (x - W * 0.78f) / (W * 0.5f), dy = (y - H) / (H * 0.45f);
    float gl = expf(-(dx * dx + dy * dy) * 2.2f);
    r += 120 * gl; g += 60 * gl; b += 10 * gl;
    return rgb(r, g, b);
}

static uint32_t base_entardecer(float x, float y)
{
    float W = (float)T.W, H = (float)T.H, t = y / H;
    float r, g, b;
    if (t < 0.62f) {
        float u = t / 0.62f;
        r = 40 + (230 - 40) * u * u; g = 26 + (110 - 26) * u * u; b = 80 + (120 - 80) * u;
    } else {
        r = 255; g = 160; b = 90;
    }
    float sx = W * 0.68f, sy = H * 0.60f;
    float d = sqrtf((x - sx) * (x - sx) + (y - sy) * (y - sy));
    if (d < 62) { r = 255; g = 226; b = 150; }
    else { float gl = expf(-(d - 62) / 120.0f); r += 60 * gl; g += 50 * gl; b += 20 * gl; }
    float m1 = H * 0.66f + 30 * sinf(x * 0.006f) + 14 * sinf(x * 0.021f + 1);
    float m2 = H * 0.75f + 36 * sinf(x * 0.0045f + 2) + 10 * sinf(x * 0.03f);
    if (y > m1) { r = 92 - (y - m1) * 0.05f; g = 50; b = 104; }
    if (y > m2) { r = 46; g = 28; b = 68 - (y - m2) * 0.04f; }
    return rgb(r, g, b);
}

static float brilho_grade(float x, float y, float *g2o)
{
    float W = (float)T.W, H = (float)T.H;
    float d1x = (x - W * 0.3f) / 300.0f, d1y = (y - H * 0.35f) / 260.0f;
    float d2x = (x - W * 0.78f) / 260.0f, d2y = (y - H * 0.72f) / 220.0f;
    *g2o = expf(-(d2x * d2x + d2y * d2y));
    return expf(-(d1x * d1x + d1y * d1y));
}

static uint32_t base_grade(float x, float y)
{
    float H = (float)T.H, g2;
    float g1 = brilho_grade(x, y, &g2);
    float r = 13 + 8 * y / H, g = 20 + 14 * y / H, b = 34 + 24 * y / H;
    r += 30 * g1 + 110 * g2; g += 80 * g1 + 55 * g2; b += 150 * g1 + 10 * g2;
    return rgb(r, g, b);
}

static uint32_t base_papel(float x, float y)
{
    switch (T.cfg.papel) {
    case 1: return base_entardecer(x, y);
    case 2: return base_grade(x, y);
    default: return base_aurora(x, y);
    }
}

static int satura(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

/* Detalhes por pixel (baratos): estrelas, linhas da grade e um ruído
   de 1 nível que esconde as faixas do degradê. */
static uint32_t detalhe(int x, int y, uint32_t c)
{
    int r = (c >> 16) & 0xff, g = (c >> 8) & 0xff, b = c & 0xff;
    uint32_t h = hash((uint32_t)(x * 7919 + y * 104729));
    int n = (int)((h >> 8) & 3) - 1;
    if (T.cfg.papel == 0 && y < T.H * 0.55f && (h & 1023) == 0) {
        int e = 90 + (int)((h >> 24) % 120); r += e; g += e; b += e;
    }
    if (T.cfg.papel == 2 && (x % 32 == 0 || y % 32 == 0)) {
        int k = 10 + (b - 34) / 3;
        r += k / 2; g += k * 4 / 5; b += k;
        if (x % 32 == 0 && y % 32 == 0) { r += 60; g += 80; b += 90; }
    }
    return 0xff000000u | (uint32_t)(satura(r + n) << 16) | (uint32_t)(satura(g + n) << 8) | (uint32_t)satura(b + n);
}

uint32_t fundo_pixel(int x, int y) { return detalhe(x, y, base_papel((float)x, (float)y)); }

/* Preenche uma faixa (largura toda da tela) com o papel: grade 4x4 + bilinear. */
static void papel_faixa(uint32_t *dst, int y0, int h)
{
    int gw = T.W / 4 + 2;
    int gy0 = y0 / 4, gy1 = (y0 + h - 1) / 4 + 1;
    int gh = gy1 - gy0 + 1;
    uint32_t *g = malloc(sizeof(uint32_t) * gw * gh);
    if (!g) {
        for (int j = 0; j < h; j++)
            for (int i = 0; i < T.W; i++) dst[j * T.W + i] = fundo_pixel(i, y0 + j);
        return;
    }
    for (int j = 0; j < gh; j++)
        for (int i = 0; i < gw; i++) g[j * gw + i] = base_papel((float)(i * 4), (float)((gy0 + j) * 4));
    for (int j = 0; j < h; j++) {
        int y = y0 + j, gj = y / 4 - gy0, fy = y & 3;
        for (int i = 0; i < T.W; i++) {
            int gi = i / 4, fx = i & 3;
            uint32_t a = g[gj * gw + gi], b = g[gj * gw + gi + 1];
            uint32_t c = g[(gj + 1) * gw + gi], d = g[(gj + 1) * gw + gi + 1];
            uint32_t out = 0xff000000u;
            for (int sh = 0; sh <= 16; sh += 8) {
                int ca = (a >> sh) & 0xff, cb = (b >> sh) & 0xff, cc = (c >> sh) & 0xff, cd = (d >> sh) & 0xff;
                int top = ca * (4 - fx) + cb * fx, bot = cc * (4 - fx) + cd * fx;
                int v = (top * (4 - fy) + bot * fy) >> 4;
                out |= (uint32_t)v << sh;
            }
            dst[j * T.W + i] = detalhe(i, y, out);
        }
    }
    free(g);
}

static void desenha_icone_mesa(Sup *s, int k, int oy)
{
    const App *a = app_por_id(mesa[k].app);
    int x = MESA_X, y = MESA_Y + k * CEL_H - oy;
    if (k == selecionado) {
        pc_arredondado(s, x + 2, y + 2, CEL_W - 4, CEL_H - 4, 8, pc_pre(0x55ffffffu), pc_pre(0x30ffffffu));
        pc_contorno_arred(s, x + 2, y + 2, CEL_W - 4, CEL_H - 4, 8, pc_pre(0x90ffffffu));
    }
    if (a) pc_icone(s, a->ic48, x + (CEL_W - 48) / 2, y + 8, 255);
    /* rótulo em até duas linhas, centralizado, com sombra */
    const char *txt = mesa[k].rotulo;
    int lw = pc_largura(&fonte_ui, txt);
    int base = y + 72;
    if (lw <= CEL_W - 6) {
        pc_texto_sombra(s, &fonte_ui, x + (CEL_W - lw) / 2, base, txt, 0xffffffffu, pc_pre(0xc0000000u));
    } else {
        char l1[64]; const char *sp = strchr(txt, ' ');
        int n = sp ? (int)(sp - txt) : (int)strlen(txt);
        if (n > 63) n = 63;
        memcpy(l1, txt, n); l1[n] = 0;
        const char *l2 = sp ? sp + 1 : "";
        int w1 = pc_largura(&fonte_ui, l1), w2 = pc_largura(&fonte_ui, l2);
        pc_texto_sombra(s, &fonte_ui, x + (CEL_W - w1) / 2, base, l1, 0xffffffffu, pc_pre(0xc0000000u));
        pc_texto_sombra(s, &fonte_ui, x + (CEL_W - w2) / 2, base + 15, l2, 0xffffffffu, pc_pre(0xc0000000u));
    }
}

static void desenha_extras(Sup *s, int oy)
{
    /* Pytin + marca no canto de baixo */
    int mx = T.W - 196, my = T.H - ALT_PAINEL - 206 - oy;
    pc_sombra(s, mx + 30, my + 140, 110, 16, 18, 0, 70);
    pc_icone(s, &ic_pytin_160, mx, my, 255);
    int lw = pc_largura(&fonte_grande, "TipOS");
    pc_texto_sombra(s, &fonte_grande, mx - lw - 10, my + 128, "TipOS", pc_pre(0xf0ffffffu), pc_pre(0x80000000u));
    const char *sub = "Toca Desktop " TOCA_VERSAO;
    int sw = pc_largura(&fonte_ui, sub);
    pc_texto_sombra(s, &fonte_ui, mx - sw - 12, my + 150, sub, pc_pre(0xd0ffffffu), pc_pre(0x80000000u));
    for (int k = 0; k < N_MESA; k++) desenha_icone_mesa(s, k, oy);
}

static long t_calc, t_envio;

static void sobe_faixa(int x, int y, int w, int h)
{
    long t0 = agora_ms();
    /* faixa com a largura da tela, para os extras usarem coordenadas de tela */
    Sup *t = sup_nova(T.W, h);
    if (!t) return;
    papel_faixa(t->px, y, h);
    pc_recorte(t, x, 0, w, h);
    desenha_extras(t, y);
    long t1 = agora_ms();
    xp_imagem(&T.x, T.fundo_pix, T.gc, 24, x, y, w, h, t->px + x, T.W);
    xp_flush(&T.x);
    t_calc += t1 - t0;
    t_envio += agora_ms() - t1;
    sup_libera(t);
}

void fundo_desenha_tudo(void)
{
    if (!T.fundo_pix) T.fundo_pix = xp_cria_pixmap(&T.x, T.x.raiz, T.W, T.H, 24);
    long t0 = agora_ms();
    t_calc = t_envio = 0;
    for (int y = 0; y < T.H; y += 32) {
        int h = T.H - y < 32 ? T.H - y : 32;
        sobe_faixa(0, y, T.W, h);
        xp_flush(&T.x);
    }
    uint32_t v = T.fundo_pix;
    xp_muda_atributos(&T.x, T.x.raiz, XA_FUNDO_PIXMAP, &v);
    xp_limpa(&T.x, T.x.raiz, 0, 0, 0, 0, 0);
    xp_flush(&T.x);
    LOG("papel de parede \"%s\" desenhado em %ld ms (cálculo %ld, envio %ld)\n", nomes_papel[T.cfg.papel],
        agora_ms() - t0, t_calc, t_envio);
    painel_novo_fundo();
}

void fundo_redesenha_icones(void)
{
    int h = MESA_Y + N_MESA * CEL_H + 8;
    for (int y = 0; y < h; y += 32) sobe_faixa(0, y, MESA_X + CEL_W + 8, (h - y) < 32 ? h - y : 32);
    xp_limpa(&T.x, T.x.raiz, 0, 0, MESA_X + CEL_W + 8, h, 0);
    xp_flush(&T.x);
}

static void ctx_terminal(int a) { (void)a; app_abre(app_por_id("terminal")); }
static void ctx_executar(int a) { (void)a; executar_abre(); }
static void ctx_organizar(int a) { (void)a; wm_organiza(); }
static void ctx_config(int a) { (void)a; app_abre(app_por_id("config")); }
static void ctx_sobre(int a) { (void)a; app_abre(app_por_id("sobre")); }
static void ctx_papel(int a)
{
    (void)a;
    T.cfg.papel = (T.cfg.papel + 1) % n_papeis;
    conf_grava(&T.cfg, CONF_ARQUIVO);
    fundo_desenha_tudo();
    painel_redesenha();
}

int fundo_clique(int x, int y, int botao, int duplo)
{
    int k = -1;
    if (x >= MESA_X && x < MESA_X + CEL_W && y >= MESA_Y && y < MESA_Y + N_MESA * CEL_H)
        k = (y - MESA_Y) / CEL_H;
    if (botao == 1) {
        if (k != selecionado) { selecionado = k; fundo_redesenha_icones(); }
        if (duplo && k >= 0) app_abre(app_por_id(mesa[k].app));
        return 1;
    }
    if (botao == 3) {
        static const ItemPopup itens[] = {
            { "Abrir terminal", &ic_terminal_16, ctx_terminal, 0, 0 },
            { "Executar comando…", &ic_executar_16, ctx_executar, 0, 0 },
            { NULL, NULL, NULL, 0, 1 },
            { "Organizar janelas", &ic_areas_16, ctx_organizar, 0, 0 },
            { "Trocar papel de parede", &ic_pasta_16, ctx_papel, 0, 0 },
            { "Configurar a área de trabalho…", &ic_config_16, ctx_config, 0, 0 },
            { NULL, NULL, NULL, 0, 1 },
            { "Sobre o TipOS", &ic_pytin_16, ctx_sobre, 0, 0 },
        };
        popup_abre(x, y, itens, (int)(sizeof itens / sizeof itens[0]));
        return 1;
    }
    return 0;
}
