/* aloca.c — alocador de memória do Toca (substitui malloc/free da libc).
 *
 * Por que existe: o `zig cc` liga o malloc do próprio Zig, que mapeia a
 * mais e devolve PEDAÇOS do mapeamento com munmap parcial (para alinhar).
 * O munmap do OvsbK libera o bloco inteiro que começa no endereço dado
 * (kernel/anon.rs), então a memória ainda em uso voltava para a arena e
 * era entregue de novo — duas alocações sobrepostas e o Toca caía com
 * GPF (ver docs/RELATORIO-TECNICO.md, "Bug 2").
 *
 * Estratégia, pensada para o kernel atual:
 *   - blocos pequenos e médios vêm do heap do brk (no OvsbK o brk de um
 *     ELF fica logo depois da imagem, fora da arena compartilhada);
 *     lista livre com first-fit e fusão de vizinhos;
 *   - blocos grandes (>= 256 KB) ou quando o brk acaba: mmap próprio,
 *     sempre devolvido INTEIRO com munmap(início, tamanho).
 */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define ALINHA 16
#define CAB ((size_t)32)              /* cabeçalho (mantém alinhamento 16) */
#define GRANDE ((size_t)256 * 1024)
#define PASSO_BRK ((size_t)256 * 1024)
#define MAGICO_BRK 0x546f6361u        /* "Toca" */
#define MAGICO_MMAP 0x4d6d6170u       /* "Mmap" */

typedef struct Bloco {
    size_t tam;                /* tamanho útil (sem cabeçalho) */
    uint32_t magico;
    uint32_t livre;
    struct Bloco *ant;         /* vizinho físico anterior (heap brk) */
    size_t pad;
} Bloco;

_Static_assert(sizeof(Bloco) == CAB, "cabeçalho deve ter 32 bytes");

static char *heap_ini, *heap_fim, *heap_lim;
static Bloco *ultimo;          /* último bloco físico do heap */

static long sys_brk(void *p)
{
    long r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(12L), "D"(p) : "rcx", "r11", "memory");
    return r;
}

static size_t arred(size_t n) { return (n + ALINHA - 1) & ~(size_t)(ALINHA - 1); }

static Bloco *prox_fisico(Bloco *b)
{
    char *p = (char *)b + CAB + b->tam;
    return p < heap_fim ? (Bloco *)p : NULL;
}

static int cresce_heap(size_t falta)
{
    if (!heap_ini) {
        long b = sys_brk(0);
        if (b <= 0) return -1;
        heap_ini = heap_fim = heap_lim = (char *)(((uintptr_t)b + 15) & ~(uintptr_t)15);
    }
    size_t passo = falta < PASSO_BRK ? PASSO_BRK : arred(falta);
    char *novo = heap_lim + passo;
    long r = sys_brk(novo);
    if (r < (long)(uintptr_t)novo) return -1;
    heap_lim = novo;
    return 0;
}

static void *do_heap(size_t n)
{
    /* first-fit na cadeia física */
    for (Bloco *b = heap_ini && heap_fim > heap_ini ? (Bloco *)heap_ini : NULL; b; b = prox_fisico(b)) {
        if (!b->livre || b->tam < n) continue;
        if (b->tam >= n + CAB + 64) { /* divide */
            Bloco *r = (Bloco *)((char *)b + CAB + n);
            r->tam = b->tam - n - CAB; r->magico = MAGICO_BRK; r->livre = 1; r->ant = b;
            Bloco *dep = prox_fisico(r);
            if (dep) dep->ant = r; else ultimo = r;
            b->tam = n;
        }
        b->livre = 0;
        return (char *)b + CAB;
    }
    /* estende o heap */
    size_t total = CAB + n;
    if (heap_fim + total > heap_lim && cresce_heap(heap_fim + total - heap_lim) < 0) return NULL;
    Bloco *b = (Bloco *)heap_fim;
    b->tam = n; b->magico = MAGICO_BRK; b->livre = 0; b->ant = ultimo;
    ultimo = b;
    heap_fim += total;
    return (char *)b + CAB;
}

static void *do_mmap(size_t n)
{
    size_t total = (CAB + n + 4095) & ~(size_t)4095;
    void *p = mmap(NULL, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED || (uintptr_t)p > (uintptr_t)-4096) return NULL;
    Bloco *b = p;
    b->tam = total - CAB; b->magico = MAGICO_MMAP; b->livre = 0; b->ant = NULL;
    return (char *)b + CAB;
}

void *malloc(size_t n)
{
    if (n == 0) n = 1;
    if (n > ((size_t)1 << 40)) { errno = ENOMEM; return NULL; }
    n = arred(n);
    void *p = NULL;
    if (n < GRANDE) p = do_heap(n);
    if (!p) p = do_mmap(n);
    if (!p) errno = ENOMEM;
    return p;
}

void free(void *p)
{
    if (!p) return;
    Bloco *b = (Bloco *)((char *)p - CAB);
    if (b->magico == MAGICO_MMAP) {
        munmap(b, CAB + b->tam);
        return;
    }
    if (b->magico != MAGICO_BRK || b->livre) return; /* ponteiro inválido ou free duplo: ignora */
    b->livre = 1;
    /* funde com o próximo */
    Bloco *d = prox_fisico(b);
    if (d && d->livre) {
        b->tam += CAB + d->tam;
        Bloco *dd = prox_fisico(b);
        if (dd) dd->ant = b; else ultimo = b;
    }
    /* funde com o anterior */
    Bloco *a = b->ant;
    if (a && a->livre) {
        a->tam += CAB + b->tam;
        Bloco *dd = prox_fisico(a);
        if (dd) dd->ant = a; else ultimo = a;
        b = a;
    }
    /* último bloco livre: devolve ao topo do heap (o brk continua reservado) */
    if (b == ultimo && b->livre) {
        heap_fim = (char *)b;
        ultimo = b->ant;
    }
}

void *calloc(size_t a, size_t b)
{
    if (b && a > (size_t)-1 / b) { errno = ENOMEM; return NULL; }
    size_t n = a * b;
    void *p = malloc(n);
    if (p) memset(p, 0, n);
    return p;
}

void *realloc(void *p, size_t n)
{
    if (!p) return malloc(n);
    if (n == 0) { free(p); return NULL; }
    Bloco *b = (Bloco *)((char *)p - CAB);
    if (b->tam >= n) return p;
    void *q = malloc(n);
    if (!q) return NULL;
    memcpy(q, p, b->tam);
    free(p);
    return q;
}

void *reallocarray(void *p, size_t a, size_t b)
{
    if (b && a > (size_t)-1 / b) { errno = ENOMEM; return NULL; }
    return realloc(p, a * b);
}

void *aligned_alloc(size_t al, size_t n)
{
    if (al <= ALINHA) return malloc(n);
    errno = EINVAL;
    return NULL;
}

int posix_memalign(void **out, size_t al, size_t n)
{
    if (al > ALINHA) return EINVAL;
    *out = malloc(n);
    return *out ? 0 : ENOMEM;
}

size_t malloc_usable_size(void *p)
{
    return p ? ((Bloco *)((char *)p - CAB))->tam : 0;
}
