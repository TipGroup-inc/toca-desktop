/* pincel.c — biblioteca visual do Toca (ver pincel.h). */
#include "pincel.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define A(c) ((c) >> 24)
#define R(c) (((c) >> 16) & 0xff)
#define G(c) (((c) >> 8) & 0xff)
#define B(c) ((c) & 0xff)

static int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }

uint32_t pc_rgba(int r, int g, int b, int a)
{
    return ((uint32_t)a << 24) | ((uint32_t)(r * a / 255) << 16) | ((uint32_t)(g * a / 255) << 8) |
           (uint32_t)(b * a / 255);
}

uint32_t pc_pre(uint32_t c) { return pc_rgba(R(c), G(c), B(c), A(c)); }

uint32_t pc_escala(uint32_t c, int a)
{
    if (a >= 255) return c;
    if (a <= 0) return 0;
    return ((A(c) * a / 255) << 24) | ((R(c) * a / 255) << 16) | ((G(c) * a / 255) << 8) | (B(c) * a / 255);
}

uint32_t pc_sobre(uint32_t d, uint32_t s)
{
    uint32_t sa = A(s);
    if (sa == 255) return s;
    if (sa == 0) return d;
    uint32_t inv = 255 - sa;
    uint32_t a = sa + (A(d) * inv + 127) / 255;
    uint32_t r = R(s) + (R(d) * inv + 127) / 255;
    uint32_t g = G(s) + (G(d) * inv + 127) / 255;
    uint32_t b = B(s) + (B(d) * inv + 127) / 255;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    if (a > 255) a = 255;
    return (a << 24) | (r << 16) | (g << 8) | b;
}

uint32_t pc_mistura(uint32_t a, uint32_t b, int t)
{
    int u = 255 - t;
    return ((uint32_t)((A(a) * u + A(b) * t) / 255) << 24) | ((uint32_t)((R(a) * u + R(b) * t) / 255) << 16) |
           ((uint32_t)((G(a) * u + G(b) * t) / 255) << 8) | (uint32_t)((B(a) * u + B(b) * t) / 255);
}

Sup *sup_nova(int w, int h)
{
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    Sup *s = malloc(sizeof *s);
    if (!s) return NULL;
    s->w = w; s->h = h;
    s->px = calloc((size_t)w * h, 4);
    if (!s->px) { free(s); return NULL; }
    pc_sem_recorte(s);
    return s;
}

void sup_libera(Sup *s)
{
    if (!s) return;
    free(s->px);
    free(s);
}

void sup_limpa(Sup *s, uint32_t cor)
{
    size_t n = (size_t)s->w * s->h;
    for (size_t i = 0; i < n; i++) s->px[i] = cor;
}

void pc_recorte(Sup *s, int x, int y, int w, int h)
{
    s->cx0 = clampi(x, 0, s->w); s->cy0 = clampi(y, 0, s->h);
    s->cx1 = clampi(x + w, 0, s->w); s->cy1 = clampi(y + h, 0, s->h);
}

void pc_sem_recorte(Sup *s) { s->cx0 = 0; s->cy0 = 0; s->cx1 = s->w; s->cy1 = s->h; }

static inline void ponto(Sup *s, int x, int y, uint32_t c)
{
    if (x < s->cx0 || y < s->cy0 || x >= s->cx1 || y >= s->cy1) return;
    uint32_t *p = &s->px[(size_t)y * s->w + x];
    *p = pc_sobre(*p, c);
}

/* Limita um retângulo ao recorte. 0 se ficou vazio. */
static int corta(Sup *s, int *x0, int *y0, int *x1, int *y1)
{
    if (*x0 < s->cx0) *x0 = s->cx0;
    if (*y0 < s->cy0) *y0 = s->cy0;
    if (*x1 > s->cx1) *x1 = s->cx1;
    if (*y1 > s->cy1) *y1 = s->cy1;
    return *x0 < *x1 && *y0 < *y1;
}

