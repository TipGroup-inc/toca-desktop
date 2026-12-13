/* img.c — formatos de imagem do Toca (ver img.h). */
#include "img.h"
#include "fs.h"
#include "zip.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MAX_LADO 4096

int img_eh_imagem(const char *p)
{
    const char *x = fs_ext(p);
    return !strcasecmp(x, "png") || !strcasecmp(x, "ppm") || !strcasecmp(x, "pgm") || !strcasecmp(x, "pbm") ||
           !strcasecmp(x, "bmp");
}

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static Sup *nova(int w, int h, char *erro, int ne)
{
    if (w <= 0 || h <= 0 || w > MAX_LADO || h > MAX_LADO) { snprintf(erro, ne, "Tamanho inválido (%dx%d).", w, h); return NULL; }
    Sup *s = sup_nova(w, h);
    if (!s) snprintf(erro, ne, "Sem memória para %dx%d.", w, h);
    return s;
}

static uint32_t argb(int r, int g, int b, int a) { return pc_rgba(r, g, b, a); }

/* ------------------------------------------------------------ PNG */
static int paeth(int a, int b, int c)
{
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
}

static Sup *png(const uint8_t *d, long n, char *erro, int ne)
{
    long p = 8;
    int w = 0, h = 0, prof = 0, tipo = 0, entrelacado = 0;
    uint8_t pal[256][4];
    int npal = 0;
    int trns_cinza = -1, trns_r = -1, trns_g = -1, trns_b = -1;
    uint8_t *idat = NULL;
    size_t nidat = 0;
    for (int i = 0; i < 256; i++) pal[i][3] = 255;
    while (p + 12 <= n) {
        uint32_t len = be32(d + p);
        const uint8_t *t = d + p + 4, *c = d + p + 8;
        if (p + 12 + (long)len > n) break;
        if (!memcmp(t, "IHDR", 4) && len >= 13) {
            w = (int)be32(c); h = (int)be32(c + 4); prof = c[8]; tipo = c[9]; entrelacado = c[12];
        } else if (!memcmp(t, "PLTE", 4)) {
            npal = (int)(len / 3);
            for (int i = 0; i < npal && i < 256; i++) { pal[i][0] = c[3 * i]; pal[i][1] = c[3 * i + 1]; pal[i][2] = c[3 * i + 2]; }
        } else if (!memcmp(t, "tRNS", 4)) {
            if (tipo == 3) for (uint32_t i = 0; i < len && i < 256; i++) pal[i][3] = c[i];
            else if (tipo == 0 && len >= 2) trns_cinza = c[1];
            else if (tipo == 2 && len >= 6) { trns_r = c[1]; trns_g = c[3]; trns_b = c[5]; }
        } else if (!memcmp(t, "IDAT", 4)) {
            uint8_t *ni = realloc(idat, nidat + len);
            if (!ni) { free(idat); snprintf(erro, ne, "Sem memória."); return NULL; }
            idat = ni;
            memcpy(idat + nidat, c, len);
            nidat += len;
        } else if (!memcmp(t, "IEND", 4)) break;
        p += 12 + (long)len;
    }
    if (!idat) { snprintf(erro, ne, "PNG sem dados de imagem."); return NULL; }
    if (entrelacado) { free(idat); snprintf(erro, ne, "PNG entrelaçado (Adam7) ainda não é suportado."); return NULL; }
    int canais = tipo == 0 ? 1 : tipo == 2 ? 3 : tipo == 3 ? 1 : tipo == 4 ? 2 : tipo == 6 ? 4 : 0;
    if (!canais || (prof != 8 && !(prof < 8 && (tipo == 0 || tipo == 3)))) {
        free(idat);
        snprintf(erro, ne, "Tipo de PNG não suportado (cor %d, %d bits).", tipo, prof);
        return NULL;
    }
    Sup *s = nova(w, h, erro, ne);
    if (!s) { free(idat); return NULL; }
    size_t bpl = ((size_t)w * canais * prof + 7) / 8, bpp = canais * prof / 8 ? (size_t)canais * prof / 8 : 1;
    size_t tam = (bpl + 1) * (size_t)h;
    uint8_t *raw = malloc(tam);
    if (!raw || zip_zlib_descompacta(idat, nidat, raw, tam) != (long)tam) {
        free(idat); free(raw); sup_libera(s);
        snprintf(erro, ne, "Os dados do PNG estão corrompidos.");
        return NULL;
    }
    free(idat);
    uint8_t *ant = calloc(1, bpl), *lin = malloc(bpl);
    for (int y = 0; y < h; y++) {
        uint8_t f = raw[y * (bpl + 1)];
        const uint8_t *src = raw + y * (bpl + 1) + 1;
        for (size_t i = 0; i < bpl; i++) {
            int a = i >= bpp ? lin[i - bpp] : 0, b = ant[i], c = i >= bpp ? ant[i - bpp] : 0, v = src[i];
            switch (f) {
            case 1: v += a; break;
            case 2: v += b; break;
            case 3: v += (a + b) / 2; break;
            case 4: v += paeth(a, b, c); break;
            default: break;
            }
            lin[i] = (uint8_t)v;
        }
        for (int x = 0; x < w; x++) {
            int r, g, b, a = 255;
            if (prof < 8) {
                int bits = x * prof, v = (lin[bits / 8] >> (8 - prof - bits % 8)) & ((1 << prof) - 1);
                if (tipo == 3) { r = pal[v][0]; g = pal[v][1]; b = pal[v][2]; a = pal[v][3]; }
                else { r = g = b = v * 255 / ((1 << prof) - 1); if (v == trns_cinza) a = 0; }
            } else {
                const uint8_t *q = lin + (size_t)x * canais;
                switch (tipo) {
                case 0: r = g = b = q[0]; if (q[0] == trns_cinza) a = 0; break;
                case 2: r = q[0]; g = q[1]; b = q[2]; if (r == trns_r && g == trns_g && b == trns_b) a = 0; break;
                case 3: r = pal[q[0]][0]; g = pal[q[0]][1]; b = pal[q[0]][2]; a = pal[q[0]][3]; break;
                case 4: r = g = b = q[0]; a = q[1]; break;
                default: r = q[0]; g = q[1]; b = q[2]; a = q[3]; break;
                }
            }
            s->px[(size_t)y * w + x] = argb(r, g, b, a);
        }
        memcpy(ant, lin, bpl);
    }
    free(ant); free(lin); free(raw);
    return s;
}

