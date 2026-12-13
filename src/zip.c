/* zip.c — DEFLATE, zlib e gzip do Toca (ver zip.h). */
#include "zip.h"

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ somas */
uint32_t zip_crc32(uint32_t crc, const uint8_t *p, size_t n)
{
    static uint32_t tab[256];
    static int pronto;
    if (!pronto) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
            tab[i] = c;
        }
        pronto = 1;
    }
    crc = ~crc;
    for (size_t i = 0; i < n; i++) crc = tab[(crc ^ p[i]) & 0xff] ^ (crc >> 8);
    return ~crc;
}

uint32_t zip_adler32(uint32_t a, const uint8_t *p, size_t n)
{
    uint32_t s1 = a & 0xffff, s2 = a >> 16;
    for (size_t i = 0; i < n; i++) { s1 = (s1 + p[i]) % 65521; s2 = (s2 + s1) % 65521; }
    return (s2 << 16) | s1;
}

/* ------------------------------------------------------------ inflate */
typedef struct {
    const uint8_t *src; size_t n, pos;
    uint32_t bits; int nbits;
    uint8_t *dst; size_t cap, out;
    int erro;
} Bits;

static int bit(Bits *b, int n)
{
    while (b->nbits < n) {
        if (b->pos >= b->n) { b->erro = 1; return 0; }
        b->bits |= (uint32_t)b->src[b->pos++] << b->nbits;
        b->nbits += 8;
    }
    int v = (int)(b->bits & ((1u << n) - 1));
    b->bits >>= n;
    b->nbits -= n;
    return v;
}

typedef struct { uint16_t cont[16]; uint16_t sim[320]; } Huff;

static int monta(Huff *h, const uint8_t *comp, int n)
{
    uint16_t offs[16];
    memset(h->cont, 0, sizeof h->cont);
    for (int i = 0; i < n; i++) h->cont[comp[i]]++;
    h->cont[0] = 0;
    offs[1] = 0;
    for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + h->cont[i];
    for (int i = 0; i < n; i++) if (comp[i]) h->sim[offs[comp[i]]++] = (uint16_t)i;
    return 0;
}

static int decodifica(Bits *b, const Huff *h)
{
    int cod = 0, prim = 0, ind = 0;
    for (int len = 1; len < 16; len++) {
        cod |= bit(b, 1);
        int c = h->cont[len];
        if (cod - c < prim) return h->sim[ind + (cod - prim)];
        ind += c; prim += c; prim <<= 1; cod <<= 1;
        if (b->erro) return -1;
    }
    b->erro = 1;
    return -1;
}

