/* assets.h — tipos dos recursos gerados (fontes, ícones, mascote). */
#ifndef TOCA_ASSETS_H
#define TOCA_ASSETS_H
#include <stdint.h>

/* Glifo rasterizado: w/h em pixels, bx = deslocamento à esquerda,
   by = topo acima da linha de base, adv = avanço, off = índice no alfa. */
typedef struct { short w, h, bx, by, adv; int off; } Glifo;
typedef struct { int asc, desc; const Glifo *g; const unsigned char *alfa; } Fonte;
/* Ícone em ARGB pré-multiplicado. */
typedef struct { int w, h; const uint32_t *px; } Icone;

extern const Fonte fonte_ui, fonte_ui_negrito, fonte_pequena, fonte_titulo, fonte_grande;
#include "../build/assets_lista.h"
#endif
