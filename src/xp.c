/* xp.c — cliente mínimo do protocolo X11 (ver xp.h).
 *
 * Referência: "X Window System Protocol", X Consortium Standard,
 * X Version 11, Release 6.9/7.0. Ordem de bytes: sempre little-endian
 * ('l'), que é a do x86-64 e a do Xfbdev do TipOS.
 */
#include "xp.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

int xp_verboso = 1;
#define LOG(...) do { if (xp_verboso) fprintf(stderr, "[toca/xp] " __VA_ARGS__); } while (0)

static void put8(uint8_t *b, int o, uint32_t v) { b[o] = (uint8_t)v; }
static void put16(uint8_t *b, int o, uint32_t v) { b[o] = v & 0xff; b[o + 1] = (v >> 8) & 0xff; }
static void put32(uint8_t *b, int o, uint32_t v)
{
    b[o] = v & 0xff; b[o + 1] = (v >> 8) & 0xff; b[o + 2] = (v >> 16) & 0xff; b[o + 3] = (v >> 24) & 0xff;
}
static uint16_t get16(const uint8_t *b, int o) { return (uint16_t)(b[o] | (b[o + 1] << 8)); }
static uint32_t get32(const uint8_t *b, int o)
{
    return (uint32_t)b[o] | ((uint32_t)b[o + 1] << 8) | ((uint32_t)b[o + 2] << 16) | ((uint32_t)b[o + 3] << 24);
}
static int pad4(int n) { return (4 - (n & 3)) & 3; }

/* ------------------------------------------------------------ E/S crua */
static int escreve_tudo(int fd, const uint8_t *b, size_t n)
{
    while (n > 0) {
        ssize_t r = write(fd, b, n);
        if (r < 0) {
            if (errno == EINTR || errno == EAGAIN) { usleep(1000); continue; }
            return -1;
        }
        b += r; n -= (size_t)r;
    }
    return 0;
}

static int le_tudo(int fd, uint8_t *b, size_t n)
{
    while (n > 0) {
        ssize_t r = read(fd, b, n);
        if (r < 0) {
            if (errno == EINTR || errno == EAGAIN) {
                struct pollfd p = { fd, POLLIN, 0 };
                poll(&p, 1, 50);
                continue;
            }
            return -1;
        }
        if (r == 0) return -1;
        b += r; n -= (size_t)r;
    }
    return 0;
}

void xp_flush(XConn *c)
{
    if (c->out_n && c->fd >= 0) {
        if (escreve_tudo(c->fd, c->out, c->out_n) < 0) LOG("falha ao escrever no socket\n");
    }
    c->out_n = 0;
}

/* Reserva n bytes no buffer de saída (já conta um pedido novo). */
static uint8_t *pede(XConn *c, size_t n)
{
    if (c->out_n + n > c->out_cap) {
        xp_flush(c);
        if (n > c->out_cap) {
            free(c->out);
            c->out_cap = n + 4096;
            c->out = malloc(c->out_cap);
        }
    }
    uint8_t *b = c->out + c->out_n;
    memset(b, 0, n);
    c->out_n += n;
    c->seq++;
    return b;
}