void pc_retangulo(Sup *s, int x, int y, int w, int h, uint32_t cor)
{
    int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
    if (!corta(s, &x0, &y0, &x1, &y1)) return;
    for (int j = y0; j < y1; j++) {
        uint32_t *l = s->px + (size_t)j * s->w;
        if (A(cor) == 255)
            for (int i = x0; i < x1; i++) l[i] = cor;
        else
            for (int i = x0; i < x1; i++) l[i] = pc_sobre(l[i], cor);
    }
}

void pc_copia_ret(Sup *s, int x, int y, int w, int h, uint32_t cor)
{
    int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
    if (!corta(s, &x0, &y0, &x1, &y1)) return;
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) s->px[(size_t)j * s->w + i] = cor;
}

void pc_degrade(Sup *s, int x, int y, int w, int h, uint32_t c1, uint32_t c2)
{
    for (int j = 0; j < h; j++) {
        uint32_t c = pc_mistura(c1, c2, h > 1 ? j * 255 / (h - 1) : 0);
        pc_retangulo(s, x, y + j, w, 1, c);
    }
}

void pc_linha_h(Sup *s, int x, int y, int w, uint32_t cor) { pc_retangulo(s, x, y, w, 1, cor); }
void pc_linha_v(Sup *s, int x, int y, int h, uint32_t cor) { pc_retangulo(s, x, y, 1, h, cor); }

/* Cobertura (0..255) de um pixel por um retângulo arredondado. */
static int cobertura(int px, int py, int x, int y, int w, int h, int r)
{
    float fx = px + 0.5f, fy = py + 0.5f, cx, cy;
    if (fx < x + r) cx = (float)(x + r);
    else if (fx > x + w - r) cx = (float)(x + w - r);
    else return 255;
    if (fy < y + r) cy = (float)(y + r);
    else if (fy > y + h - r) cy = (float)(y + h - r);
    else return 255;
    float d = sqrtf((fx - cx) * (fx - cx) + (fy - cy) * (fy - cy));
    float cov = (float)r - d + 0.5f;
    if (cov <= 0) return 0;
    if (cov >= 1) return 255;
    return (int)(cov * 255);
}

void pc_arredondado(Sup *s, int x, int y, int w, int h, int r, uint32_t c1, uint32_t c2)
{
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
    if (!corta(s, &x0, &y0, &x1, &y1)) return;
    for (int j = y0; j < y1; j++) {
        uint32_t c = pc_mistura(c1, c2, h > 1 ? (j - y) * 255 / (h - 1) : 0);
        uint32_t *l = s->px + (size_t)j * s->w;
        int canto = (j < y + r) || (j >= y + h - r);
        for (int i = x0; i < x1; i++) {
            int cov = (canto && (i < x + r || i >= x + w - r)) ? cobertura(i, j, x, y, w, h, r) : 255;
            if (cov) l[i] = pc_sobre(l[i], pc_escala(c, cov));
        }
    }
}

void pc_contorno_arred(Sup *s, int x, int y, int w, int h, int r, uint32_t cor)
{
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    for (int j = y; j < y + h; j++) {
        for (int i = x; i < x + w; i++) {
            int fora = cobertura(i, j, x, y, w, h, r);
            int dentro = cobertura(i, j, x + 1, y + 1, w - 2, h - 2, r > 1 ? r - 1 : 0);
            if (i == x || i == x + w - 1 || j == y || j == y + h - 1) dentro = 0;
            int cov = fora - dentro;
            if (cov > 0) ponto(s, i, j, pc_escala(cor, cov));
        }
        /* atalho: no meio só as bordas laterais importam */
        if (j > y + r && j < y + h - r - 1) {
            ponto(s, x + w - 1, j, 0); /* nada: já desenhado no laço */
        }
    }
}