static void poe32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

long img_png(const Sup *s, uint8_t **out)
{
    int w = s->w, h = s->h;
    size_t bpl = (size_t)w * 4;
    uint8_t *raw = malloc((bpl + 1) * h), *lin = malloc(bpl), *ant = calloc(1, bpl);
    if (!raw || !lin || !ant) { free(raw); free(lin); free(ant); return -1; }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t c = s->px[(size_t)y * w + x];
            int a = (int)(c >> 24);
            uint8_t *q = lin + (size_t)x * 4;
            if (a) { q[0] = (uint8_t)(((c >> 16) & 0xff) * 255 / a); q[1] = (uint8_t)(((c >> 8) & 0xff) * 255 / a); q[2] = (uint8_t)((c & 0xff) * 255 / a); }
            else q[0] = q[1] = q[2] = 0;
            q[3] = (uint8_t)a;
        }
        /* filtro "Up" para linhas parecidas, "Sub" para o resto: escolhe o de menor soma */
        uint8_t *dst = raw + (size_t)y * (bpl + 1);
        long soma_sub = 0, soma_up = 0;
        for (size_t i = 0; i < bpl; i++) {
            soma_sub += abs((int8_t)(lin[i] - (i >= 4 ? lin[i - 4] : 0)));
            soma_up += abs((int8_t)(lin[i] - ant[i]));
        }
        int f = (y > 0 && soma_up < soma_sub) ? 2 : 1;
        dst[0] = (uint8_t)f;
        for (size_t i = 0; i < bpl; i++) dst[1 + i] = (uint8_t)(lin[i] - (f == 1 ? (i >= 4 ? lin[i - 4] : 0) : ant[i]));
        memcpy(ant, lin, bpl);
    }
    free(lin); free(ant);
    uint8_t *z;
    long nz = zip_zlib_compacta(raw, (bpl + 1) * h, &z);
    free(raw);
    if (nz < 0) return -1;
    long total = 8 + 25 + 12 + nz + 12;
    uint8_t *o = malloc((size_t)total);
    if (!o) { free(z); return -1; }
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    memcpy(o, sig, 8);
    uint8_t *p = o + 8;
    poe32(p, 13); memcpy(p + 4, "IHDR", 4); poe32(p + 8, (uint32_t)w); poe32(p + 12, (uint32_t)h);
    p[16] = 8; p[17] = 6; p[18] = 0; p[19] = 0; p[20] = 0;
    poe32(p + 21, zip_crc32(0, p + 4, 17));
    p += 25;
    poe32(p, (uint32_t)nz); memcpy(p + 4, "IDAT", 4); memcpy(p + 8, z, (size_t)nz);
    poe32(p + 8 + nz, zip_crc32(0, p + 4, (size_t)nz + 4));
    p += 12 + nz;
    poe32(p, 0); memcpy(p + 4, "IEND", 4); poe32(p + 8, zip_crc32(0, p + 4, 4));
    free(z);
    *out = o;
    return total;
}

int img_salva_png(const Sup *s, const char *caminho)
{
    uint8_t *d;
    long n = img_png(s, &d);
    if (n < 0) return -ENOMEM;
    int r = fs_grava(caminho, d, n);
    free(d);
    return r;
}