/* ------------------------------------------------------------ eventos */
void xp_decodifica_evento(const uint8_t r[32], XEvento *e)
{
    memset(e, 0, sizeof *e);
    memcpy(e->raw, r, 32);
    e->tipo = r[0] & 0x7f;
    e->det = r[1];
    switch (e->tipo) {
    case XE_TECLA: case XE_TECLA_SOLTA: case XE_BOTAO: case XE_BOTAO_SOLTO:
    case XE_MOVIMENTO: case XE_ENTRA: case XE_SAI:
        e->tempo = get32(r, 4); e->outra = get32(r, 8); e->janela = get32(r, 12);
        e->filha = get32(r, 16);
        e->rx = (int16_t)get16(r, 20); e->ry = (int16_t)get16(r, 22);
        e->x = (int16_t)get16(r, 24); e->y = (int16_t)get16(r, 26);
        e->estado = get16(r, 28);
        break;
    case XE_FOCO_ENTRA: case XE_FOCO_SAI:
        e->janela = get32(r, 4);
        break;
    case XE_EXPOSE:
        e->janela = get32(r, 4);
        e->x = (int16_t)get16(r, 8); e->y = (int16_t)get16(r, 10);
        e->w = (int16_t)get16(r, 12); e->h = (int16_t)get16(r, 14);
        e->contagem = get16(r, 16);
        break;
    case XE_DESTROI: case XE_MAPEIA:
        e->outra = get32(r, 4); e->janela = get32(r, 8);
        break;
    case XE_DESMAPEIA:
        e->outra = get32(r, 4); e->janela = get32(r, 8); e->contagem = r[12];
        break;
    case XE_PEDE_MAPA:
        e->outra = get32(r, 4); e->janela = get32(r, 8);
        break;
    case XE_REPARENT:
        e->outra = get32(r, 4); e->janela = get32(r, 8); e->filha = get32(r, 12);
        break;
    case XE_CONFIGURA:
        e->outra = get32(r, 4); e->janela = get32(r, 8); e->filha = get32(r, 12);
        e->x = (int16_t)get16(r, 16); e->y = (int16_t)get16(r, 18);
        e->w = (int16_t)get16(r, 20); e->h = (int16_t)get16(r, 22);
        break;
    case XE_PEDE_CONFIG:
        e->outra = get32(r, 4); e->janela = get32(r, 8); e->filha = get32(r, 12);
        e->x = (int16_t)get16(r, 16); e->y = (int16_t)get16(r, 18);
        e->w = (int16_t)get16(r, 20); e->h = (int16_t)get16(r, 22);
        e->mascara = get16(r, 26);
        break;
    case XE_PROPRIEDADE:
        e->janela = get32(r, 4); e->atomo = get32(r, 8); e->tempo = get32(r, 12);
        e->estado = r[16];
        break;
    case XE_MSG_CLIENTE:
        e->janela = get32(r, 4); e->atomo = get32(r, 8);
        break;
    default:
        break;
    }
}

static void enfileira(XConn *c, const uint8_t r[32])
{
    int prox = (c->fila_fim + 1) % 256;
    if (prox == c->fila_ini) c->fila_ini = (c->fila_ini + 1) % 256; /* descarta o mais velho */
    xp_decodifica_evento(r, &c->fila[c->fila_fim]);
    c->fila_fim = prox;
}

static const char *nome_erro(int cod)
{
    static const char *n[] = { "?", "Request", "Value", "Window", "Pixmap", "Atom", "Cursor",
        "Font", "Match", "Drawable", "Access", "Alloc", "Colormap", "GContext", "IDChoice",
        "Name", "Length", "Implementation" };
    return (cod > 0 && cod < 18) ? n[cod] : "extensão";
}

/* Lê um pacote. Devolve 0 = evento enfileirado, 1 = resposta (em *resp,
   malloc), 2 = erro, -1 = conexão caiu. */
static int le_pacote(XConn *c, uint8_t cab[32], uint8_t **resp)
{
    if (le_tudo(c->fd, cab, 32) < 0) return -1;
    if (cab[0] == XE_RESPOSTA || (cab[0] & 0x7f) == 35) {
        uint32_t extra = get32(cab, 4) * 4;
        uint8_t *b = malloc(32 + extra);
        memcpy(b, cab, 32);
        if (extra && le_tudo(c->fd, b + 32, extra) < 0) { free(b); return -1; }
        if (cab[0] != XE_RESPOSTA) { free(b); return 0; } /* GenericEvent: ignorado */
        *resp = b;
        return 1;
    }
    if (cab[0] == XE_ERRO) {
        c->erros++;
        if (c->erros < 40)
            LOG("erro X Bad%s (cod %d) seq %u valor 0x%x pedido %d.%d\n", nome_erro(cab[1]), cab[1],
                get16(cab, 2), get32(cab, 4), cab[10], get16(cab, 8));
        return 2;
    }
    enfileira(c, cab);
    return 0;
}

/* Espera a resposta do último pedido enviado. NULL se veio erro. */
static uint8_t *espera_resposta(XConn *c)
{
    uint16_t alvo = c->seq;
    xp_flush(c);
    for (;;) {
        uint8_t cab[32]; uint8_t *r = NULL;
        int k = le_pacote(c, cab, &r);
        if (k < 0) return NULL;
        if (k == 1) {
            if (get16(r, 2) == alvo) return r;
            free(r);
        } else if (k == 2 && get16(cab, 2) == alvo) {
            return NULL;
        }
    }
}

int xp_ha_evento(XConn *c)
{
    if (c->fila_ini != c->fila_fim) return 1;
    xp_flush(c);
    struct pollfd p = { c->fd, POLLIN, 0 };
    return poll(&p, 1, 0) > 0;
}

int xp_proximo(XConn *c, XEvento *e)
{
    for (;;) {
        if (c->fila_ini != c->fila_fim) {
            *e = c->fila[c->fila_ini];
            c->fila_ini = (c->fila_ini + 1) % 256;
            return 1;
        }
        xp_flush(c);
        uint8_t cab[32]; uint8_t *r = NULL;
        int k = le_pacote(c, cab, &r);
        if (k < 0) return 0;
        if (k == 1) free(r);
    }
}

