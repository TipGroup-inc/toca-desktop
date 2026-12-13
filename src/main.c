/* main.c — Toca Desktop: ambiente gráfico do TipOS.
 *
 *   toca                      inicia o desktop (gerenciador de janelas,
 *                             painel, menu, notificações)
 *
 * Notificações de outros programas: use /bin/toca-notifica (binário à
 * parte, src/notifica.c). Rodar uma segunda cópia de /bin/toca carregaria
 * a imagem no MESMO endereço fixo e destruiria o Toca em execução — o
 * OvsbK não tem espaço de memória por processo.
 *   toca --versao             mostra a versão
 */
#include "toca.h"

#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

Toca T;

/* ------------------------------------------------------------ log
   Vai para o stderr (serial do TipOS) e fica num anel em memória que o
   Toca Logs mostra: o OvsbK não tem klogctl nem /dev/kmsg. */
#include <stdarg.h>
#define LOG_LINHAS 400
static char *log_anel[LOG_LINHAS];
static int log_n;

void toca_log_registra(const char *linha)
{
    int i = log_n % LOG_LINHAS;
    free(log_anel[i]);
    log_anel[i] = strdup(linha);
    log_n++;
}

int toca_log_linhas(const char **linhas, int max)
{
    int total = log_n < LOG_LINHAS ? log_n : LOG_LINHAS;
    if (total > max) total = max;
    int ini = log_n - total;
    for (int k = 0; k < total; k++) linhas[k] = log_anel[(ini + k) % LOG_LINHAS];
    return total;
}

void toca_log(const char *fmt, ...)
{
    char l[512];
    long t = 0;
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) t = (long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
    int k = snprintf(l, sizeof l, "[%5ld.%03ld] ", t / 1000, t % 1000);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(l + k, sizeof l - k, fmt, ap);
    va_end(ap);
    fprintf(stderr, "[toca] %s", l + k);
    int n = (int)strlen(l);
    if (n && l[n - 1] == '\n') l[n - 1] = 0;
    toca_log_registra(l);
}

long agora_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* ------------------------------------------------------------ atalhos */
enum { K_F1 = 0xffbe, K_F2 = 0xffbf, K_F3 = 0xffc0, K_F4 = 0xffc1, K_TAB = 0xff09, K_ESC = 0xff1b,
       K_ESQ = 0xff51, K_DIR = 0xff53, K_SUPER = 0xffeb, K_T = 't', K_DEL = 0xffff };
#define M_SHIFT 1
#define M_CTRL 4
#define M_ALT 8
typedef struct { uint32_t ks; uint16_t mod; int acao; } Atalho;
enum { A_EXECUTAR, A_MENU, A_PROXIMA, A_FECHAR, A_AREA1, A_AREA2, A_AREA3, A_AREA4, A_AREA_ESQ,
       A_AREA_DIR, A_TERMINAL, A_SAIR };
static const Atalho atalhos[] = {
    { K_F2, M_ALT, A_EXECUTAR }, { K_F1, M_ALT, A_MENU }, { K_ESC, M_CTRL, A_MENU },
    { K_SUPER, 0, A_MENU }, { K_TAB, M_ALT, A_PROXIMA }, { K_F4, M_ALT, A_FECHAR },
    { K_F1, M_CTRL, A_AREA1 }, { K_F2, M_CTRL, A_AREA2 }, { K_F3, M_CTRL, A_AREA3 },
    { K_F4, M_CTRL, A_AREA4 }, { K_ESQ, M_CTRL | M_ALT, A_AREA_ESQ }, { K_DIR, M_CTRL | M_ALT, A_AREA_DIR },
    { K_T, M_CTRL | M_ALT, A_TERMINAL }, { K_DEL, M_CTRL | M_ALT, A_SAIR },
};
#define N_ATALHOS ((int)(sizeof atalhos / sizeof atalhos[0]))

static void agarra_atalhos(void)
{
    /* cada atalho com e sem CapsLock (2) e NumLock (0x10) */
    static const uint16_t extras[] = { 0, 2, 0x10, 0x12 };
    for (int i = 0; i < N_ATALHOS; i++) {
        int kc = xp_keycode(&T.x, atalhos[i].ks);
        if (!kc) { LOG("sem tecla para o keysym 0x%x\n", atalhos[i].ks); continue; }
        for (int k = 0; k < 4; k++) xp_agarra_tecla(&T.x, T.x.raiz, kc, atalhos[i].mod | extras[k]);
    }
}

static void executa_atalho(int acao)
{
    switch (acao) {
    case A_EXECUTAR: executar_abre(); break;
    case A_MENU: if (menu_aberto()) menu_fecha(); else menu_abre(); break;
    case A_PROXIMA: wm_proxima_janela(); break;
    case A_FECHAR: if (T.foco) wm_fecha(T.foco); break;
    case A_AREA1: case A_AREA2: case A_AREA3: case A_AREA4: wm_muda_area(acao - A_AREA1); break;
    case A_AREA_ESQ: wm_muda_area(T.area > 0 ? T.area - 1 : T.cfg.n_areas - 1); break;
    case A_AREA_DIR: wm_muda_area((T.area + 1) % T.cfg.n_areas); break;
    case A_TERMINAL: app_abre(app_por_id("terminal")); break;
    case A_SAIR: sair_abre(); break;
    }
}