static const uint16_t base_comp[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59,
                                        67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const uint8_t extra_comp[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const uint16_t base_dist[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769,
                                        1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const uint8_t extra_dist[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

static int bloco(Bits *b, const Huff *lit, const Huff *dist)
{
    for (;;) {
        int s = decodifica(b, lit);
        if (s < 0 || b->erro) return -1;
        if (s < 256) {
            if (b->out >= b->cap) return -1;
            b->dst[b->out++] = (uint8_t)s;
        } else if (s == 256) {
            return 0;
        } else {
            s -= 257;
            if (s >= 29) return -1;
            int len = base_comp[s] + bit(b, extra_comp[s]);
            int ds = decodifica(b, dist);
            if (ds < 0 || ds >= 30) return -1;
            size_t d = base_dist[ds] + (size_t)bit(b, extra_dist[ds]);
            if (d > b->out || b->out + len > b->cap) return -1;
            for (int i = 0; i < len; i++, b->out++) b->dst[b->out] = b->dst[b->out - d];
        }
    }
}

long zip_inflate(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, size_t *lido)
{
    Bits b = { src, n, 0, 0, 0, dst, cap, 0, 0 };
    int final;
    do {
        final = bit(&b, 1);
        int tipo = bit(&b, 2);
        if (b.erro) return -1;
        if (tipo == 0) {
            b.bits = 0; b.nbits = 0;
            if (b.pos + 4 > n) return -1;
            unsigned len = src[b.pos] | (src[b.pos + 1] << 8);
            b.pos += 4;
            if (b.pos + len > n || b.out + len > cap) return -1;
            memcpy(dst + b.out, src + b.pos, len);
            b.pos += len; b.out += len;
        } else if (tipo == 1) {
            static Huff lit, dist;
            static int pronto;
            if (!pronto) {
                uint8_t c[288];
                for (int i = 0; i < 144; i++) c[i] = 8;
                for (int i = 144; i < 256; i++) c[i] = 9;
                for (int i = 256; i < 280; i++) c[i] = 7;
                for (int i = 280; i < 288; i++) c[i] = 8;
                monta(&lit, c, 288);
                for (int i = 0; i < 30; i++) c[i] = 5;
                monta(&dist, c, 30);
                pronto = 1;
            }
            if (bloco(&b, &lit, &dist) < 0) return -1;
        } else if (tipo == 2) {
            int hlit = bit(&b, 5) + 257, hdist = bit(&b, 5) + 1, hclen = bit(&b, 4) + 4;
            static const uint8_t ordem[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
            uint8_t cl[19] = { 0 }, comp[320];
            for (int i = 0; i < hclen; i++) cl[ordem[i]] = (uint8_t)bit(&b, 3);
            Huff hc, lit, dist;
            monta(&hc, cl, 19);
            int i = 0;
            while (i < hlit + hdist) {
                int s = decodifica(&b, &hc);
                if (s < 0 || b.erro) return -1;
                if (s < 16) comp[i++] = (uint8_t)s;
                else {
                    int rep, v = 0;
                    if (s == 16) { if (!i) return -1; v = comp[i - 1]; rep = 3 + bit(&b, 2); }
                    else if (s == 17) rep = 3 + bit(&b, 3);
                    else rep = 11 + bit(&b, 7);
                    if (i + rep > hlit + hdist) return -1;
                    while (rep--) comp[i++] = (uint8_t)v;
                }
            }
            monta(&lit, comp, hlit);
            monta(&dist, comp + hlit, hdist);
            if (bloco(&b, &lit, &dist) < 0) return -1;
        } else {
            return -1;
        }
    } while (!final);
    if (lido) *lido = b.pos;
    return (long)b.out;
}

/* ------------------------------------------------------------ deflate (Huffman fixo) */
typedef struct { uint8_t *p; size_t n, cap; uint32_t bits; int nbits; } Saida;

static void poe_bits(Saida *s, uint32_t v, int n)
{
    s->bits |= v << s->nbits;
    s->nbits += n;
    while (s->nbits >= 8) {
        if (s->n < s->cap) s->p[s->n] = (uint8_t)s->bits;
        s->n++;
        s->bits >>= 8; s->nbits -= 8;
    }
}

static uint32_t inverte(uint32_t v, int n)
{
    uint32_t r = 0;
    for (int i = 0; i < n; i++) { r = (r << 1) | (v & 1); v >>= 1; }
    return r;
}

static void poe_lit(Saida *s, int c)
{
    if (c < 144) poe_bits(s, inverte(0x30 + c, 8), 8);
    else if (c < 256) poe_bits(s, inverte(0x190 + c - 144, 9), 9);
    else if (c < 280) poe_bits(s, inverte(c - 256, 7), 7);
    else poe_bits(s, inverte(0xc0 + c - 280, 8), 8);
}

static void poe_par(Saida *s, int len, int dist)
{
    int k = 28;
    while (base_comp[k] > len) k--;
    poe_lit(s, 257 + k);
    if (extra_comp[k]) poe_bits(s, (uint32_t)(len - base_comp[k]), extra_comp[k]);
    int j = 29;
    while (base_dist[j] > dist) j--;
    poe_bits(s, inverte((uint32_t)j, 5), 5);
    if (extra_dist[j]) poe_bits(s, (uint32_t)(dist - base_dist[j]), extra_dist[j]);
}

long zip_deflate(const uint8_t *src, size_t n, uint8_t **out)
{
    Saida s = { 0 };
    s.cap = n + n / 2 + 64;
    s.p = malloc(s.cap);
    if (!s.p) return -1;
    enum { HB = 15, HN = 1 << HB, JAN = 32768 };
    int32_t *cab = malloc(sizeof(int32_t) * HN), *ant = malloc(sizeof(int32_t) * JAN);
    if (!cab || !ant) { free(cab); free(ant); free(s.p); return -1; }
    for (int i = 0; i < HN; i++) cab[i] = -1;
    poe_bits(&s, 1, 1);  /* último bloco */
    poe_bits(&s, 1, 2);  /* Huffman fixo */
    size_t i = 0;
    while (i < n) {
        int melhor = 0, md = 0;
        if (i + 3 <= n) {
            uint32_t h = ((uint32_t)src[i] << 10 ^ (uint32_t)src[i + 1] << 5 ^ src[i + 2]) & (HN - 1);
            int32_t c = cab[h];
            for (int tent = 0; c >= 0 && tent < 48 && i - (size_t)c <= JAN - 1; tent++) {
                int len = 0, max = (int)(n - i < 258 ? n - i : 258);
                while (len < max && src[c + len] == src[i + len]) len++;
                if (len > melhor) { melhor = len; md = (int)(i - (size_t)c); if (len == max) break; }
                c = ant[c % JAN];
            }
            ant[i % JAN] = cab[h];
            cab[h] = (int32_t)i;
        }
        if (melhor >= 3) {
            poe_par(&s, melhor, md);
            for (int k = 1; k < melhor; k++) {
                size_t p = i + (size_t)k;
                if (p + 3 <= n) {
                    uint32_t h = ((uint32_t)src[p] << 10 ^ (uint32_t)src[p + 1] << 5 ^ src[p + 2]) & (HN - 1);
                    ant[p % JAN] = cab[h];
                    cab[h] = (int32_t)p;
                }
            }
            i += (size_t)melhor;
        } else {
            poe_lit(&s, src[i]);
            i++;
        }
    }
    poe_lit(&s, 256);
    if (s.nbits) poe_bits(&s, 0, 8 - s.nbits);
    free(cab); free(ant);
    if (s.n > s.cap) { free(s.p); return -1; }
    *out = s.p;
    return (long)s.n;
}

/* ------------------------------------------------------------ zlib */
long zip_zlib_descompacta(const uint8_t *src, size_t n, uint8_t *dst, size_t cap)
{
    if (n < 6 || (src[0] & 0x0f) != 8 || ((src[0] << 8) | src[1]) % 31) return -1;
    return zip_inflate(src + 2, n - 6, dst, cap, NULL);
}

long zip_zlib_compacta(const uint8_t *src, size_t n, uint8_t **out)
{
    uint8_t *d;
    long k = zip_deflate(src, n, &d);
    if (k < 0) return -1;
    uint8_t *z = malloc((size_t)k + 6);
    if (!z) { free(d); return -1; }
    z[0] = 0x78; z[1] = 0x01;
    memcpy(z + 2, d, (size_t)k);
    uint32_t a = zip_adler32(1, src, n);
    z[k + 2] = (uint8_t)(a >> 24); z[k + 3] = (uint8_t)(a >> 16); z[k + 4] = (uint8_t)(a >> 8); z[k + 5] = (uint8_t)a;
    free(d);
    *out = z;
    return k + 6;
}

/* ------------------------------------------------------------ gzip */
long zip_gunzip(const uint8_t *src, size_t n, uint8_t **out, size_t max)
{
    if (n < 18 || src[0] != 0x1f || src[1] != 0x8b || src[2] != 8) return -1;
    int flg = src[3];
    size_t p = 10;
    if (flg & 4) { if (p + 2 > n) return -1; p += 2 + (src[p] | (src[p + 1] << 8)); }
    if (flg & 8) { while (p < n && src[p]) p++; p++; }
    if (flg & 16) { while (p < n && src[p]) p++; p++; }
    if (flg & 2) p += 2;
    if (p >= n) return -1;
    uint32_t isize = src[n - 4] | (src[n - 3] << 8) | (src[n - 2] << 16) | ((uint32_t)src[n - 1] << 24);
    size_t cap = isize ? isize : 1;
    if (cap > max) return -2;  /* grande demais */
    uint8_t *d = malloc(cap);
    if (!d) return -1;
    long k = zip_inflate(src + p, n - p - 8, d, cap, NULL);
    if (k < 0) { free(d); return -1; }
    uint32_t crc = src[n - 8] | (src[n - 7] << 8) | (src[n - 6] << 16) | ((uint32_t)src[n - 5] << 24);
    if (zip_crc32(0, d, (size_t)k) != crc) { free(d); return -3; }
    *out = d;
    return k;
}

long zip_gzip(const uint8_t *src, size_t n, const char *nome, uint8_t **out)
{
    uint8_t *d;
    long k = zip_deflate(src, n, &d);
    if (k < 0) return -1;
    size_t nl = nome ? strlen(nome) + 1 : 0;
    uint8_t *g = malloc(10 + nl + (size_t)k + 8);
    if (!g) { free(d); return -1; }
    uint8_t cab[10] = { 0x1f, 0x8b, 8, (uint8_t)(nome ? 8 : 0), 0, 0, 0, 0, 0, 3 };
    memcpy(g, cab, 10);
    if (nl) memcpy(g + 10, nome, nl);
    memcpy(g + 10 + nl, d, (size_t)k);
    uint32_t crc = zip_crc32(0, src, n);
    size_t p = 10 + nl + (size_t)k;
    for (int i = 0; i < 4; i++) g[p + i] = (uint8_t)(crc >> (8 * i));
    for (int i = 0; i < 4; i++) g[p + 4 + i] = (uint8_t)(n >> (8 * i));
    free(d);
    *out = g;
    return (long)(p + 8);
}
