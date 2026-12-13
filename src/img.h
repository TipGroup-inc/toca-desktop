/* img.h — formatos de imagem do Toca (PNG, PPM/PGM/PBM, BMP).
 *
 * Lê para uma Sup (ARGB pré-multiplicado) e grava PNG RGBA compactado
 * (zip.c). Sem bibliotecas de terceiros.
 */
#ifndef TOCA_IMG_H
#define TOCA_IMG_H
#include "pincel.h"
#include <stdint.h>

/* NULL em erro, com a explicação em `erro` (português). */
Sup *img_carrega(const char *caminho, char *erro, int nerro);
Sup *img_decodifica(const uint8_t *d, long n, char *erro, int nerro);
/* PNG em memória (*out é malloc). Devolve o tamanho ou -1. */
long img_png(const Sup *s, uint8_t **out);
/* Grava PNG; 0 ou -errno (no TipOS, só no /tmp e até 64 KB). */
int  img_salva_png(const Sup *s, const char *caminho);
int  img_eh_imagem(const char *caminho);   /* pela extensão */

#endif
