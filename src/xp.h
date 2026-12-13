/* xp.h — cliente mínimo do protocolo X11 (sem libX11).
 *
 * O TipOS não tem libX11 para musl, então o Toca fala o protocolo
 * direto pelo socket UNIX do Xfbdev. Só o que o desktop usa está aqui.
 */
#ifndef TOCA_XP_H
#define TOCA_XP_H
#include <stdint.h>
#include <stddef.h>

typedef uint32_t XId;

/* Códigos de evento do núcleo do protocolo. */
enum {
    XE_ERRO = 0, XE_RESPOSTA = 1, XE_TECLA = 2, XE_TECLA_SOLTA = 3,
    XE_BOTAO = 4, XE_BOTAO_SOLTO = 5, XE_MOVIMENTO = 6, XE_ENTRA = 7,
    XE_SAI = 8, XE_FOCO_ENTRA = 9, XE_FOCO_SAI = 10, XE_EXPOSE = 12,
    XE_DESTROI = 17, XE_DESMAPEIA = 18, XE_MAPEIA = 19, XE_PEDE_MAPA = 20,
    XE_REPARENT = 21, XE_CONFIGURA = 22, XE_PEDE_CONFIG = 23,
    XE_PROPRIEDADE = 28, XE_MSG_CLIENTE = 33, XE_MAPPING = 34,
};

/* Máscaras de evento. */
enum {
    XM_TECLA = 1 << 0, XM_TECLA_SOLTA = 1 << 1, XM_BOTAO = 1 << 2,
    XM_BOTAO_SOLTO = 1 << 3, XM_ENTRA = 1 << 4, XM_SAI = 1 << 5,
    XM_MOVIMENTO = 1 << 6, XM_EXPOSE = 1 << 15, XM_ESTRUTURA = 1 << 17,
    XM_SUBESTRUTURA = 1 << 19, XM_REDIRECIONA = 1 << 20, XM_FOCO = 1 << 21,
    XM_PROPRIEDADE = 1 << 22,
};

/* Bits de valor do CreateWindow/ChangeWindowAttributes. */
enum {
    XA_FUNDO_PIXMAP = 1 << 0, XA_FUNDO_PIXEL = 1 << 1, XA_BORDA_PIXEL = 1 << 3,
    XA_BIT_GRAVITY = 1 << 4, XA_OVERRIDE = 1 << 9, XA_SAVE_UNDER = 1 << 10,
    XA_EVENTOS = 1 << 11, XA_COLORMAP = 1 << 13, XA_CURSOR = 1 << 14,
};

/* Bits do ConfigureWindow. */
enum { XC_X = 1, XC_Y = 2, XC_W = 4, XC_H = 8, XC_BORDA = 16, XC_IRMAO = 32, XC_PILHA = 64 };

typedef struct {
    uint8_t tipo;           /* código sem o bit de "sintético" */
    uint8_t det;            /* detail: tecla, botão, formato... */
    uint8_t raw[32];
    XId janela, filha, outra;   /* campos usuais, conforme o tipo */
    int16_t x, y, rx, ry, w, h;
    uint16_t estado, mascara, contagem;
    uint32_t tempo, atomo;
} XEvento;

typedef struct {
    int fd;
    uint16_t seq;               /* número do último pedido enviado */
    uint32_t id_base, id_mask, id_prox;
    uint32_t max_pedido;        /* em bytes */
    XId raiz, colormap, visual;
    int largura, altura, prof;
    XId visual32;               /* visual ARGB (0 se não houver) */
    uint8_t kc_min, kc_max;
    uint32_t *keysyms; int ks_por_kc;
    char fornecedor[64];
    uint32_t versao_srv;
    /* extensões */
    int shape_op, composite_op, render_op;
    /* fila de eventos lidos enquanto se esperava respostas */
    XEvento fila[256]; int fila_ini, fila_fim;
    /* buffer de saída */
    uint8_t *out; size_t out_n, out_cap;
    int erros;
} XConn;

extern int xp_verboso;   /* 0 = sem mensagens de diagnóstico no stderr */
int  xp_conecta(XConn *c, const char *display);
void xp_fecha(XConn *c);
void xp_flush(XConn *c);
XId  xp_novo_id(XConn *c);
int  xp_ha_evento(XConn *c);            /* !=0 se há algo para ler */
int  xp_proximo(XConn *c, XEvento *e);  /* bloqueia; 0 se a conexão caiu */
int  xp_tenta(XConn *c, XEvento *e);    /* não bloqueia; 1 se pegou um */
int  xp_espia(XConn *c, XEvento *e);    /* próximo evento sem tirar da fila (não bloqueia) */