/* ------------------------------------------------------------ PNM */
static int pnm_num(const uint8_t *d, long n, long *p)
{
    for (;;) {
        while (*p < n && isspace(d[*p])) (*p)++;
        if (*p < n && d[*p] == '#') { while (*p < n && d[*p] != '\n') (*p)++; continue; }
        break;
    }
    int v = 0, ok = 0;
    while (*p < n && isdigit(d[*p])) { v = v * 10 + (d[*p] - '0'); (*p)++; ok = 1; }
    return ok ? v : -1;
}

static Sup *pnm(const uint8_t *d, long n, char *erro, int ne)
{
    int t = d[1] - '0';
    long p = 2;
    int w = pnm_num(d, n, &p), h = pnm_num(d, n, &p), max = (t == 1 || t == 4) ? 1 : pnm_num(d, n, &p);
    if (w <= 0 || h <= 0 || max <= 0) { snprintf(erro, ne, "Cabeçalho PNM inválido."); return NULL; }
    if (max > 255) { snprintf(erro, ne, "PNM de 16 bits não é suportado."); return NULL; }
    Sup *s = nova(w, h, erro, ne);
    if (!s) return NULL;
    if (t >= 4) p++; /* um espaço depois do cabeçalho */
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int r, g, b;
            if (t == 6) { long q = p + ((long)y * w + x) * 3; if (q + 2 >= n) goto curto; r = d[q]; g = d[q + 1]; b = d[q + 2]; }
            else if (t == 5) { long q = p + (long)y * w + x; if (q >= n) goto curto; r = g = b = d[q]; }
            else if (t == 4) { long q = p + (long)y * ((w + 7) / 8) + x / 8; if (q >= n) goto curto; r = g = b = (d[q] >> (7 - x % 8)) & 1 ? 0 : 255; max = 255; }
            else if (t == 3) { r = pnm_num(d, n, &p); g = pnm_num(d, n, &p); b = pnm_num(d, n, &p); if (b < 0) goto curto; }
            else if (t == 2) { r = g = b = pnm_num(d, n, &p); if (r < 0) goto curto; }
            else { int v = pnm_num(d, n, &p); if (v < 0) goto curto; r = g = b = v ? 0 : 255; max = 255; }
            s->px[(size_t)y * w + x] = argb(r * 255 / max, g * 255 / max, b * 255 / max, 255);
        }
    return s;
curto:
    return s; /* arquivo curto: mostra o que deu para ler */
}

/* ------------------------------------------------------------ BMP */
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static Sup *bmp(const uint8_t *d, long n, char *erro, int ne)
{
    if (n < 54) { snprintf(erro, ne, "BMP curto demais."); return NULL; }
    uint32_t off = le32(d + 10);
    int w = (int)le32(d + 18), h = (int)le32(d + 22), bpp = d[28] | d[29] << 8;
    uint32_t comp = le32(d + 30);
    int de_cima = h < 0;
    if (h < 0) h = -h;
    if ((bpp != 24 && bpp != 32) || (comp != 0 && comp != 3)) {
        snprintf(erro, ne, "BMP de %d bits ou compactado não é suportado.", bpp);
        return NULL;
    }
    Sup *s = nova(w, h, erro, ne);
    if (!s) return NULL;
    long linha = ((long)w * (bpp / 8) + 3) & ~3L;
    for (int y = 0; y < h; y++) {
        long q = off + (long)(de_cima ? y : h - 1 - y) * linha;
        for (int x = 0; x < w; x++, q += bpp / 8) {
            if (q + 2 >= n) return s;
            int a = bpp == 32 && comp == 3 ? d[q + 3] : 255;
            s->px[(size_t)y * w + x] = argb(d[q + 2], d[q + 1], d[q], a);
        }
    }
    return s;
}

Sup *img_decodifica(const uint8_t *d, long n, char *erro, int ne)
{
    if (n >= 8 && !memcmp(d, "\x89PNG\r\n\x1a\n", 8)) return png(d, n, erro, ne);
    if (n >= 3 && d[0] == 'P' && d[1] >= '1' && d[1] <= '6') return pnm(d, n, erro, ne);
    if (n >= 2 && d[0] == 'B' && d[1] == 'M') return bmp(d, n, erro, ne);
    snprintf(erro, ne, "Formato de imagem desconhecido (o Toca lê PNG, PPM/PGM/PBM e BMP).");
    return NULL;
}

Sup *img_carrega(const char *caminho, char *erro, int ne)
{
    char *d;
    long n;
    int r = fs_le(caminho, &d, &n, 32L * 1024 * 1024);
    if (r < 0) { snprintf(erro, ne, "%s", fs_erro(r)); return NULL; }
    Sup *s = img_decodifica((const uint8_t *)d, n, erro, ne);
    free(d);
    return s;
}
