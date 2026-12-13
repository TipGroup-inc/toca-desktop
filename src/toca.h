/* toca.h — estado compartilhado do Toca Desktop. */
#ifndef TOCA_H
#define TOCA_H
#include <stdint.h>
#include <stdio.h>
#include "pincel.h"
#include "xp.h"
#include "ui.h"

#define TOCA_VERSAO "0.1.0"
void toca_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#define LOG(...) toca_log(__VA_ARGS__)

#define MAX_AREAS 4
#define ALT_PAINEL 40
#define ALT_TITULO 26
#define BORDA 4
#define SOMBRA 14

/* ------------------------------------------------------------ Tela */
/* Janela desenhada pelo Toca: superfície local + pixmap no servidor.
   Só a região "suja" sobe pelo socket; o Expose copia do pixmap. */
typedef struct Tela {
    XId win, pix;
    int prof;                 /* 24 ou 32 */
    Sup *s;
    Ret sujo;
    uint32_t fundo;           /* base opaca quando prof == 24 */
    /* fundo por pixel quando prof == 24 (ex.: painel sobre o papel) */
    uint32_t (*fundo_px)(int x, int y);
    int ox, oy;               /* posição na tela (para fundo_px) */
    /* pseudo-transparência (como no KDE 3): o que estava embaixo da
       janela, capturado com GetImage antes de mapear */
    uint32_t *captura;
    int cap_w, cap_h;
} Tela;

int  tela_cria(Tela *t, XId pai, int x, int y, int w, int h, int translucida, int override, uint32_t eventos);
/* captura a área (x,y,w,h) da tela como fundo (antes de mapear) */
void tela_captura(Tela *t, XId origem, int w, int h);
void tela_redim(Tela *t, int w, int h);
void tela_suja(Tela *t, int x, int y, int w, int h);
void tela_suja_tudo(Tela *t);
void tela_envia(Tela *t);
void tela_expose(Tela *t, int x, int y, int w, int h);
void tela_destroi(Tela *t);

/* ------------------------------------------------------------ clientes */
typedef struct App App;

typedef struct Cliente {
    XId win, frame, sombra;
    XId sombra_pix[4];        /* bordas da sombra: cima, baixo, esquerda, direita */
    int sombra_mapeada;
    XId deco;                 /* pixmap da barra de título */
    int x, y, w, h;           /* frame: posição; cliente: tamanho */
    int area;
    int minimizada, maximizada;
    int sx, sy, sw, sh;       /* geometria antes de maximizar */
    char titulo[160];
    int titulo_padrao;        /* título inventado pelo Toca (sem WM_NAME) */
    const Icone *ic16, *ic22;
    int aceita_delete;
    int ignora_unmap;
    int mapeada;
    struct Interno *interno;  /* app interno do Toca (ou NULL) */
    int hover_botao;          /* botão da barra sob o ponteiro (0 = nenhum) */
    struct Cliente *prox;
} Cliente;

/* App interno (Central, Monitor, Sobre): janela própria gerida como cliente. */
typedef struct Interno {
    Tela tela;
    const App *app;
    void (*desenha)(struct Interno *);
    void (*clique)(struct Interno *, int x, int y, int botao);
    void (*move)(struct Interno *, int x, int y);
    void (*tecla)(struct Interno *, uint32_t keysym, int ch);
    void (*tick)(struct Interno *);
    int hover;
    int dados[8];
    /* modelo novo, em modo imediato (ui.h): o app só desenha o quadro */
    void (*quadro)(struct Interno *, struct Ui *);
    /* algo foi solto sobre a janela (arrastar e soltar entre apps) */
    void (*soltar)(struct Interno *, int tipo, const char *dados, int x, int y);
    /* a janela vai fechar: libere o estado do app aqui */
    void (*fechando)(struct Interno *);
    void *estado;              /* estado do app (cada app define o seu) */
    struct Ui *ui;
    uint32_t *anterior;        /* quadro anterior, para mandar só a diferença */
    struct Dialogo *dlg;       /* diálogo modal aberto (ou NULL) */
    long ultimo_clique;        /* tempo X do último clique (duplo clique) */
    int uc_x, uc_y;
} Interno;

/* ------------------------------------------------------------ catálogo */
struct App {
    const char *id, *nome, *desc;
    const Icone *ic16, *ic22, *ic32, *ic48;
    const char *exec[6];      /* argv; NULL = interno */
    void (*abre_interno)(void);
    void (*abre_arquivo)(const char *caminho); /* app que abre arquivos */
    const char *categoria;    /* seção no menu de aplicativos */
};

/* ------------------------------------------------------------ config */
typedef struct {
    int destaque;             /* índice da cor de destaque */
    int papel;                /* papel de parede */
    int n_areas;
    int segundos;             /* relógio com segundos */
    int notificacoes;
    int terminal_inicio;      /* abre um terminal ao iniciar */
    int transparencia;        /* painel e menu translúcidos */
} Config;