int xp_espia(XConn *c, XEvento *e)
{
    /* puxa para a fila o que já chegou no socket, sem bloquear */
    for (;;) {
        struct pollfd p = { c->fd, POLLIN, 0 };
        if (poll(&p, 1, 0) <= 0 || !(p.revents & POLLIN)) break;
        uint8_t cab[32]; uint8_t *r = NULL;
        int k = le_pacote(c, cab, &r);
        if (k < 0) break;
        if (k == 1) free(r);
        if (k == 0) break;
    }
    if (c->fila_ini == c->fila_fim) return 0;
    *e = c->fila[c->fila_ini];
    return 1;
}

int xp_tenta(XConn *c, XEvento *e)
{
    if (!xp_ha_evento(c)) return 0;
    return xp_proximo(c, e);
}

/* ------------------------------------------------------------ conexão */
static void acha_extensoes(XConn *c);

int xp_conecta(XConn *c, const char *display)
{
    memset(c, 0, sizeof *c);
    c->fd = -1;
    int num = 0;
    if (display) {
        const char *p = strchr(display, ':');
        if (p) num = atoi(p + 1);
    }
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof sa.sun_path, "/tmp/.X11-unix/X%d", num);
    c->fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (c->fd < 0) { LOG("socket(): %s\n", strerror(errno)); return -1; }
    if (connect(c->fd, (struct sockaddr *)&sa, sizeof sa) < 0) {
        LOG("connect(%s): %s\n", sa.sun_path, strerror(errno));
        close(c->fd); c->fd = -1;
        return -1;
    }
    c->out_cap = 65536;
    c->out = malloc(c->out_cap);

    uint8_t ini[12] = { 'l', 0, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    if (escreve_tudo(c->fd, ini, 12) < 0) return -1;
    uint8_t cab[8];
    if (le_tudo(c->fd, cab, 8) < 0) return -1;
    uint32_t n = get16(cab, 6) * 4;
    uint8_t *b = malloc(n + 8);
    if (le_tudo(c->fd, b, n) < 0) { free(b); return -1; }
    if (cab[0] != 1) {
        LOG("servidor recusou a conexão: %.*s\n", cab[1], (char *)b);
        free(b);
        return -1;
    }
    c->versao_srv = get32(b, 0);
    c->id_base = get32(b, 4);
    c->id_mask = get32(b, 8);
    int vlen = get16(b, 16);
    c->max_pedido = get16(b, 18) * 4u;
    int nscr = b[20], nfmt = b[21];
    c->kc_min = b[26]; c->kc_max = b[27];
    int off = 32;
    snprintf(c->fornecedor, sizeof c->fornecedor, "%.*s", vlen < 63 ? vlen : 63, (char *)b + off);
    off += vlen + pad4(vlen);
    off += nfmt * 8;
    if (nscr < 1) { free(b); return -1; }
    /* Primeira tela. */
    c->raiz = get32(b, off);
    c->colormap = get32(b, off + 4);
    c->largura = get16(b, off + 20);
    c->altura = get16(b, off + 22);
    c->visual = get32(b, off + 32);
    c->prof = b[off + 38];
    int ndep = b[off + 39];
    off += 40;
    for (int d = 0; d < ndep; d++) {
        int prof = b[off];
        int nv = get16(b, off + 2);
        off += 8;
        for (int v = 0; v < nv; v++) {
            uint32_t vid = get32(b, off);
            int classe = b[off + 4];
            if (prof == 32 && classe == 4 && !c->visual32) c->visual32 = vid;
            off += 24;
        }
    }
    free(b);
    acha_extensoes(c);
    LOG("conectado: %s (release %u), %dx%d prof %d, visual ARGB %s, max pedido %u\n",
        c->fornecedor, c->versao_srv, c->largura, c->altura, c->prof,
        c->visual32 ? "sim" : "não", c->max_pedido);
    return 0;
}

void xp_fecha(XConn *c)
{
    xp_flush(c);
    if (c->fd >= 0) close(c->fd);
    c->fd = -1;
    free(c->out); c->out = NULL;
    free(c->keysyms); c->keysyms = NULL;
}

XId xp_novo_id(XConn *c)
{
    uint32_t inc = c->id_mask & (~c->id_mask + 1); /* menor bit da máscara */
    c->id_prox += inc;
    return c->id_base | (c->id_prox & c->id_mask);
}

