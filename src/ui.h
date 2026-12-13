/* ui.h — kit de interface do Toca (parte da biblioteca Pincel).
 *
 * Modo imediato: a cada evento o app redesenha a janela inteira chamando
 * os widgets em ordem, e cada widget já responde se foi usado:
 *
 *     static void quadro(Interno *in, Ui *ui) {
 *         ui_fundo(ui);
 *         if (ui_botao(ui, 20, 20, 120, 30, "Olá", NULL)) notif_envia("Oi", "clicou!", NULL);
 *         ui_campo(ui, 20, 60, 200, nome, sizeof nome);
 *     }
 *
 * O Toca compara o quadro novo com o anterior e só manda ao X os pixels
 * que mudaram. Os ids dos widgets vêm da ordem das chamadas: mantenha a
 * mesma ordem entre quadros (listas usam um id por item, ver ui_lista).
 * Guia completo: docs/PINCEL.md.
 */
#ifndef TOCA_UI_H
#define TOCA_UI_H
#include "pincel.h"

struct Interno;

typedef struct Ui {
    Sup *s;
    struct Interno *in;
    /* entrada deste quadro */
    int mx, my;                /* ponteiro, relativo à janela */
    int segurando;             /* botão esquerdo pressionado agora */
    int apertou, soltou;       /* 1 = esquerdo, 3 = direito, 0 = nada */
    int duplo;                 /* duplo clique neste quadro */
    int roda;                  /* -1 subir, +1 descer */
    uint32_t ks;               /* tecla (keysym) deste quadro, 0 se nenhuma */
    int ch;                    /* caractere Unicode da tecla (0 se não imprime) */
    int mods;                  /* 1 Shift, 4 Ctrl, 8 Alt */
    int bloqueado;             /* diálogo aberto: widgets do app ignoram a entrada */
    /* estado entre quadros */
    int quente, ativo, foco;   /* id sob o ponteiro / pressionado / com teclado */
    int prox_id;
    int foco_pedido;           /* foca o próximo campo desenhado */
    int arrasto_x, arrasto_y;  /* onde o arrasto começou */
    int cursor;                /* posição do cursor no campo com foco */
    long piscar;               /* ms do último piscar do cursor */
    int precisa_tick;          /* o app quer redesenho periódico (relógio...) */
    int foco_texto;            /* um campo de texto tem o foco neste quadro (atalhos do app esperam) */
    int substitui;             /* texto do campo está todo selecionado: digitar substitui */
} Ui;

/* ------------------------------------------------------------ cores do tema */
uint32_t ui_cor_texto(void);
uint32_t ui_cor_suave(void);    /* texto secundário */
uint32_t ui_cor_fundo(void);
uint32_t ui_cor_borda(void);

/* ------------------------------------------------------------ básicos */
int  ui_id(Ui *ui);             /* reserva um id (para widgets próprios) */
int  ui_dentro(Ui *ui, int x, int y, int w, int h);
void ui_fundo(Ui *ui);
void ui_rotulo(Ui *ui, int x, int y, const char *txt, const Fonte *f, uint32_t cor);
void ui_grupo(Ui *ui, int x, int y, int w, int h, const char *titulo);
void ui_separador(Ui *ui, int x, int y, int w);

/* ------------------------------------------------------------ controles
   Todos devolvem 1 quando o usuário age (clique, mudança, Enter). */
int  ui_botao(Ui *ui, int x, int y, int w, int h, const char *txt, const Icone *ic);
int  ui_botao_forte(Ui *ui, int x, int y, int w, int h, const char *txt);
int  ui_botao_icone(Ui *ui, int x, int y, int w, int h, const Icone *ic, int ligado);
int  ui_caixa(Ui *ui, int x, int y, const char *txt, int *valor);
int  ui_radio(Ui *ui, int x, int y, const char *txt, int *valor, int este);
int  ui_chave(Ui *ui, int x, int y, const char *txt, int *valor);
int  ui_abas(Ui *ui, int x, int y, int w, const char *const *rotulos, int n, int *sel);
int  ui_deslizador(Ui *ui, int x, int y, int w, int *valor, int min, int max);
/* Campo de texto de uma linha. 1 = Enter, 2 = texto mudou. */
int  ui_campo(Ui *ui, int x, int y, int w, char *buf, int max);
/* Barra de rolagem vertical. total/visivel em linhas (ou pixels). */
int  ui_rolagem(Ui *ui, int x, int y, int h, int total, int visivel, int *pos);
/* Lista com rolagem. Devolve o índice ativado (duplo clique ou Enter),
   ou -1. *sel muda com clique e setas; clique direito em item: ui_lista_menu. */