static void tecla(XEvento *e)
{
    uint32_t ks = xp_keysym(&T.x, e->det, 0);
    uint16_t mod = e->estado & (M_SHIFT | M_CTRL | M_ALT);
    for (int i = 0; i < N_ATALHOS; i++) {
        uint32_t a = atalhos[i].ks;
        if ((ks == a || (a < 0x100 && ks == (uint32_t)(a - 32))) && mod == atalhos[i].mod) {
            executa_atalho(atalhos[i].acao);
            return;
        }
    }
}

/* ------------------------------------------------------------ raiz */
static long ultimo_clique_raiz;
static int uc_x, uc_y;

static void raiz_botao(XEvento *e)
{
    /* tempo do próprio evento (servidor X): o atraso para processar o
       primeiro clique não pode desfazer o duplo clique */
    long t = (long)e->tempo;
    int duplo = (t - ultimo_clique_raiz < 450 && abs(e->rx - uc_x) < 6 && abs(e->ry - uc_y) < 6);
    ultimo_clique_raiz = duplo ? 0 : t;
    uc_x = e->rx; uc_y = e->ry;
    if (e->det == 1 || e->det == 3) {
        if (T.foco && e->det == 1) wm_foca(NULL);
        fundo_clique(e->rx, e->ry, e->det, duplo);
    } else if (e->det == 4 || e->det == 5) {
        int a = T.area + (e->det == 5 ? 1 : -1);
        if (a >= 0 && a < T.cfg.n_areas) wm_muda_area(a);
    }
}

static void despacha(XEvento *e)
{
    if (e->tipo == XE_BOTAO) LOG("clique %d em (%d,%d)\n", e->det, e->rx, e->ry);
    if (e->tipo == XE_TECLA) {
        if (sair_evento(e) || executar_evento(e) || menu_evento(e) || popup_evento(e)) return;
        if (e->janela == T.x.raiz) { tecla(e); return; }
        interno_evento(e);   /* teclas nos apps internos */
        return;
    }
    if (sair_evento(e)) return;
    if (executar_evento(e)) return;
    if (popup_evento(e)) return;
    if (menu_evento(e)) return;
    if (painel_evento(e)) return;
    if (notif_evento(e)) return;
    if (notas_evento(e)) return;   /* notas fixadas na área de trabalho */
    if (e->tipo == XE_BOTAO && e->janela == T.x.raiz && !wm_por_janela(e->filha)) {
        /* clique direto no fundo (sem janela filha embaixo) */
        if (!e->filha) { raiz_botao(e); return; }
    }
    if (e->tipo == XE_PROPRIEDADE && e->janela == T.x.raiz) {
        if (e->atomo == T.a_notify && e->estado == 0) notif_le_raiz();
        return;
    }
    if (e->tipo == XE_MAPPING) { xp_mapa_teclado(&T.x); return; }
    /* apps internos recebem os próprios eventos; o WM cuida do resto */
    if (e->tipo == XE_EXPOSE || e->tipo == XE_MOVIMENTO || e->tipo == XE_SAI ||
        (e->tipo == XE_BOTAO_SOLTO && interno_eh_janela(e->janela)) ||
        (e->tipo == XE_BOTAO && !wm_por_janela(e->janela))) {
        if (interno_evento(e)) return;
    }
    if (e->tipo == XE_BOTAO) {
        Cliente *c = wm_por_janela(e->janela);
        if (c && c->interno && c->win == e->janela) {
            /* sem foco: o agarre síncrono entrega o clique ao WM, que dá o
               foco e o repassa (ReplayPointer) — o repasse chega de novo
               aqui, já com foco, e vira clique no app */
            if (c != T.foco || (e->estado & M_ALT)) wm_evento(e);
            else interno_evento(e);
            return;
        }
    }
    wm_evento(e);
}

/* ------------------------------------------------------------ início */
static void interna_atomos(void)
{
    XConn *x = &T.x;
    T.a_protocols = xp_atomo(x, "WM_PROTOCOLS");
    T.a_delete = xp_atomo(x, "WM_DELETE_WINDOW");
    T.a_wm_name = 39;   /* WM_NAME (átomo predefinido) */
    T.a_string = 31;    /* STRING */
    T.a_wm_class = 67;  /* WM_CLASS */
    T.a_net_name = xp_atomo(x, "_NET_WM_NAME");
    T.a_utf8 = xp_atomo(x, "UTF8_STRING");
    T.a_wm_state = xp_atomo(x, "WM_STATE");
    T.a_notify = xp_atomo(x, "_TOCA_NOTIFY");
    T.a_check = xp_atomo(x, "_NET_SUPPORTING_WM_CHECK");
    T.a_supported = xp_atomo(x, "_NET_SUPPORTED");
    T.a_net_active = xp_atomo(x, "_NET_ACTIVE_WINDOW");
    T.a_pid = xp_atomo(x, "_NET_WM_PID");
}