static int consulta_extensao(XConn *c, const char *nome)
{
    int n = (int)strlen(nome);
    uint8_t *b = pede(c, 8 + n + pad4(n));
    put8(b, 0, 98); put16(b, 2, (8 + n + pad4(n)) / 4); put16(b, 4, n);
    memcpy(b + 8, nome, n);
    uint8_t *r = espera_resposta(c);
    int op = 0;
    if (r && r[8]) op = r[9];
    free(r);
    return op;
}

static void acha_extensoes(XConn *c)
{
    c->shape_op = consulta_extensao(c, "SHAPE");
    c->composite_op = consulta_extensao(c, "Composite");
    c->render_op = consulta_extensao(c, "RENDER");
    if (c->composite_op) {
        /* CompositeQueryVersion: ativa a extensão para este cliente. */
        uint8_t *b = pede(c, 12);
        put8(b, 0, c->composite_op); put8(b, 1, 0); put16(b, 2, 3);
        put32(b, 4, 0); put32(b, 8, 4);
        free(espera_resposta(c));
    }
}

void xp_sync(XConn *c)
{
    /* GetInputFocus como pedido de ida e volta. */
    uint8_t *b = pede(c, 4);
    put8(b, 0, 43); put16(b, 2, 1);
    free(espera_resposta(c));
}

/* ------------------------------------------------------------ janelas */
static int conta_bits(uint32_t m) { int n = 0; while (m) { n += m & 1; m >>= 1; } return n; }

size_t xp_enc_cria_janela(uint8_t *b, XId wid, XId pai, int x, int y, int w, int h,
                          int prof, XId visual, uint32_t mask, const uint32_t *vals)
{
    int nv = conta_bits(mask);
    size_t tam = 32 + 4 * (size_t)nv;
    put8(b, 0, 1); put8(b, 1, prof); put16(b, 2, (uint32_t)tam / 4);
    put32(b, 4, wid); put32(b, 8, pai);
    put16(b, 12, (uint16_t)x); put16(b, 14, (uint16_t)y);
    put16(b, 16, w < 1 ? 1 : w); put16(b, 18, h < 1 ? 1 : h);
    put16(b, 20, 0); put16(b, 22, 1 /* InputOutput */);
    put32(b, 24, visual); put32(b, 28, mask);
    for (int i = 0; i < nv; i++) put32(b, 32 + 4 * i, vals[i]);
    return tam;
}

XId xp_cria_janela(XConn *c, XId pai, int x, int y, int w, int h, int prof,
                   XId visual, uint32_t mask, const uint32_t *vals)
{
    XId id = xp_novo_id(c);
    uint8_t *b = pede(c, 32 + 4 * conta_bits(mask));
    xp_enc_cria_janela(b, id, pai, x, y, w, h, prof, visual, mask, vals);
    return id;
}

void xp_muda_atributos(XConn *c, XId w, uint32_t mask, const uint32_t *vals)
{
    int nv = conta_bits(mask);
    uint8_t *b = pede(c, 12 + 4 * nv);
    put8(b, 0, 2); put16(b, 2, 3 + nv); put32(b, 4, w); put32(b, 8, mask);
    for (int i = 0; i < nv; i++) put32(b, 12 + 4 * i, vals[i]);
}

static void pedido_janela(XConn *c, int op, int dado, XId w)
{
    uint8_t *b = pede(c, 8);
    put8(b, 0, op); put8(b, 1, dado); put16(b, 2, 2); put32(b, 4, w);
}

void xp_destroi(XConn *c, XId w) { pedido_janela(c, 4, 0, w); }
void xp_save_set(XConn *c, XId w, int inserir) { pedido_janela(c, 6, inserir ? 0 : 1, w); }
void xp_mapeia(XConn *c, XId w) { pedido_janela(c, 8, 0, w); }
void xp_desmapeia(XConn *c, XId w) { pedido_janela(c, 10, 0, w); }
void xp_mata_cliente(XConn *c, XId w) { pedido_janela(c, 113, 0, w); }

void xp_reparent(XConn *c, XId w, XId pai, int x, int y)
{
    uint8_t *b = pede(c, 16);
    put8(b, 0, 7); put16(b, 2, 4); put32(b, 4, w); put32(b, 8, pai);
    put16(b, 12, (uint16_t)x); put16(b, 14, (uint16_t)y);
}

void xp_configura(XConn *c, XId w, uint16_t mask, const uint32_t *vals)
{
    int nv = conta_bits(mask);
    uint8_t *b = pede(c, 12 + 4 * nv);
    put8(b, 0, 12); put16(b, 2, 3 + nv); put32(b, 4, w); put16(b, 8, mask);
    for (int i = 0; i < nv; i++) put32(b, 12 + 4 * i, vals[i]);
}