typedef struct { const char *nome; uint32_t c1, c2, escuro; } Destaque;
extern const Destaque destaques[];
extern const int n_destaques;
extern const char *nomes_papel[];
extern const int n_papeis;

/* ------------------------------------------------------------ global */
typedef struct {
    XConn x;
    XId gc, gc32;
    int W, H;
    Config cfg;
    int area;
    Cliente *clientes;        /* ordem de foco (o primeiro é o mais recente) */
    Cliente *foco;
    XId cursor;
    XId fundo_pix;
    uint32_t colormap32;
    /* átomos */
    XId a_protocols, a_delete, a_wm_name, a_net_name, a_utf8, a_wm_state,
        a_notify, a_check, a_supported, a_net_active, a_string, a_wm_class, a_pid;
    /* arrasto */
    Cliente *arrasta; int arr_modo, arr_px, arr_py, arr_x, arr_y, arr_w, arr_h;
    long agora_ms;
    int rodando;
    int reiniciar;
} Toca;

extern Toca T;

/* main.c */
long agora_ms(void);
void toca_agenda_redesenho(void);

/* conf.c */
void conf_padrao(Config *c);
int  conf_le(Config *c, const char *caminho);
int  conf_grava(const Config *c, const char *caminho);
int  conf_linha(Config *c, const char *linha);
#define CONF_ARQUIVO "/tmp/toca.conf"
uint32_t cor_destaque(int claro);   /* 1 = claro, 0 = forte */

/* fundo.c */
void fundo_desenha_tudo(void);
uint32_t fundo_pixel(int x, int y);
int  fundo_clique(int x, int y, int botao, int duplo);
void fundo_redesenha_icones(void);

/* wm.c */
void wm_inicia(void);
void wm_adota_existentes(void);
Cliente *wm_gerencia(XId w, struct Interno *interno);
void wm_evento(XEvento *e);
Cliente *wm_por_janela(XId w);
void wm_foca(Cliente *c);
void wm_minimiza(Cliente *c);
void wm_restaura(Cliente *c);
void wm_maximiza(Cliente *c);
void wm_fecha(Cliente *c);
void wm_muda_area(int a);
void wm_manda_para_area(Cliente *c, int a);
void wm_proxima_janela(void);
void wm_redesenha_deco(Cliente *c);
int  wm_conta(int area);
void wm_ajusta_n_areas(void);
void wm_organiza(void);
void wm_menu_janela(Cliente *c, int x, int y);

/* painel.c */
void painel_inicia(void);
void painel_redesenha(void);
int  painel_evento(XEvento *e);
void painel_tick(void);
XId  painel_janela(void);
void painel_novo_fundo(void);

/* menu.c */
void menu_abre(void);
void menu_fecha(void);
int  menu_aberto(void);
int  menu_evento(XEvento *e);
typedef struct { const char *rotulo; const Icone *ic; void (*acao)(int); int arg; int separador; } ItemPopup;
void popup_abre(int x, int y, const ItemPopup *itens, int n);
void popup_fecha(void);
int  popup_evento(XEvento *e);

/* notif.c */
void notif_envia(const char *titulo, const char *texto, const Icone *ic);
int  notif_evento(XEvento *e);
void notif_tick(void);
int  notif_contagem(void);
void notif_le_raiz(void);

/* apps.c */
extern const App apps[];
extern const int n_apps;
const App *app_por_id(const char *id);
void app_abre(const App *a);
void app_executa(const char *const argv[]);
void app_executa_linha(const char *linha);
int  interno_evento(XEvento *e);
int  interno_eh_janela(XId w);
int  notas_evento(XEvento *e);
void interno_fechado(struct Interno *in);
/* para apps internos (ver docs/PINCEL.md) */
struct Interno *interno_novo(const App *a, int w, int h);
void interno_mostra(struct Interno *in);
void interno_redesenha(struct Interno *in);
Cliente *interno_cliente(struct Interno *in);
struct Interno *interno_do_app(const App *a);
void interno_titulo(struct Interno *in, const char *titulo);
void interno_fecha(struct Interno *in);
/* ui.c */
void ui_executa(struct Interno *in);
int  ui_evento(struct Interno *in, XEvento *e);
/* associação de extensões (assoc.c) */
const App *assoc_app(const char *caminho);
int  assoc_abre(const char *caminho);
/* log em memória (Toca Logs) */
void toca_log_registra(const char *linha);
int  toca_log_linhas(const char **linhas, int max);
void interno_tick(void);
void executar_abre(void);
void sair_abre(void);
int  sair_evento(XEvento *e);
int  executar_evento(XEvento *e);
void apps_reaper(void);
const Icone *icone_para_titulo(const char *titulo, int tam);
int  app_rodando(const App *a);
int  app_executa_e_espera(const char *const argv[], const char *saida, long limite_ms);
const App *app_por_pid(int pid);
const char *app_bloqueio(const App *a);

#endif
