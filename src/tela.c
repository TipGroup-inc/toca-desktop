/* tela.c — janelas desenhadas pelo Toca (superfície + pixmap).
 *
 * Transparência: o Xfbdev do TipOS anuncia um visual ARGB, mas sem um
 * compositor rodando ele desenha janelas de 32 bits como opacas (alfa
 * ignorado, medido no QEMU). Por isso o Toca usa a pseudo-transparência
 * clássica do KDE 3: antes de mapear, copia (GetImage) o que está
 * embaixo e mistura a janela por cima aqui mesmo, no cliente.
 */
#include "toca.h"

#include <stdlib.h>
#include <string.h>

void tela_captura(Tela *t, XId origem, int w, int h)
{
    free(t->captura);
    t->captura = NULL;
    int x = t->ox, y = t->oy;
    if (x < 0 || y < 0 || x + w > T.W || y + h > T.H || w <= 0 || h <= 0) return;
    t->captura = malloc((size_t)w * h * 4);
    if (!t->captura) return;
    xp_sync(&T.x);
    if (xp_le_imagem(&T.x, origem, x, y, w, h, t->captura) < 0) {
        free(t->captura);
        t->captura = NULL;
        return;
    }
    t->cap_w = w; t->cap_h = h;
}

int tela_cria(Tela *t, XId pai, int x, int y, int w, int h, int translucida, int override, uint32_t eventos)
{
    XConn *c = &T.x;
    t->prof = 24;
    t->ox = x; t->oy = y;
    if (!t->fundo) t->fundo = 0xff2b3240u;
    t->captura = NULL;
    /* 1 = o que está na tela embaixo; 2 = só o papel de parede */
    if (translucida && T.cfg.transparencia && pai == T.x.raiz)
        tela_captura(t, translucida == 2 && T.fundo_pix ? T.fundo_pix : T.x.raiz, w, h);
    uint32_t vals[5]; int n = 0;
    uint32_t mask = XA_FUNDO_PIXEL | XA_OVERRIDE | XA_EVENTOS;
    vals[n++] = t->fundo & 0xffffff; vals[n++] = override ? 1 : 0; vals[n++] = eventos;
    if (T.cursor) { mask |= XA_CURSOR; vals[n++] = T.cursor; }
    t->win = xp_cria_janela(c, pai, x, y, w, h, 0, 0, mask, vals);
    t->s = sup_nova(w, h);
    t->pix = xp_cria_pixmap(c, t->win, w, h, 24);
    t->sujo.w = 0;
    tela_suja_tudo(t);
    return t->s ? 0 : -1;
}

void tela_redim(Tela *t, int w, int h)
{
    if (t->s && t->s->w == w && t->s->h == h) return;
    sup_libera(t->s);
    t->s = sup_nova(w, h);
    if (t->pix) xp_libera_pixmap(&T.x, t->pix);
    t->pix = xp_cria_pixmap(&T.x, t->win, w, h, 24);
    tela_suja_tudo(t);
}

void tela_suja(Tela *t, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) return;
    if (t->sujo.w <= 0) { t->sujo = (Ret){ x, y, w, h }; return; }
    int x0 = x < t->sujo.x ? x : t->sujo.x, y0 = y < t->sujo.y ? y : t->sujo.y;
    int x1 = x + w > t->sujo.x + t->sujo.w ? x + w : t->sujo.x + t->sujo.w;
    int y1 = y + h > t->sujo.y + t->sujo.h ? y + h : t->sujo.y + t->sujo.h;
    t->sujo = (Ret){ x0, y0, x1 - x0, y1 - y0 };
}

void tela_suja_tudo(Tela *t) { if (t->s) t->sujo = (Ret){ 0, 0, t->s->w, t->s->h }; }

void tela_envia(Tela *t)
{
    if (!t->s || t->sujo.w <= 0) return;
    Ret r = t->sujo;
    if (r.x < 0) { r.w += r.x; r.x = 0; }
    if (r.y < 0) { r.h += r.y; r.y = 0; }
    if (r.x + r.w > t->s->w) r.w = t->s->w - r.x;
    if (r.y + r.h > t->s->h) r.h = t->s->h - r.y;
    t->sujo.w = 0;
    if (r.w <= 0 || r.h <= 0) return;
    uint32_t *buf = malloc((size_t)r.w * r.h * 4);
    if (!buf) return;
    for (int j = 0; j < r.h; j++) {
        int yy = r.y + j;
        for (int i = 0; i < r.w; i++) {
            int xx = r.x + i;
            uint32_t src = t->s->px[(size_t)yy * t->s->w + xx];
            uint32_t base;
            if ((src >> 24) == 255) { buf[j * r.w + i] = src; continue; }
            if (t->captura && xx < t->cap_w && yy < t->cap_h) base = t->captura[(size_t)yy * t->cap_w + xx];
            else if (t->fundo_px) base = t->fundo_px(t->ox + xx, t->oy + yy);
            else base = t->fundo;
            buf[j * r.w + i] = pc_sobre(base | 0xff000000u, src);
        }
    }
    xp_imagem(&T.x, t->pix, T.gc, 24, r.x, r.y, r.w, r.h, buf, r.w);
    free(buf);
    xp_copia(&T.x, t->pix, t->win, T.gc, r.x, r.y, r.x, r.y, r.w, r.h);
}

void tela_expose(Tela *t, int x, int y, int w, int h)
{
    xp_copia(&T.x, t->pix, t->win, T.gc, x, y, x, y, w, h);
}

void tela_destroi(Tela *t)
{
    if (t->win) xp_destroi(&T.x, t->win);
    if (t->pix) xp_libera_pixmap(&T.x, t->pix);
    sup_libera(t->s);
    free(t->captura);
    t->captura = NULL;
    t->win = t->pix = 0;
    t->s = NULL;
}