void pc_circulo(Sup *s, float cx, float cy, float r, uint32_t cor)
{
    int x0 = (int)floorf(cx - r - 1), x1 = (int)ceilf(cx + r + 1);
    int y0 = (int)floorf(cy - r - 1), y1 = (int)ceilf(cy + r + 1);
    for (int j = y0; j <= y1; j++)
        for (int i = x0; i <= x1; i++) {
            float d = sqrtf((i + 0.5f - cx) * (i + 0.5f - cx) + (j + 0.5f - cy) * (j + 0.5f - cy));
            float cov = r - d + 0.5f;
            if (cov <= 0) continue;
            ponto(s, i, j, cov >= 1 ? cor : pc_escala(cor, (int)(cov * 255)));
        }
}

void pc_brilho(Sup *s, int cx, int cy, int rx, int ry, uint32_t cor)
{
    if (rx < 1 || ry < 1) return;
    for (int j = cy - ry; j <= cy + ry; j++)
        for (int i = cx - rx; i <= cx + rx; i++) {
            float dx = (i - cx) / (float)rx, dy = (j - cy) / (float)ry;
            float d = dx * dx + dy * dy;
            if (d >= 1) continue;
            float t = (1 - d);
            t = t * t;
            ponto(s, i, j, pc_escala(cor, (int)(t * 255)));
        }
}

void pc_sombra(Sup *s, int x, int y, int w, int h, int raio, int desloc_y, int a)
{
    float sigma = raio / 2.0f;
    if (sigma < 0.5f) sigma = 0.5f;
    int x0 = x - raio, x1 = x + w + raio;
    int y0 = y - raio + desloc_y, y1 = y + h + raio + desloc_y;
    int nw = x1 - x0, nh = y1 - y0;
    float *fx = malloc(sizeof(float) * nw), *fy = malloc(sizeof(float) * nh);
    if (!fx || !fy) { free(fx); free(fy); return; }
    float k = 1.0f / (sigma * 1.41421356f);
    for (int i = 0; i < nw; i++) {
        float p = x0 + i + 0.5f;
        fx[i] = 0.5f * (erff((p - x) * k) - erff((p - (x + w)) * k));
    }
    for (int j = 0; j < nh; j++) {
        float p = y0 + j + 0.5f - desloc_y;
        fy[j] = 0.5f * (erff((p - y) * k) - erff((p - (y + h)) * k));
    }
    for (int j = 0; j < nh; j++)
        for (int i = 0; i < nw; i++) {
            int al = (int)(a * fx[i] * fy[j]);
            if (al > 0) ponto(s, x0 + i, y0 + j, (uint32_t)al << 24);
        }
    free(fx); free(fy);
}

void pc_icone(Sup *s, const Icone *ic, int x, int y, int alfa)
{
    if (!ic) return;
    for (int j = 0; j < ic->h; j++)
        for (int i = 0; i < ic->w; i++) {
            uint32_t c = ic->px[j * ic->w + i];
            if (!c) continue;
            ponto(s, x + i, y + j, alfa < 255 ? pc_escala(c, alfa) : c);
        }
}

void pc_icone_cinza(Sup *s, const Icone *ic, int x, int y, int alfa)
{
    if (!ic) return;
    for (int j = 0; j < ic->h; j++)
        for (int i = 0; i < ic->w; i++) {
            uint32_t c = ic->px[j * ic->w + i];
            if (!c) continue;
            int l = (R(c) * 30 + G(c) * 59 + B(c) * 11) / 100;
            uint32_t g = (c & 0xff000000u) | ((uint32_t)l << 16) | ((uint32_t)l << 8) | (uint32_t)l;
            ponto(s, x + i, y + j, pc_escala(g, alfa));
        }
}

void pc_sup(Sup *d, const Sup *src, int x, int y, int alfa)
{
    for (int j = 0; j < src->h; j++)
        for (int i = 0; i < src->w; i++) {
            uint32_t c = src->px[(size_t)j * src->w + i];
            if (c) ponto(d, x + i, y + j, alfa < 255 ? pc_escala(c, alfa) : c);
        }
}