void xp_move_redim(XConn *c, XId w, int x, int y, int ww, int hh)
{
    uint32_t v[4] = { (uint32_t)x, (uint32_t)y, (uint32_t)(ww < 1 ? 1 : ww), (uint32_t)(hh < 1 ? 1 : hh) };
    xp_configura(c, w, XC_X | XC_Y | XC_W | XC_H, v);
}

void xp_levanta(XConn *c, XId w)
{
    uint32_t v = 0; /* Above */
    xp_configura(c, w, XC_PILHA, &v);
}

void xp_abaixo_de(XConn *c, XId w, XId irmao)
{
    uint32_t v[2] = { irmao, 1 /* Below */ };
    xp_configura(c, w, XC_IRMAO | XC_PILHA, v);
}

int xp_geometria(XConn *c, XId d, int *x, int *y, int *w, int *h)
{
    uint8_t *b = pede(c, 8);
    put8(b, 0, 14); put16(b, 2, 2); put32(b, 4, d);
    uint8_t *r = espera_resposta(c);
    if (!r) return -1;
    if (x) *x = (int16_t)get16(r, 12);
    if (y) *y = (int16_t)get16(r, 14);
    if (w) *w = get16(r, 16);
    if (h) *h = get16(r, 18);
    free(r);
    return 0;
}

int xp_atributos(XConn *c, XId w, int *override, int *mapeada)
{
    uint8_t *b = pede(c, 8);
    put8(b, 0, 3); put16(b, 2, 2); put32(b, 4, w);
    uint8_t *r = espera_resposta(c);
    if (!r) return -1;
    if (mapeada) *mapeada = r[26] == 2; /* IsViewable */
    if (override) *override = r[27];
    free(r);
    return 0;
}

int xp_arvore(XConn *c, XId w, XId *filhos, int max)
{
    uint8_t *b = pede(c, 8);
    put8(b, 0, 15); put16(b, 2, 2); put32(b, 4, w);
    uint8_t *r = espera_resposta(c);
    if (!r) return 0;
    int n = get16(r, 16);
    if (n > max) n = max;
    for (int i = 0; i < n; i++) filhos[i] = get32(r, 32 + 4 * i);
    free(r);
    return n;
}

XId xp_atomo(XConn *c, const char *nome)
{
    int n = (int)strlen(nome);
    uint8_t *b = pede(c, 8 + n + pad4(n));
    put8(b, 0, 16); put8(b, 1, 0); put16(b, 2, (8 + n + pad4(n)) / 4); put16(b, 4, n);
    memcpy(b + 8, nome, n);
    uint8_t *r = espera_resposta(c);
    XId a = r ? get32(r, 8) : 0;
    free(r);
    return a;
}

void xp_prop(XConn *c, XId w, XId prop, XId tipo, int formato, const void *dados, int n)
{
    int bytes = n * (formato / 8);
    uint8_t *b = pede(c, 24 + bytes + pad4(bytes));
    put8(b, 0, 18); put8(b, 1, 0 /* Replace */); put16(b, 2, (24 + bytes + pad4(bytes)) / 4);
    put32(b, 4, w); put32(b, 8, prop); put32(b, 12, tipo); put8(b, 16, formato);
    put32(b, 20, n);
    if (bytes) memcpy(b + 24, dados, bytes);
}

void xp_prop_apaga(XConn *c, XId w, XId prop)
{
    uint8_t *b = pede(c, 12);
    put8(b, 0, 19); put16(b, 2, 3); put32(b, 4, w); put32(b, 8, prop);
}

int xp_le_prop(XConn *c, XId w, XId prop, XId tipo, void *buf, int max, XId *tipo_real, int *formato)
{
    uint8_t *b = pede(c, 24);
    put8(b, 0, 20); put8(b, 1, 0); put16(b, 2, 6); put32(b, 4, w); put32(b, 8, prop);
    put32(b, 12, tipo); put32(b, 16, 0); put32(b, 20, (uint32_t)(max + 3) / 4);
    uint8_t *r = espera_resposta(c);
    if (!r) return -1;
    int fmt = r[1];
    if (tipo_real) *tipo_real = get32(r, 8);
    if (formato) *formato = fmt;
    int n = (int)get32(r, 16);
    int bytes = n * (fmt / 8);
    if (fmt == 0) { free(r); return -1; }
    if (bytes > max) bytes = max;
    memcpy(buf, r + 32, bytes);
    free(r);
    return n;
}

