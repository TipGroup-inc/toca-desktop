/* zip.h — DEFLATE (RFC 1951), zlib (RFC 1950) e gzip (RFC 1952) do Toca.
 *
 * Escrito para o Toca (sem zlib no TipOS). Descompacta blocos stored,
 * fixos e dinâmicos; compacta com LZ77 (janela de 32 KB, cadeia de hash)
 * e Huffman fixo — simples e bom o bastante para desenhos e texto.
 */
#ifndef TOCA_ZIP_H
#define TOCA_ZIP_H
#include <stddef.h>
#include <stdint.h>

uint32_t zip_crc32(uint32_t crc, const uint8_t *p, size_t n);
uint32_t zip_adler32(uint32_t a, const uint8_t *p, size_t n);

/* Devolve o tamanho descompactado, ou -1 (dado inválido / não coube). */
long zip_inflate(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, size_t *lido);
/* Compacta em DEFLATE cru. *out é malloc. Devolve o tamanho ou -1. */
long zip_deflate(const uint8_t *src, size_t n, uint8_t **out);

/* zlib: cabeçalho 2 bytes + deflate + adler32 */
long zip_zlib_descompacta(const uint8_t *src, size_t n, uint8_t *dst, size_t cap);
long zip_zlib_compacta(const uint8_t *src, size_t n, uint8_t **out);

/* gzip: descompacta o primeiro membro. *out é malloc. */
long zip_gunzip(const uint8_t *src, size_t n, uint8_t **out, size_t max);
long zip_gzip(const uint8_t *src, size_t n, const char *nome, uint8_t **out);

#endif