/* ------------------------------------------------------------ texto */
/* Decodifica um caractere UTF-8; devolve o código (0..255, ou '?') e avança. */
static int prox_cp(const char **pp)
{
    const unsigned char *p = (const unsigned char *)*pp;
    int cp;
    if (p[0] < 0x80) { cp = p[0]; *pp += 1; }
    else if ((p[0] & 0xe0) == 0xc0 && p[1]) { cp = ((p[0] & 0x1f) << 6) | (p[1] & 0x3f); *pp += 2; }
    else if ((p[0] & 0xf0) == 0xe0 && p[1] && p[2]) {
        cp = ((p[0] & 0x0f) << 12) | ((p[1] & 0x3f) << 6) | (p[2] & 0x3f); *pp += 3;
    } else { cp = '?'; *pp += 1; while ((**pp & 0xc0) == 0x80) (*pp)++; }
    if (cp == 0x2026) cp = 0x85;        /* reticências: tratado abaixo */
    else if (cp == 0x2014 || cp == 0x2013) cp = '-';
    else if (cp == 0x2022) cp = 0xb7;  /* bolinha -> ponto médio */
    else if (cp > 255) cp = '?';
    return cp;
}

static const Glifo *glifo(const Fonte *f, int cp)
{
    if (cp < 32 || cp > 255 || (cp >= 127 && cp < 160)) cp = '?';
    return &f->g[cp - 32];
}

static int desenha_cp(Sup *s, const Fonte *f, int x, int y, int cp, uint32_t cor)
{
    if (cp == 0x85) { /* "…" vira três pontos */
        int a = 0;
        for (int k = 0; k < 3; k++) a += desenha_cp(s, f, x + a, y, '.', cor);
        return a;
    }
    const Glifo *g = glifo(f, cp);
    if (s && g->w) {
        const unsigned char *al = f->alfa + g->off;
        int gx = x + g->bx, gy = y - g->by;
        for (int j = 0; j < g->h; j++)
            for (int i = 0; i < g->w; i++) {
                int v = al[j * g->w + i];
                if (v) ponto(s, gx + i, gy + j, pc_escala(cor, v));
            }
    }
    return g->adv;
}

int pc_texto(Sup *s, const Fonte *f, int x, int y, const char *txt, uint32_t cor)
{
    int x0 = x;
    while (*txt) x += desenha_cp(s, f, x, y, prox_cp(&txt), cor);
    return x - x0;
}

int pc_largura(const Fonte *f, const char *txt) { return pc_texto(NULL, f, 0, 0, txt, 0); }

int pc_texto_corte(Sup *s, const Fonte *f, int x, int y, const char *txt, uint32_t cor, int maxw)
{
    if (pc_largura(f, txt) <= maxw) return pc_texto(s, f, x, y, txt, cor);
    int el = desenha_cp(NULL, f, 0, 0, 0x85, 0);
    int x0 = x;
    while (*txt) {
        const char *q = txt;
        int cp = prox_cp(&q);
        int a = desenha_cp(NULL, f, 0, 0, cp, 0);
        if (x - x0 + a + el > maxw) break;
        x += desenha_cp(s, f, x, y, cp, cor);
        txt = q;
    }
    x += desenha_cp(s, f, x, y, 0x85, cor);
    return x - x0;
}

void pc_texto_sombra(Sup *s, const Fonte *f, int x, int y, const char *txt, uint32_t cor, uint32_t sombra)
{
    pc_texto(s, f, x + 1, y + 1, txt, sombra);
    pc_texto(s, f, x, y, txt, cor);
}

int pc_altura(const Fonte *f) { return f->asc + f->desc; }

void pc_texto_vertical(Sup *s, const Fonte *f, int x, int y, const char *txt, uint32_t cor)
{
    /* desenha numa superfície temporária e gira 90° anti-horário */
    int w = pc_largura(f, txt), h = pc_altura(f);
    Sup *t = sup_nova(w, h);
    if (!t) return;
    pc_texto(t, f, 0, f->asc, txt, cor);
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            uint32_t c = t->px[j * w + i];
            if (c) ponto(s, x + j, y - i, c);
        }
    sup_libera(t);
}