typedef void (*UiItem)(Ui *ui, int i, int x, int y, int w, int h, int sel, void *dados);
int  ui_lista(Ui *ui, int x, int y, int w, int h, int n, int alt, int *sel, int *rol, UiItem item, void *dados);
extern int ui_lista_menu;       /* item clicado com o botão direito no último ui_lista (-1) */
extern int ui_lista_arrasto;    /* item arrastado para fora no último ui_lista (-1) */
/* Paleta + deslizadores RGB. 1 se a cor mudou. */
int  ui_cores(Ui *ui, int x, int y, uint32_t *cor);
/* Editor de texto de várias linhas (Notas). buf com capacidade max.
   *rol = primeira linha visível. 2 = texto mudou. */
int  ui_texto(Ui *ui, int x, int y, int w, int h, char *buf, int max, int *rol);

/* ------------------------------------------------------------ diálogos
   Abrem por cima do app (modal). A resposta chega no callback. */
typedef void (*UiResposta)(struct Interno *in, int ok, const char *texto);
void dlg_mensagem(struct Interno *in, const char *titulo, const char *texto);
void dlg_confirma(struct Interno *in, const char *titulo, const char *texto, const char *sim, UiResposta cb);
void dlg_texto(struct Interno *in, const char *titulo, const char *rotulo, const char *inicial, UiResposta cb);
/* Abrir/salvar: o texto da resposta é o caminho completo. filtro =
   extensões separadas por vírgula ("png,ppm,bmp") ou NULL. */
void dlg_arquivo(struct Interno *in, int salvar, const char *dir, const char *nome, const char *filtro, UiResposta cb);
int  dlg_aberto(struct Interno *in);

/* ------------------------------------------------------------ área de transferência
   Compartilhada por todos os apps do Toca. */
enum { CLIP_VAZIO, CLIP_TEXTO, CLIP_ARQUIVOS, CLIP_IMAGEM };
void clip_texto(const char *txt);
const char *clip_pega_texto(void);
/* arquivos: caminhos separados por '\n'; cortar = mover ao colar */
void clip_arquivos(const char *lista, int cortar);
const char *clip_pega_arquivos(int *cortar);
void clip_imagem(const Sup *img);
const Sup *clip_pega_imagem(void);
int  clip_tipo(void);

/* ------------------------------------------------------------ arrastar e soltar
   Entre janelas do Toca: quem arrasta chama dnd_comeca; ao soltar sobre
   outra janela, o callback `soltar` dela recebe o dado. */
enum { DND_ARQUIVOS = 1, DND_TEXTO = 2 };
void dnd_comeca(struct Interno *origem, int tipo, const char *dados);
int  dnd_ativo(void);

/* ------------------------------------------------------------ menu de contexto
   Abre um menu pop-up no ponteiro. Os itens usam ItemPopup (toca.h); a
   ação roda depois, quando o usuário escolher. */
struct ItemPopupS;
void ui_menu(Ui *ui, const void *itens, int n);

/* ------------------------------------------------------------ teclado */
#define UI_TECLA_ESQ 0xff51
#define UI_TECLA_CIMA 0xff52
#define UI_TECLA_DIR 0xff53
#define UI_TECLA_BAIXO 0xff54
#define UI_TECLA_PGUP 0xff55
#define UI_TECLA_PGDN 0xff56
#define UI_TECLA_INICIO 0xff50
#define UI_TECLA_FIM 0xff57
#define UI_TECLA_ENTER 0xff0d
#define UI_TECLA_ESC 0xff1b
#define UI_TECLA_BS 0xff08
#define UI_TECLA_DEL 0xffff
#define UI_TECLA_TAB 0xff09
#define UI_TECLA_F2 0xffbf
#define UI_TECLA_F5 0xffc2
int  ui_atalho(Ui *ui, int mods, uint32_t ks);   /* Ctrl+C: ui_atalho(ui, 4, 'c') */

/* utilitário: texto UTF-8 de um caractere Unicode (até 4 bytes + NUL) */
int  ui_utf8(int cp, char out[5]);

#endif