int main(int argc, char **argv)
{
    if (argc > 1 && (!strcmp(argv[1], "--versao") || !strcmp(argv[1], "--version"))) {
        printf("Toca Desktop %s (TipOS)\n", TOCA_VERSAO);
        return 0;
    }
    int reinicio = argc > 1 && !strcmp(argv[1], "--reinicio");
    const char *disp = getenv("DISPLAY");
    if (!disp) disp = ":0";
    /* o X pode ainda estar subindo: tenta por alguns segundos */
    int ok = -1;
    for (int i = 0; i < 40 && ok < 0; i++) {
        ok = xp_conecta(&T.x, disp);
        if (ok < 0) usleep(250000);
    }
    if (ok < 0) { LOG("não consegui falar com o X em %s\n", disp); return 1; }
    T.W = T.x.largura; T.H = T.x.altura;
    conf_padrao(&T.cfg);
    if (conf_le(&T.cfg, CONF_ARQUIVO) > 0) LOG("preferências lidas de %s\n", CONF_ARQUIVO);
    interna_atomos();
    xp_mapa_teclado(&T.x);
    T.gc = xp_cria_gc(&T.x, T.x.raiz);
    if (T.x.visual32) {
        XId p = xp_cria_pixmap(&T.x, T.x.raiz, 1, 1, 32);
        T.gc32 = xp_cria_gc(&T.x, p);
    }
    T.cursor = xp_cursor_fonte(&T.x, 68 /* left_ptr */);
    xp_sync(&T.x);
    if (T.x.erros) { LOG("sem fonte de cursor; mantendo o cursor do servidor\n"); T.cursor = 0; T.x.erros = 0; }

    /* raiz na cor da tela de boot do tipsh enquanto o papel é calculado */
    /* sem ClearArea: a tela de boot do tipsh continua no fb até o papel
       de parede entrar (fundo_desenha_tudo limpa a raiz no fim) */
    uint32_t cor_boot = 0x101a33;
    xp_muda_atributos(&T.x, T.x.raiz, XA_FUNDO_PIXEL, &cor_boot);
    /* ponteiro 1:1 (sem aceleração): previsível em VM e nos testes */
    xp_aceleracao(&T.x, 1, 1, 0);
    wm_inicia();
    fundo_desenha_tudo();
    painel_inicia();
    wm_adota_existentes();
    agarra_atalhos();
    xp_flush(&T.x);
    LOG("desktop no ar: %dx%d, %d áreas, destaque %s\n", T.W, T.H, T.cfg.n_areas,
        destaques[T.cfg.destaque].nome);

    if (!reinicio) {
        notif_envia("Bem-vindo ao TipOS!", "Clique no Pytin para abrir os aplicativos. Alt+F2 executa comandos.",
                    &ic_pytin_32);
        if (T.cfg.terminal_inicio && !app_rodando(app_por_id("terminal"))) app_abre(app_por_id("terminal"));
    } else {
        notif_envia("Toca reiniciado", "As janelas abertas foram mantidas.", &ic_pytin_32);
    }

    T.rodando = 1;
    long ultimo_tick = 0;
    while (T.rodando) {
        XEvento e;
        while (T.rodando && xp_tenta(&T.x, &e)) despacha(&e);
        if (!T.rodando) break;
        long t = agora_ms();
        if (t - ultimo_tick >= 500) {
            ultimo_tick = t;
            painel_tick();
            notif_tick();
            interno_tick();
            apps_reaper();
        } else {
            notif_tick();
        }
        xp_flush(&T.x);
        struct pollfd p = { T.x.fd, POLLIN, 0 };
        int r = poll(&p, 1, 100);
        if (r > 0 && (p.revents & (POLLHUP | POLLERR)) && !(p.revents & POLLIN)) {
            LOG("o servidor X fechou a conexão\n");
            break;
        }
    }

    if (T.reiniciar) {
        LOG("reiniciando o Toca…\n");
        /* devolve as janelas à raiz sem matá-las; o novo Toca as adota */
        for (Cliente *c = T.clientes; c; c = c->prox)
            if (!c->interno) xp_reparent(&T.x, c->win, T.x.raiz, c->x + BORDA, c->y + ALT_TITULO);
        xp_sync(&T.x);
        xp_fecha(&T.x);
        char *av[] = { argv[0], "--reinicio", NULL };
        execv(argv[0][0] == '/' ? argv[0] : "/bin/toca", av);
        LOG("execv falhou\n");
        return 1;
    }
    xp_fecha(&T.x);
    return 0;
}
