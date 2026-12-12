/* pincel.h — biblioteca visual do Toca.
 *
 * Desenho em software sobre superfícies ARGB pré-multiplicadas (o mesmo
 * formato que o X espera nas janelas de 32 bits). Tudo com antialias:
 * cantos arredondados, texto, sombras e brilhos.
 */
#ifndef TOCA_PINCEL_H
#define TOCA_PINCEL_H
#include <stdint.h>
#include "assets.h"

typedef struct { int w, h; uint32_t *px; int cx0, cy0, cx1, cy1; } Sup; /* c* = recorte */
typedef struct { int x, y, w, h; } Ret;

/* Cor não pré-multiplicada 0xAARRGGBB -> pré-multiplicada. */
uint32_t pc_pre(uint32_t argb);
uint32_t pc_rgba(int r, int g, int b, int a);  /* já pré-multiplicada */
uint32_t pc_mistura(uint32_t a, uint32_t b, int t); /* t de 0..255 */
uint32_t pc_sobre(uint32_t dst, uint32_t src);      /* src OVER dst */
uint32_t pc_escala(uint32_t c, int a);              /* multiplica por a/255 */

Sup *sup_nova(int w, int h);
void sup_libera(Sup *s);
void sup_limpa(Sup *s, uint32_t cor);

void pc_retangulo(Sup *s, int x, int y, int w, int h, uint32_t cor);   /* com mistura */
void pc_copia_ret(Sup *s, int x, int y, int w, int h, uint32_t cor);   /* sem mistura */
void pc_degrade(Sup *s, int x, int y, int w, int h, uint32_t c1, uint32_t c2);
void pc_arredondado(Sup *s, int x, int y, int w, int h, int r, uint32_t c1, uint32_t c2);
void pc_contorno_arred(Sup *s, int x, int y, int w, int h, int r, uint32_t cor);
void pc_linha_h(Sup *s, int x, int y, int w, uint32_t cor);
void pc_linha_v(Sup *s, int x, int y, int h, uint32_t cor);
void pc_circulo(Sup *s, float cx, float cy, float r, uint32_t cor);
void pc_brilho(Sup *s, int cx, int cy, int rx, int ry, uint32_t cor);   /* elipse radial suave */
/* Sombra de retângulo desfocado (gaussiana separável), alfa máximo a. */
void pc_sombra(Sup *s, int x, int y, int w, int h, int raio, int desloc_y, int a);
void pc_icone(Sup *s, const Icone *ic, int x, int y, int alfa);
void pc_icone_cinza(Sup *s, const Icone *ic, int x, int y, int alfa);
void pc_sup(Sup *dst, const Sup *src, int x, int y, int alfa);

/* Texto UTF-8 (Latin-1). y é a linha de base. Devolve a largura. */
int  pc_texto(Sup *s, const Fonte *f, int x, int y, const char *txt, uint32_t cor);
int  pc_largura(const Fonte *f, const char *txt);
/* Texto cortado com "…" se passar de maxw. */
int  pc_texto_corte(Sup *s, const Fonte *f, int x, int y, const char *txt, uint32_t cor, int maxw);
void pc_texto_sombra(Sup *s, const Fonte *f, int x, int y, const char *txt, uint32_t cor, uint32_t sombra);
/* Texto girado 90° (de baixo para cima), para a faixa lateral do menu. */
void pc_texto_vertical(Sup *s, const Fonte *f, int x, int y, const char *txt, uint32_t cor);
int  pc_altura(const Fonte *f);

/* Recorte: limita o desenho a um retângulo. */
void pc_recorte(Sup *s, int x, int y, int w, int h);
void pc_sem_recorte(Sup *s);

#endif