void xp_envia_evento(XConn *c, XId dest, uint32_t mask, const uint8_t ev[32])
{
    uint8_t *b = pede(c, 44);
    put8(b, 0, 25); put8(b, 1, 0); put16(b, 2, 11); put32(b, 4, dest); put32(b, 8, mask);
    memcpy(b + 12, ev, 32);
}

void xp_msg_cliente(XConn *c, XId w, XId tipo, const uint32_t dados[5])
{
    uint8_t ev[32] = { 0 };
    put8(ev, 0, XE_MSG_CLIENTE); put8(ev, 1, 32); put32(ev, 4, w); put32(ev, 8, tipo);
    for (int i = 0; i < 5; i++) put32(ev, 12 + 4 * i, dados[i]);
    xp_envia_evento(c, w, 0, ev);
}

void xp_foco(XConn *c, XId w)
{
    uint8_t *b = pede(c, 12);
    put8(b, 0, 42); put8(b, 1, 1 /* RevertToPointerRoot */); put16(b, 2, 3);
    put32(b, 4, w); put32(b, 8, 0 /* CurrentTime */);
}

void xp_agarra_botao(XConn *c, XId w, int botao, uint16_t mods, int sincrono)
{
    uint8_t *b = pede(c, 24);
    put8(b, 0, 28); put8(b, 1, 0); put16(b, 2, 6); put32(b, 4, w);
    put16(b, 8, XM_BOTAO | XM_BOTAO_SOLTO);
    put8(b, 10, sincrono ? 0 : 1); put8(b, 11, 1);
    put32(b, 12, 0); put32(b, 16, 0); put8(b, 20, botao); put16(b, 22, mods);
}

void xp_solta_botao(XConn *c, XId w, int botao, uint16_t mods)
{
    uint8_t *b = pede(c, 12);
    put8(b, 0, 29); put8(b, 1, botao); put16(b, 2, 3); put32(b, 4, w); put16(b, 8, mods);
}

int xp_agarra_ponteiro(XConn *c, XId w, uint16_t mask)
{
    uint8_t *b = pede(c, 24);
    put8(b, 0, 26); put8(b, 1, 0); put16(b, 2, 6); put32(b, 4, w); put16(b, 8, mask);
    put8(b, 10, 1); put8(b, 11, 1); put32(b, 12, 0); put32(b, 16, 0); put32(b, 20, 0);
    uint8_t *r = espera_resposta(c);
    int ok = r && r[1] == 0;
    free(r);
    return ok;
}

void xp_solta_ponteiro(XConn *c)
{
    uint8_t *b = pede(c, 8);
    put8(b, 0, 27); put16(b, 2, 2); put32(b, 4, 0);
}

int xp_agarra_teclado(XConn *c, XId w)
{
    uint8_t *b = pede(c, 16);
    put8(b, 0, 31); put8(b, 1, 0); put16(b, 2, 4); put32(b, 4, w); put32(b, 8, 0);
    put8(b, 12, 1); put8(b, 13, 1);
    uint8_t *r = espera_resposta(c);
    int ok = r && r[1] == 0;
    free(r);
    return ok;
}

void xp_solta_teclado(XConn *c)
{
    uint8_t *b = pede(c, 8);
    put8(b, 0, 32); put16(b, 2, 2); put32(b, 4, 0);
}

void xp_agarra_tecla(XConn *c, XId w, int kc, uint16_t mods)
{
    if (kc <= 0) return;
    uint8_t *b = pede(c, 16);
    put8(b, 0, 33); put8(b, 1, 1); put16(b, 2, 4); put32(b, 4, w); put16(b, 8, mods);
    put8(b, 10, kc); put8(b, 11, 1); put8(b, 12, 1);
}

void xp_permite(XConn *c, int modo)
{
    uint8_t *b = pede(c, 8);
    put8(b, 0, 35); put8(b, 1, modo); put16(b, 2, 2); put32(b, 4, 0);
}

void xp_limpa(XConn *c, XId w, int x, int y, int ww, int hh, int expose)
{
    uint8_t *b = pede(c, 16);
    put8(b, 0, 61); put8(b, 1, expose ? 1 : 0); put16(b, 2, 4); put32(b, 4, w);
    put16(b, 8, x); put16(b, 10, y); put16(b, 12, ww); put16(b, 14, hh);
}

XId xp_cria_pixmap(XConn *c, XId d, int w, int h, int prof)
{
    XId id = xp_novo_id(c);
    uint8_t *b = pede(c, 16);
    put8(b, 0, 53); put8(b, 1, prof); put16(b, 2, 4); put32(b, 4, id); put32(b, 8, d);
    put16(b, 12, w < 1 ? 1 : w); put16(b, 14, h < 1 ? 1 : h);
    return id;
}