/* Pedidos (todos bufferizados; os que têm resposta dão flush e esperam). */
XId  xp_cria_janela(XConn *c, XId pai, int x, int y, int w, int h, int prof,
                    XId visual, uint32_t mask, const uint32_t *vals);
void xp_muda_atributos(XConn *c, XId w, uint32_t mask, const uint32_t *vals);
void xp_destroi(XConn *c, XId w);
void xp_mapeia(XConn *c, XId w);
void xp_desmapeia(XConn *c, XId w);
void xp_reparent(XConn *c, XId w, XId pai, int x, int y);
void xp_save_set(XConn *c, XId w, int inserir);
void xp_configura(XConn *c, XId w, uint16_t mask, const uint32_t *vals);
void xp_move_redim(XConn *c, XId w, int x, int y, int ww, int hh);
void xp_levanta(XConn *c, XId w);
void xp_abaixo_de(XConn *c, XId w, XId irmao);
int  xp_geometria(XConn *c, XId d, int *x, int *y, int *w, int *h);
int  xp_atributos(XConn *c, XId w, int *override, int *mapeada);
int  xp_arvore(XConn *c, XId w, XId *filhos, int max);
XId  xp_atomo(XConn *c, const char *nome);
void xp_prop(XConn *c, XId w, XId prop, XId tipo, int formato, const void *dados, int n);
void xp_prop_apaga(XConn *c, XId w, XId prop);
int  xp_le_prop(XConn *c, XId w, XId prop, XId tipo, void *buf, int max, XId *tipo_real, int *formato);
void xp_envia_evento(XConn *c, XId dest, uint32_t mask, const uint8_t ev[32]);
void xp_msg_cliente(XConn *c, XId w, XId tipo, const uint32_t dados[5]);
void xp_foco(XConn *c, XId w);
void xp_agarra_botao(XConn *c, XId w, int botao, uint16_t mods, int sincrono);
void xp_solta_botao(XConn *c, XId w, int botao, uint16_t mods);
int  xp_agarra_ponteiro(XConn *c, XId w, uint16_t mask);
void xp_solta_ponteiro(XConn *c);
int  xp_agarra_teclado(XConn *c, XId w);
void xp_solta_teclado(XConn *c);
void xp_agarra_tecla(XConn *c, XId w, int kc, uint16_t mods);
void xp_permite(XConn *c, int modo);    /* AllowEvents: 2 = ReplayPointer */
void xp_mata_cliente(XConn *c, XId w);
void xp_limpa(XConn *c, XId w, int x, int y, int ww, int hh, int expose);
XId  xp_cria_pixmap(XConn *c, XId d, int w, int h, int prof);
void xp_libera_pixmap(XConn *c, XId p);
XId  xp_cria_gc(XConn *c, XId d);
void xp_copia(XConn *c, XId src, XId dst, XId gc, int sx, int sy, int dx, int dy, int w, int h);
/* Envia pixels ARGB (32 bits por pixel) quebrando em faixas que cabem no
   limite de pedido do servidor. stride em pixels. */
void xp_imagem(XConn *c, XId d, XId gc, int prof, int dx, int dy, int w, int h,
               const uint32_t *px, int stride);
/* GetImage (ZPixmap, 32 bpp): copia a área para dst (w*h pixels). */
int  xp_le_imagem(XConn *c, XId d, int x, int y, int w, int h, uint32_t *dst);
XId  xp_cria_colormap(XConn *c, XId janela, XId visual);
XId  xp_cursor_fonte(XConn *c, int glifo);
void xp_forma_retangulos(XConn *c, XId w, int tipo, const int16_t *ret, int n);
void xp_forma_reseta(XConn *c, XId w);
int  xp_mapa_teclado(XConn *c);
int  xp_keycode(XConn *c, uint32_t keysym);
uint32_t xp_keysym(XConn *c, int kc, int shift);
int  xp_ponteiro(XConn *c, int *x, int *y);
int  xp_ponteiro_filho(XConn *c, int *x, int *y, XId *filho);   /* filho da raiz sob o ponteiro */
void xp_sync(XConn *c);
void xp_aceleracao(XConn *c, int num, int den, int limiar);

/* Codificação (exposta para os testes automatizados). */
size_t xp_enc_cria_janela(uint8_t *b, XId wid, XId pai, int x, int y, int w, int h,
                          int prof, XId visual, uint32_t mask, const uint32_t *vals);
void xp_decodifica_evento(const uint8_t raw[32], XEvento *e);

#endif