void xp_libera_pixmap(XConn *c, XId p) { pedido_janela(c, 54, 0, p); }

XId xp_cria_gc(XConn *c, XId d)
{
    XId id = xp_novo_id(c);
    uint8_t *b = pede(c, 20);
    put8(b, 0, 55); put16(b, 2, 5); put32(b, 4, id); put32(b, 8, d);
    put32(b, 12, 1u << 16 /* graphics-exposures */); put32(b, 16, 0);
    return id;
}

void xp_copia(XConn *c, XId src, XId dst, XId gc, int sx, int sy, int dx, int dy, int w, int h)
{
    uint8_t *b = pede(c, 28);
    put8(b, 0, 62); put16(b, 2, 7); put32(b, 4, src); put32(b, 8, dst); put32(b, 12, gc);
    put16(b, 16, sx); put16(b, 18, sy); put16(b, 20, dx); put16(b, 22, dy);
    put16(b, 24, w); put16(b, 26, h);
}

void xp_imagem(XConn *c, XId d, XId gc, int prof, int dx, int dy, int w, int h,
               const uint32_t *px, int stride)
{
    if (w <= 0 || h <= 0) return;
    uint32_t limite = c->max_pedido ? c->max_pedido : 262140;
    if (limite > 256 * 1024) limite = 256 * 1024;
    int linhas = (int)((limite - 24) / ((uint32_t)w * 4));
    if (linhas < 1) linhas = 1;
    for (int y = 0; y < h; y += linhas) {
        int n = (h - y < linhas) ? h - y : linhas;
        size_t bytes = (size_t)w * n * 4;
        uint8_t *b = pede(c, 24 + bytes);
        put8(b, 0, 72); put8(b, 1, 2 /* ZPixmap */); put16(b, 2, (uint32_t)(24 + bytes) / 4);
        put32(b, 4, d); put32(b, 8, gc); put16(b, 12, w); put16(b, 14, n);
        put16(b, 16, dx); put16(b, 18, dy + y); put8(b, 20, 0); put8(b, 21, prof);
        for (int k = 0; k < n; k++)
            memcpy(b + 24 + (size_t)k * w * 4, px + (size_t)(y + k) * stride, (size_t)w * 4);
        if (bytes > 32768) xp_flush(c);
    }
}

int xp_le_imagem(XConn *c, XId d, int x, int y, int w, int h, uint32_t *dst)
{
    if (w <= 0 || h <= 0) return -1;
    /* em faixas, para a resposta caber folgada no limite do servidor */
    int linhas = (int)(200000 / ((uint32_t)w * 4));
    if (linhas < 1) linhas = 1;
    for (int y0 = 0; y0 < h; y0 += linhas) {
        int n = h - y0 < linhas ? h - y0 : linhas;
        uint8_t *b = pede(c, 20);
        put8(b, 0, 73); put8(b, 1, 2 /* ZPixmap */); put16(b, 2, 5); put32(b, 4, d);
        put16(b, 8, x); put16(b, 10, y + y0); put16(b, 12, w); put16(b, 14, n);
        put32(b, 16, 0xffffffffu);
        uint8_t *r = espera_resposta(c);
        if (!r) return -1;
        uint32_t bytes = get32(r, 4) * 4;
        uint32_t precisa = (uint32_t)w * n * 4;
        memcpy(dst + (size_t)y0 * w, r + 32, bytes < precisa ? bytes : precisa);
        free(r);
    }
    return 0;
}

XId xp_cria_colormap(XConn *c, XId janela, XId visual)
{
    XId id = xp_novo_id(c);
    uint8_t *b = pede(c, 16);
    put8(b, 0, 78); put8(b, 1, 0); put16(b, 2, 4); put32(b, 4, id); put32(b, 8, janela);
    put32(b, 12, visual);
    return id;
}

XId xp_cursor_fonte(XConn *c, int glifo)
{
    static XId fonte = 0;
    if (!fonte) {
        fonte = xp_novo_id(c);
        const char *nome = "cursor";
        int n = 6;
        uint8_t *b = pede(c, 12 + n + pad4(n));
        put8(b, 0, 45); put16(b, 2, (12 + n + pad4(n)) / 4); put32(b, 4, fonte); put16(b, 8, n);
        memcpy(b + 12, nome, n);
    }
    XId id = xp_novo_id(c);
    uint8_t *b = pede(c, 32);
    put8(b, 0, 94); put16(b, 2, 8); put32(b, 4, id); put32(b, 8, fonte); put32(b, 12, fonte);
    put16(b, 16, glifo); put16(b, 18, glifo + 1);
    put16(b, 20, 0); put16(b, 22, 0); put16(b, 24, 0);             /* frente preta */
    put16(b, 26, 0xffff); put16(b, 28, 0xffff); put16(b, 30, 0xffff); /* fundo branco */
    return id;
}

void xp_forma_retangulos(XConn *c, XId w, int tipo, const int16_t *ret, int n)
{
    if (!c->shape_op) return;
    uint8_t *b = pede(c, 16 + 8 * n);
    put8(b, 0, c->shape_op); put8(b, 1, 1 /* ShapeRectangles */); put16(b, 2, 4 + 2 * n);
    put8(b, 4, 0 /* Set */); put8(b, 5, tipo); put8(b, 6, 0); put32(b, 8, w);
    put16(b, 12, 0); put16(b, 14, 0);
    for (int i = 0; i < n; i++) {
        put16(b, 16 + 8 * i, ret[4 * i]); put16(b, 18 + 8 * i, ret[4 * i + 1]);
        put16(b, 20 + 8 * i, ret[4 * i + 2]); put16(b, 22 + 8 * i, ret[4 * i + 3]);
    }
}

void xp_forma_reseta(XConn *c, XId w)
{
    if (!c->shape_op) return;
    uint8_t *b = pede(c, 20);
    put8(b, 0, c->shape_op); put8(b, 1, 2 /* ShapeMask */); put16(b, 2, 5);
    put8(b, 4, 0); put8(b, 5, 0); put32(b, 8, w); put32(b, 16, 0 /* None */);
}

int xp_mapa_teclado(XConn *c)
{
    int n = c->kc_max - c->kc_min + 1;
    uint8_t *b = pede(c, 8);
    put8(b, 0, 101); put16(b, 2, 2); put8(b, 4, c->kc_min); put8(b, 5, n);
    uint8_t *r = espera_resposta(c);
    if (!r) return -1;
    c->ks_por_kc = r[1];
    free(c->keysyms);
    c->keysyms = malloc(sizeof(uint32_t) * n * c->ks_por_kc);
    for (int i = 0; i < n * c->ks_por_kc; i++) c->keysyms[i] = get32(r, 32 + 4 * i);
    free(r);
    return 0;
}

int xp_keycode(XConn *c, uint32_t keysym)
{
    if (!c->keysyms) return 0;
    int n = c->kc_max - c->kc_min + 1;
    for (int k = 0; k < n; k++)
        for (int j = 0; j < c->ks_por_kc && j < 2; j++)
            if (c->keysyms[k * c->ks_por_kc + j] == keysym) return k + c->kc_min;
    return 0;
}

uint32_t xp_keysym(XConn *c, int kc, int shift)
{
    if (!c->keysyms || kc < c->kc_min || kc > c->kc_max) return 0;
    uint32_t *l = c->keysyms + (kc - c->kc_min) * c->ks_por_kc;
    uint32_t s = (shift && c->ks_por_kc > 1 && l[1]) ? l[1] : l[0];
    /* letra minúscula com shift sem coluna 2: converte */
    if (shift && s == l[0] && s >= 'a' && s <= 'z') s -= 32;
    return s;
}

int xp_ponteiro_filho(XConn *c, int *x, int *y, XId *filho)
{
    uint8_t *b = pede(c, 8);
    put8(b, 0, 38); put16(b, 2, 2); put32(b, 4, c->raiz);
    uint8_t *r = espera_resposta(c);
    if (!r) return -1;
    *x = (int16_t)get16(r, 16); *y = (int16_t)get16(r, 18);
    *filho = get32(r, 12);
    free(r);
    return 0;
}

int xp_ponteiro(XConn *c, int *x, int *y)
{
    uint8_t *b = pede(c, 8);
    put8(b, 0, 38); put16(b, 2, 2); put32(b, 4, c->raiz);
    uint8_t *r = espera_resposta(c);
    if (!r) return -1;
    *x = (int16_t)get16(r, 16); *y = (int16_t)get16(r, 18);
    free(r);
    return 0;
}

void xp_aceleracao(XConn *c, int num, int den, int limiar)
{
    /* ChangePointerControl */
    uint8_t *b = pede(c, 12);
    put8(b, 0, 105); put16(b, 2, 3); put16(b, 4, num); put16(b, 6, den); put16(b, 8, limiar);
    put8(b, 10, 1); put8(b, 11, 1);
}
