/* apps.c — catálogo, lançador e apps internos do Toca.
 *
 * Lançador: o fork do OvsbK funciona como vfork (o filho divide dados e
 * heap com o pai; só a pilha é copiada) e os ELFs são ET_EXEC em
 * endereço fixo, sem CR3 por processo. Por isso:
 *   - o filho só faz execve/exit com syscalls cruas (nada de malloc);
 *   - um mesmo binário (ex.: /bin/st) roda uma cópia por vez — uma
 *     segunda sobrescreveria a primeira na memória. O lançador avisa e
 *     traz a janela existente para a frente.
 */
#include "toca.h"
#include "fs.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

static void abre_central(void);
static void abre_monitor(void);
static void abre_sobre(void);
static void abre_executar(void);

#define ST_SH(titulo, cmd) { "/bin/st", "-t", titulo, "-e", "/bin/sh", "-c" }

/* apps em src/apps/ */
void arquivos_abre(void);
void arquivos_abre_arquivo(const char *p);
void notas_abre(void);
void notas_abre_arquivo(const char *p);
void calculadora_abre(void);
void relogio_abre(void);
void paint_abre(void);
void paint_abre_arquivo(const char *p);
void imagens_abre(void);
void imagens_abre_arquivo(const char *p);
void hex_abre(void);
void hex_abre_arquivo(const char *p);
void archive_abre(void);
void archive_abre_arquivo(const char *p);
void logs_abre(void);
void manual_abre(void);
void dispositivos_abre(void);

#define IC(n) &ic_##n##_16, &ic_##n##_22, &ic_##n##_32, &ic_##n##_48
#define SISTEMA "Sistema"
#define UTIL "Utilitários"
#define GRAF "Gráficos"
#define AJUDA "Configurações e ajuda"
const App apps[] = {
    { "terminal", "Terminal", "Shell BusyBox no st", IC(terminal), { "/bin/st", NULL }, NULL, NULL, SISTEMA },
    { "arquivos", "Arquivos", "Gerenciador de arquivos", IC(arquivos), { NULL }, arquivos_abre, arquivos_abre_arquivo, SISTEMA },
    { "monitor", "Monitor do sistema", "Memória, janelas e processos", IC(monitor), { NULL }, abre_monitor, NULL, SISTEMA },
    { "dispositivos", "Dispositivos", "CPU, memória, vídeo e drivers", IC(dispositivos), { NULL }, dispositivos_abre, NULL, SISTEMA },
    { "logs", "Logs", "Registros do Toca e diagnóstico do sistema", IC(logs), { NULL }, logs_abre, NULL, SISTEMA },
    { "xinfo", "Informações do X", "Extensões e telas do Xfbdev", IC(servidor_x),
      { "/bin/st", "-t", "Servidor X", "-e", "/bin/xinfo", NULL }, NULL, NULL, SISTEMA },
    { "notas", "Notas", "Anotações e editor de texto", IC(notas), { NULL }, notas_abre, notas_abre_arquivo, UTIL },
    { "calculadora", "Calculadora", "Básica, científica e programador", IC(calculadora), { NULL }, calculadora_abre, NULL, UTIL },
    { "relogio", "Relógio", "Relógio, cronômetro e temporizador", IC(relogio), { NULL }, relogio_abre, NULL, UTIL },
    { "archive", "Archive", "Arquivos .tar e .gz", IC(archive), { NULL }, archive_abre, archive_abre_arquivo, UTIL },
    { "hex", "Hex", "Editor hexadecimal", IC(hex), { NULL }, hex_abre, hex_abre_arquivo, UTIL },
    { "editor", "Editor vi", "vi do BusyBox, num terminal", IC(editor),
      { "/bin/st", "-t", "Editor de texto", "-e", "/bin/vi", "/tmp/notas.txt" }, NULL, NULL, UTIL },
    { "paint", "Paint", "Desenho e pintura", IC(paint), { NULL }, paint_abre, paint_abre_arquivo, GRAF },
    { "imagens", "Imagens", "Visualizador de imagens", IC(imagens), { NULL }, imagens_abre, imagens_abre_arquivo, GRAF },
    { "config", "Central de Configurações", "Aparência, áreas e notificações", IC(config), { NULL }, abre_central, NULL, AJUDA },
    { "manual", "Manual", "Documentação do TipOS e do Toca", IC(manual), { NULL }, manual_abre, NULL, AJUDA },
    { "executar", "Executar comando…", "Alt+F2 · programas e arquivos", IC(executar), { NULL }, abre_executar, NULL, AJUDA },
    { "sobre", "Sobre o TipOS", "Toca Desktop e o Pytin", IC(pytin), { NULL }, abre_sobre, NULL, AJUDA },
};
const int n_apps = sizeof apps / sizeof apps[0];

const App *app_por_id(const char *id)
{
    for (int i = 0; i < n_apps; i++) if (!strcmp(apps[i].id, id)) return &apps[i];
    return NULL;
}

const Icone *icone_para_titulo(const char *t, int tam)
{
    const App *a = NULL;
    if (!t) t = "";
    if (!strncmp(t, "st", 2) || strstr(t, "erminal") || strstr(t, "sh")) a = app_por_id("terminal");
    if (strstr(t, "Editor") || strstr(t, "vi ")) a = app_por_id("editor");
    if (strstr(t, "Servidor X") || strstr(t, "xinfo")) a = app_por_id("xinfo");
    if (!a) return tam == 16 ? &ic_janela_16 : &ic_janela_22;
    return tam == 16 ? a->ic16 : a->ic22;
}

/* ------------------------------------------------------------ syscalls cruas */
static long sc(long n, long a, long b, long c)
{
    long r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
    return r;
}

typedef struct { int pid; char exe[64]; char nome[48]; long inicio; const App *app; } Proc;
static Proc procs[16];

/* Área estática para argv/envp dos filhos (o filho vfork lê daqui). */
static char arg_buf[4][8][160];
static char *arg_vet[4][9];
static int arg_slot;
static char *env_filho[] = {
    "PATH=/bin", "HOME=/tmp", "TERM=linux", "DISPLAY=:0", "XDG_DATA_DIRS=/share",
    "XDG_CONFIG_DIRS=/etc/xdg", "XDG_CACHE_HOME=/tmp", "FONTCONFIG_FILE=/etc/fonts/fonts.conf", NULL
};

static const char *base(const char *p) { const char *b = strrchr(p, '/'); return b ? b + 1 : p; }

static int exe_ocupado(const char *exe, Cliente **janela)
{
    if (janela) *janela = NULL;
    int vivo = 0;
    for (int i = 0; i < 16; i++) if (procs[i].pid > 0 && !strcmp(procs[i].exe, exe)) vivo = 1;
    /* janelas abertas por outros (ex.: o st do xstart) também contam */
    const char *b = base(exe);
    for (Cliente *c = T.clientes; c; c = c->prox) {
        if (c->interno) continue;
        const Icone *ic = c->ic16;
        int eh_st = (ic == &ic_terminal_16 || ic == &ic_editor_16 || ic == &ic_servidor_x_16);
        if ((!strcmp(b, "st") && eh_st) || strstr(c->titulo, b) == c->titulo) {
            vivo = 1;
            if (janela && !*janela) *janela = c;
        }
    }
    return vivo;
}

int app_rodando(const App *a)
{
    if (!a || !a->exec[0]) return 0;
    return exe_ocupado(a->exec[0], NULL);
}

const char *app_bloqueio(const App *a)
{
    static char msg[96];
    if (!app_rodando(a)) return NULL;
    snprintf(msg, sizeof msg, "Em uso: o %s já está aberto (uma cópia por vez)", base(a->exec[0]));
    return msg;
}

static const App *app_lancando;

static int lanca(char *const argv[], const char *nome)
{
    int slot = arg_slot; arg_slot = (arg_slot + 1) % 4;
    int n = 0;
    for (; argv[n] && n < 8; n++) {
        snprintf(arg_buf[slot][n], sizeof arg_buf[slot][n], "%s", argv[n]);
        arg_vet[slot][n] = arg_buf[slot][n];
    }
    arg_vet[slot][n] = NULL;
    if (access(arg_vet[slot][0], X_OK) != 0) {
        char m[200]; snprintf(m, sizeof m, "%s não existe ou não é executável.", arg_vet[slot][0]);
        notif_envia("Não consegui abrir", m, &ic_sair_32);
        return -1;
    }
    xp_flush(&T.x);
    long pid = sc(57 /* fork */, 0, 0, 0);
    if (pid == 0) {
        sc(59 /* execve */, (long)arg_vet[slot][0], (long)arg_vet[slot], (long)env_filho);
        sc(60 /* exit */, 127, 0, 0);
        for (;;) {}
    }
    if (pid < 0) {
        notif_envia("Não consegui abrir", "O fork falhou (sem memória na arena?).", &ic_sair_32);
        return -1;
    }
    for (int i = 0; i < 16; i++)
        if (procs[i].pid <= 0) {
            procs[i].pid = (int)pid;
            snprintf(procs[i].exe, sizeof procs[i].exe, "%s", arg_vet[slot][0]);
            snprintf(procs[i].nome, sizeof procs[i].nome, "%s", nome);
            procs[i].inicio = agora_ms();
            procs[i].app = app_lancando;
            break;
        }
    LOG("lançado %s (pid %ld)\n", arg_vet[slot][0], pid);
    return 0;
}

/* Roda um programa com stdout/stderr num arquivo e espera até `limite_ms`.
   Devolve o código de saída, ou -1 se não deu para rodar / estourou o tempo.
   Mesmo cuidado do lanca(): o filho do fork do OvsbK divide a memória com
   o Toca, então ele só faz open/dup2/execve/exit por syscalls cruas. */
static char saida_caminho[256];
static long sc6(long n, long a, long b, long c)
{
    long r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
    return r;
}

int app_executa_e_espera(const char *const argv[], const char *saida, long limite_ms)
{
    int slot = arg_slot; arg_slot = (arg_slot + 1) % 4;
    int n = 0;
    for (; argv[n] && n < 8; n++) {
        snprintf(arg_buf[slot][n], sizeof arg_buf[slot][n], "%s", argv[n]);
        arg_vet[slot][n] = arg_buf[slot][n];
    }
    arg_vet[slot][n] = NULL;
    snprintf(saida_caminho, sizeof saida_caminho, "%s", saida);
    unlink(saida_caminho);
    xp_flush(&T.x);
    long pid = sc(57 /* fork */, 0, 0, 0);
    if (pid == 0) {
        long fd = sc6(2 /* open */, (long)saida_caminho, 01 | 0100 | 01000 /* WRONLY|CREAT|TRUNC */, 0644);
        if (fd >= 0) { sc6(33 /* dup2 */, fd, 1, 0); sc6(33, fd, 2, 0); }
        sc(59 /* execve */, (long)arg_vet[slot][0], (long)arg_vet[slot], (long)env_filho);
        sc(60 /* exit */, 127, 0, 0);
        for (;;) {}
    }
    if (pid < 0) return -1;
    long t0 = agora_ms();
    for (;;) {
        int st = 0;
        long r = sc(61 /* wait4 */, pid, (long)&st, 1 /* WNOHANG */);
        if (r == pid) return (st >> 8) & 0xff;
        if (r < 0) return -1;
        if (agora_ms() - t0 > limite_ms) return -1;
        usleep(50000);
    }
}

void apps_reaper(void)
{
    for (int k = 0; k < 8; k++) {
        int st = 0;
        long pid = sc(61 /* wait4 */, -1, (long)&st, 1 /* WNOHANG */);
        if (pid <= 0) break;
        for (int i = 0; i < 16; i++)
            if (procs[i].pid == pid) {
                LOG("%s (pid %ld) terminou, código %d\n", procs[i].exe, pid, (st >> 8) & 0xff);
                procs[i].pid = 0;
            }
    }
}

void app_executa(const char *const argv[])
{
    Cliente *jan = NULL;
    if (!strcmp(base(argv[0]), "toca")) {
        /* uma segunda cópia carregaria no mesmo endereço e destruiria esta */
        notif_envia("O Toca já está rodando", "Para reiniciar o desktop, use \"Reiniciar o Toca\" no menu do Pytin.",
                    &ic_pytin_32);
        return;
    }
    if (exe_ocupado(argv[0], &jan)) {
        char m[200];
        snprintf(m, sizeof m, "O OvsbK ainda não tem um espaço de memória por processo: "
                              "só uma cópia do %s roda por vez.", base(argv[0]));
        notif_envia("Esse programa já está aberto", m, &ic_info_32);
        if (jan) wm_restaura(jan);
        return;
    }
    lanca((char *const *)argv, base(argv[0]));
}

void app_abre(const App *a)
{
    if (!a) return;
    if (!a->exec[0]) { if (a->abre_interno) a->abre_interno(); return; }
    app_lancando = a;
    app_executa(a->exec);
    app_lancando = NULL;
}

const App *app_por_pid(int pid)
{
    for (int i = 0; i < 16; i++) if (procs[i].pid == pid && pid > 0) return procs[i].app;
    return NULL;
}

void app_executa_linha(const char *linha)
{
    static char buf[256];
    static char *av[10];
    while (*linha == ' ') linha++;
    if (!*linha) return;
    /* nome de app do catálogo? */
    for (int i = 0; i < n_apps; i++)
        if (!strcasecmp(linha, apps[i].id) || !strcasecmp(linha, apps[i].nome)) { app_abre(&apps[i]); return; }
    snprintf(buf, sizeof buf, "%s", linha);
    int n = 0;
    char *p = strtok(buf, " ");
    char caminho[96];
    while (p && n < 8) { av[n++] = p; p = strtok(NULL, " "); }
    av[n] = NULL;
    if (av[0][0] != '/') { snprintf(caminho, sizeof caminho, "/bin/%s", av[0]); av[0] = caminho; }
    /* clientes X conhecidos rodam direto; o resto roda num terminal */
    static const char *x_clientes[] = { "st", "xinfo", "xevtest", "xfocus", "xwallpaper", "ximtest", NULL };
    int eh_x = 0;
    for (int i = 0; x_clientes[i]; i++) if (!strcmp(base(av[0]), x_clientes[i])) eh_x = 1;
    if (!strcmp(base(av[0]), "xinfo")) eh_x = 0; /* xinfo só imprime: melhor no terminal */
    if (eh_x) { app_executa((const char *const *)av); return; }
    if (access(av[0], X_OK) != 0) {
        char m[200]; snprintf(m, sizeof m, "Não achei \"%s\" no /bin.", base(av[0]));
        notif_envia("Comando não encontrado", m, &ic_info_32);
        return;
    }
    static char cmd[300];
    snprintf(cmd, sizeof cmd, "%s; echo; echo '[Enter fecha esta janela]'; read x", linha);
    const char *st[] = { "/bin/st", "-t", linha, "-e", "/bin/sh", "-c", cmd, NULL };
    app_executa(st);
}

/* ================================================================ internos */
#define MAX_INTERNOS 24
static Interno *internos[MAX_INTERNOS];

static Interno *acha_interno(const App *a)
{
    for (int i = 0; i < MAX_INTERNOS; i++) if (internos[i] && internos[i]->app == a) return internos[i];
    return NULL;
}

static Cliente *cliente_de(Interno *in)
{
    for (Cliente *c = T.clientes; c; c = c->prox) if (c->interno == in) return c;
    return NULL;
}

static Interno *novo_interno(const App *a, int w, int h)
{
    Interno *ex = acha_interno(a);
    if (ex) {
        Cliente *c = cliente_de(ex);
        if (c) { wm_restaura(c); return NULL; }
    }
    Interno *in = calloc(1, sizeof *in);
    if (!in) return NULL;
    in->app = a;
    in->hover = -1;
    in->tela.fundo = 0xfff3f5f8u;
    if (tela_cria(&in->tela, T.x.raiz, 0, 0, w, h, 0, 0,
                  XM_EXPOSE | XM_BOTAO | XM_BOTAO_SOLTO | XM_MOVIMENTO | XM_SAI | XM_TECLA) < 0) {
        free(in);
        return NULL;
    }
    xp_prop(&T.x, in->tela.win, T.a_net_name, T.a_utf8, 8, a->nome, (int)strlen(a->nome));
    int vaga = 0;
    for (int i = 0; i < MAX_INTERNOS; i++) if (!internos[i]) { internos[i] = in; vaga = 1; break; }
    if (!vaga) {
        tela_destroi(&in->tela);
        free(in);
        notif_envia("Janelas demais", "Feche algum app do Toca para abrir outro.", &ic_info_32);
        return NULL;
    }
    return in;
}

Interno *interno_novo(const App *a, int w, int h) { return novo_interno(a, w, h); }
Interno *interno_do_app(const App *a) { return acha_interno(a); }

static void mostra_interno(Interno *in)
{
    if (in->desenha) in->desenha(in);
    tela_suja_tudo(&in->tela);
    wm_gerencia(in->tela.win, in);
    if (in->quadro) ui_executa(in);
    else tela_envia(&in->tela);
}

void interno_mostra(Interno *in) { mostra_interno(in); }

static Interno *interno_por_janela(XId w)
{
    for (int i = 0; i < MAX_INTERNOS; i++) {
        Interno *in = internos[i];
        if (!in) continue;
        if (in->tela.win == w) return cliente_de(in) ? in : NULL;
    }
    return NULL;
}

static void atualiza(Interno *in)
{
    if (in->quadro) { ui_executa(in); return; }
    if (in->desenha) in->desenha(in);
    tela_envia(&in->tela);
}

void interno_redesenha(Interno *in) { atualiza(in); }

void interno_titulo(Interno *in, const char *titulo)
{
    xp_prop(&T.x, in->tela.win, T.a_net_name, T.a_utf8, 8, titulo, (int)strlen(titulo));
    Cliente *c = cliente_de(in);
    if (c) {
        snprintf(c->titulo, sizeof c->titulo, "%s", titulo);
        wm_redesenha_deco(c);
        painel_redesenha();
    }
}

void interno_fecha(Interno *in)
{
    Cliente *c = cliente_de(in);
    if (c) wm_fecha(c);
}

/* -------------------------------------------------- widgets simples */
typedef struct { Ret r; int id; } Alvo;
#define MAX_ALVOS 48
static Alvo alvos_buf[8][MAX_ALVOS];
static int n_alvos[8];

static int idx_interno(Interno *in) { for (int i = 0; i < 8; i++) if (internos[i] == in) return i; return 0; } /* só os 8 primeiros usam alvos */
static void alvos_zera(Interno *in) { n_alvos[idx_interno(in)] = 0; }
static void alvo(Interno *in, int x, int y, int w, int h, int id)
{
    int k = idx_interno(in);
    if (n_alvos[k] < MAX_ALVOS) alvos_buf[k][n_alvos[k]++] = (Alvo){ { x, y, w, h }, id };
}
static int alvo_em(Interno *in, int x, int y)
{
    int k = idx_interno(in);
    for (int i = 0; i < n_alvos[k]; i++) {
        Ret r = alvos_buf[k][i].r;
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return alvos_buf[k][i].id;
    }
    return -1;
}

static void w_botao(Interno *in, int x, int y, int w, int h, const char *txt, int id, int forte)
{
    Sup *s = in->tela.s;
    int hov = in->hover == id;
    const Destaque *d = &destaques[T.cfg.destaque];
    if (forte) pc_arredondado(s, x, y, w, h, 6, hov ? d->c1 : d->c2, hov ? d->c2 : d->escuro);
    else pc_arredondado(s, x, y, w, h, 6, hov ? 0xffffffffu : 0xfffbfcfdu, hov ? 0xffe9eef5u : 0xffe3e8eeu);
    pc_contorno_arred(s, x, y, w, h, 6, forte ? d->escuro : 0xffb4bcc8u);
    pc_arredondado(s, x + 1, y + 1, w - 2, h / 2, 5, pc_pre(0x40ffffffu), pc_pre(0x08ffffffu));
    int tw = pc_largura(&fonte_ui, txt);
    pc_texto(s, &fonte_ui, x + (w - tw) / 2, y + h / 2 + 5, txt, forte ? 0xffffffffu : 0xff2a3242u);
    alvo(in, x, y, w, h, id);
}

static void w_chave(Interno *in, int x, int y, const char *txt, int ligado, int id)
{
    Sup *s = in->tela.s;
    const Destaque *d = &destaques[T.cfg.destaque];
    pc_texto(s, &fonte_ui, x + 54, y + 16, txt, 0xff2a3242u);
    if (ligado) pc_arredondado(s, x, y, 42, 22, 11, d->c1, d->c2);
    else pc_arredondado(s, x, y, 42, 22, 11, 0xffc7ced8u, 0xffb4bcc8u);
    pc_circulo(s, ligado ? x + 31 : x + 11, y + 11, 8.5f, pc_pre(0x30000000u));
    pc_circulo(s, ligado ? x + 31 : x + 11, y + 10.5f, 8, 0xffffffffu);
    alvo(in, x, y, 54 + pc_largura(&fonte_ui, txt), 22, id);
}

static void w_titulo_secao(Sup *s, int x, int y, const char *txt)
{
    pc_texto(s, &fonte_ui_negrito, x, y, txt, 0xff1d2533u);
    pc_linha_h(s, x, y + 6, s->w - x - 20, 0xffd5dbe3u);
}

/* ================================================================ Central */
enum { CS_APAR, CS_AREAS, CS_NOTIF, CS_SISTEMA };
static const char *secoes[] = { "Aparência", "Áreas de trabalho", "Notificações", "Sistema" };
static const Icone *icones_secao[] = { &ic_config_22, &ic_areas_22, &ic_sino_22, &ic_computador_22 };

static uint32_t papel_amostra(int papel, int x, int y)
{
    int salvo = T.cfg.papel;
    T.cfg.papel = papel;
    uint32_t c = fundo_pixel(x, y);
    T.cfg.papel = salvo;
    return c;
}

static Sup *miniaturas[3];

static void desenha_central(Interno *in)
{
    Sup *s = in->tela.s;
    int W = s->w, H = s->h, sec = in->dados[0];
    alvos_zera(in);
    sup_limpa(s, 0xfff3f5f8u);
    /* barra lateral */
    pc_degrade(s, 0, 0, 180, H, 0xffe6ebf1u, 0xffdde3ebu);
    pc_linha_v(s, 180, 0, H, 0xffc9d0da);
    for (int i = 0; i < 4; i++) {
        int y = 14 + i * 44;
        int sel = i == sec, hov = in->hover == 100 + i;
        const Destaque *d = &destaques[T.cfg.destaque];
        if (sel) pc_arredondado(s, 8, y, 164, 38, 7, d->c1, d->c2);
        else if (hov) pc_arredondado(s, 8, y, 164, 38, 7, pc_pre(0x60ffffffu), pc_pre(0x30ffffffu));
        pc_icone(s, icones_secao[i], 18, y + 8, 255);
        pc_texto(s, &fonte_ui, 48, y + 24, secoes[i], sel ? 0xffffffffu : 0xff2a3242u);
        alvo(in, 8, y, 164, 38, 100 + i);
    }
    pc_icone(s, &ic_pytin_96, 42, H - 110, 255);
    int x0 = 204, y = 34;
    pc_texto(s, &fonte_titulo, x0, y, secoes[sec], 0xff1d2533u);
    y += 30;
    if (sec == CS_APAR) {
        w_titulo_secao(s, x0, y, "Cor de destaque");
        y += 18;
        for (int i = 0; i < n_destaques; i++) {
            int x = x0 + i * 74;
            if (i == T.cfg.destaque) pc_arredondado(s, x - 3, y - 3, 62, 40, 9, 0xff2a3242u, 0xff2a3242u);
            pc_arredondado(s, x, y, 56, 34, 7, destaques[i].c1, destaques[i].c2);
            pc_arredondado(s, x + 1, y + 1, 54, 16, 6, pc_pre(0x50ffffffu), pc_pre(0x10ffffffu));
            int tw = pc_largura(&fonte_pequena, destaques[i].nome);
            pc_texto(s, &fonte_pequena, x + 28 - tw / 2, y + 50, destaques[i].nome, 0xff4a5262u);
            alvo(in, x, y, 56, 52, 200 + i);
        }
        y += 72;
        w_titulo_secao(s, x0, y, "Papel de parede");
        y += 16;
        for (int i = 0; i < n_papeis; i++) {
            int x = x0 + i * 132, tw = 120, th = 72;
            if (!miniaturas[i]) {
                miniaturas[i] = sup_nova(tw, th);
                for (int j = 0; j < th; j++)
                    for (int k = 0; k < tw; k++)
                        miniaturas[i]->px[j * tw + k] = papel_amostra(i, k * T.W / tw, j * T.H / th);
            }
            if (i == T.cfg.papel) pc_arredondado(s, x - 3, y - 3, tw + 6, th + 6, 6, 0xff2a3242u, 0xff2a3242u);
            pc_sup(s, miniaturas[i], x, y, 255);
            pc_contorno_arred(s, x, y, tw, th, 2, pc_pre(0x60000000u));
            int lw = pc_largura(&fonte_pequena, nomes_papel[i]);
            pc_texto(s, &fonte_pequena, x + (tw - lw) / 2, y + th + 16, nomes_papel[i], 0xff4a5262u);
            alvo(in, x, y, tw, th + 20, 300 + i);
        }
        y += 112;
        w_titulo_secao(s, x0, y, "Efeitos");
        y += 16;
        w_chave(in, x0, y, "Transparência e sombras (reinicia o Toca)", T.cfg.transparencia, 400);
    } else if (sec == CS_AREAS) {
        w_titulo_secao(s, x0, y, "Quantidade");
        y += 22;
        w_botao(in, x0, y, 36, 30, "-", 500, 0);
        char n[8]; snprintf(n, sizeof n, "%d", T.cfg.n_areas);
        pc_texto(s, &fonte_titulo, x0 + 52, y + 23, n, 0xff1d2533u);
        w_botao(in, x0 + 76, y, 36, 30, "+", 501, 0);
        pc_texto(s, &fonte_ui, x0 + 128, y + 20, "áreas de trabalho (até 4)", 0xff4a5262u);
        y += 60;
        w_titulo_secao(s, x0, y, "Atalhos");
        y += 24;
        static const char *at[][2] = {
            { "Ctrl+F1 … F4", "vai direto para a área" }, { "Ctrl+Alt+← / →", "área anterior / próxima" },
            { "Rodinha no painel", "troca de área" }, { "Menu da janela", "manda a janela para outra área" },
            { "Alt+Tab", "próxima janela" }, { "Alt+F2", "executar comando" },
        };
        for (int i = 0; i < 6; i++) {
            pc_arredondado(s, x0, y - 14, 150, 22, 5, 0xffe3e8efu, 0xffd9dfe7u);
            pc_texto(s, &fonte_pequena, x0 + 8, y + 1, at[i][0], 0xff2a3242u);
            pc_texto(s, &fonte_ui, x0 + 162, y + 2, at[i][1], 0xff4a5262u);
            y += 30;
        }
    } else if (sec == CS_NOTIF) {
        w_titulo_secao(s, x0, y, "Notificações");
        y += 18;
        w_chave(in, x0, y, "Mostrar balões de notificação", T.cfg.notificacoes, 600); y += 36;
        w_botao(in, x0, y, 230, 30, "Enviar notificação de teste", 601, 1); y += 52;
        w_titulo_secao(s, x0, y, "Relógio e sessão");
        y += 18;
        w_chave(in, x0, y, "Relógio com segundos", T.cfg.segundos, 602); y += 36;
        w_chave(in, x0, y, "Abrir um terminal ao iniciar", T.cfg.terminal_inicio, 603); y += 44;
        pc_texto(s, &fonte_pequena, x0, y, "Outros programas notificam com:", 0xff4a5262u); y += 18;
        pc_arredondado(s, x0, y - 13, W - x0 - 24, 22, 5, 0xff222a38u, 0xff222a38u);
        pc_texto(s, &fonte_pequena, x0 + 8, y + 2, "toca-notifica \"Título\" \"Texto da mensagem\"", 0xff9be7b0u);
    } else {
        struct utsname u; struct sysinfo si;
        char l[160];
        uname(&u);
        int si_ok = sysinfo(&si) == 0;
        w_titulo_secao(s, x0, y, "TipOS");
        y += 24;
        const char *chaves[] = { "Kernel", "Servidor X", "Tela", "Extensões", "Memória", "Ligado há", "Preferências" };
        char vals[7][120];
        snprintf(vals[0], 120, "OvsbK (ABI de compatibilidade %s %s, %s)", u.sysname, u.release, u.machine);
        snprintf(vals[1], 120, "%s, release %u", T.x.fornecedor, T.x.versao_srv);
        snprintf(vals[2], 120, "%d × %d, %d bits%s", T.W, T.H, T.x.prof, T.x.visual32 ? " + visual ARGB" : "");
        snprintf(vals[3], 120, "SHAPE %s · Composite %s · RENDER %s", T.x.shape_op ? "sim" : "não",
                 T.x.composite_op ? "sim" : "não", T.x.render_op ? "sim" : "não");
        if (si_ok) snprintf(vals[4], 120, "%lu MiB no total, %lu MiB livres (sysinfo)",
                            (unsigned long)(si.totalram * si.mem_unit >> 20), (unsigned long)(si.freeram * si.mem_unit >> 20));
        else snprintf(vals[4], 120, "sysinfo indisponível");
        long up = (long)time(NULL);
        snprintf(vals[5], 120, "%ldh %02ldmin %02lds", up / 3600, (up / 60) % 60, up % 60);
        snprintf(vals[6], 120, "%s (o /tmp some no próximo boot)", CONF_ARQUIVO);
        for (int i = 0; i < 7; i++) {
            pc_texto(s, &fonte_ui_negrito, x0, y, chaves[i], 0xff2a3242u);
            pc_texto_corte(s, &fonte_ui, x0 + 110, y, vals[i], 0xff4a5262u, W - x0 - 130);
            y += 26;
        }
        snprintf(l, sizeof l, "Toca Desktop %s", TOCA_VERSAO);
        pc_texto(s, &fonte_pequena, x0, H - 20, l, 0xff8a93a3u);
    }
    tela_suja_tudo(&in->tela);
}

static void central_clique(Interno *in, int x, int y, int b)
{
    if (b != 1) return;
    int id = alvo_em(in, x, y);
    if (id < 0) return;
    int repinta_tudo = 0;
    if (id >= 100 && id < 104) in->dados[0] = id - 100;
    else if (id >= 200 && id < 200 + n_destaques) { T.cfg.destaque = id - 200; repinta_tudo = 1; }
    else if (id >= 300 && id < 300 + n_papeis) {
        if (T.cfg.papel != id - 300) { T.cfg.papel = id - 300; fundo_desenha_tudo(); painel_redesenha(); }
    } else if (id == 400) {
        T.cfg.transparencia = !T.cfg.transparencia;
        conf_grava(&T.cfg, CONF_ARQUIVO);
        T.reiniciar = 1; T.rodando = 0;
        return;
    } else if (id == 500 && T.cfg.n_areas > 1) { T.cfg.n_areas--; wm_ajusta_n_areas(); }
    else if (id == 501 && T.cfg.n_areas < MAX_AREAS) { T.cfg.n_areas++; wm_ajusta_n_areas(); }
    else if (id == 600) { T.cfg.notificacoes = !T.cfg.notificacoes; painel_redesenha(); }
    else if (id == 601) {
        int salvo = T.cfg.notificacoes; T.cfg.notificacoes = 1;
        notif_envia("Olá do Pytin!", "As notificações do Toca estão funcionando. Clique para fechar.", &ic_pytin_32);
        T.cfg.notificacoes = salvo;
    } else if (id == 602) { T.cfg.segundos = !T.cfg.segundos; painel_redesenha(); }
    else if (id == 603) T.cfg.terminal_inicio = !T.cfg.terminal_inicio;
    conf_grava(&T.cfg, CONF_ARQUIVO);
    if (repinta_tudo) {
        for (Cliente *c = T.clientes; c; c = c->prox) wm_redesenha_deco(c);
        painel_redesenha();
    }
    atualiza(in);
}

static void hover_generico(Interno *in, int x, int y)
{
    int id = alvo_em(in, x, y);
    if (id != in->hover) { in->hover = id; atualiza(in); }
}

static void abre_central(void)
{
    Interno *in = novo_interno(app_por_id("config"), 640, 440);
    if (!in) return;
    in->desenha = desenha_central;
    in->clique = central_clique;
    in->move = hover_generico;
    mostra_interno(in);
}

/* ================================================================ Monitor */
static void desenha_monitor(Interno *in)
{
    Sup *s = in->tela.s;
    int W = s->w, H = s->h;
    alvos_zera(in);
    sup_limpa(s, 0xfff3f5f8u);
    pc_degrade(s, 0, 0, W, 76, 0xffffffffu, 0xffe9eef4u);
    pc_linha_h(s, 0, 76, W, 0xffd5dbe3u);
    pc_icone(s, &ic_computador_48, 18, 14, 255);
    struct utsname u; uname(&u);
    pc_texto(s, &fonte_titulo, 80, 36, "Meu computador", 0xff1d2533u);
    char l[160];
    snprintf(l, sizeof l, "kernel OvsbK · ABI %s %s · %s", u.sysname, u.release, u.machine);
    pc_texto(s, &fonte_pequena, 81, 56, l, 0xff5c6678u);
    int y = 104, x0 = 20;
    struct sysinfo si;
    w_titulo_secao(s, x0, y, "Memória");
    y += 20;
    if (sysinfo(&si) == 0 && si.totalram) {
        unsigned long tot = si.totalram * si.mem_unit >> 20, liv = si.freeram * si.mem_unit >> 20;
        int bw = W - 2 * x0, usado = (int)((tot - liv) * (unsigned long)bw / tot);
        pc_arredondado(s, x0, y, bw, 18, 9, 0xffdfe4eau, 0xffd3d9e1u);
        const Destaque *d = &destaques[T.cfg.destaque];
        if (usado > 0) pc_arredondado(s, x0, y, usado < 18 ? 18 : usado, 18, 9, d->c1, d->c2);
        snprintf(l, sizeof l, "%lu de %lu MiB em uso", tot - liv, tot);
        pc_texto(s, &fonte_pequena, x0, y + 34, l, 0xff4a5262u);
    } else {
        pc_texto(s, &fonte_pequena, x0, y + 12, "sysinfo indisponível", 0xff4a5262u);
    }
    y += 62;
    long up = (long)time(NULL);
    snprintf(l, sizeof l, "Ligado há %ldh %02ldmin %02lds", up / 3600, (up / 60) % 60, up % 60);
    pc_texto(s, &fonte_ui, x0, y, l, 0xff2a3242u);
    y += 28;
    w_titulo_secao(s, x0, y, "Janelas abertas");
    y += 22;
    int n = 0;
    for (Cliente *c = T.clientes; c && n < 6; c = c->prox, n++) {
        pc_icone(s, c->ic16 ? c->ic16 : &ic_janela_16, x0, y - 12, 255);
        snprintf(l, sizeof l, "área %d%s", c->area + 1, c->minimizada ? " · minimizada" : "");
        pc_texto_corte(s, &fonte_ui, x0 + 24, y, c->titulo, 0xff2a3242u, W - 190);
        pc_texto(s, &fonte_pequena, W - 150, y, l, 0xff6a7486u);
        y += 22;
    }
    if (!n) { pc_texto(s, &fonte_ui, x0, y, "Nenhuma", 0xff6a7486u); y += 22; }
    y += 8;
    w_titulo_secao(s, x0, y, "Programas abertos pelo Toca");
    y += 22;
    n = 0;
    for (int i = 0; i < 16; i++) {
        if (procs[i].pid <= 0) continue;
        snprintf(l, sizeof l, "pid %d  ·  %s  ·  há %lds", procs[i].pid, procs[i].exe,
                 (agora_ms() - procs[i].inicio) / 1000);
        pc_texto(s, &fonte_ui, x0, y, l, 0xff2a3242u);
        y += 22; n++;
        if (y > H - 20) break;
    }
    if (!n) pc_texto(s, &fonte_ui, x0, y, "Nenhum", 0xff6a7486u);
    tela_suja_tudo(&in->tela);
}

static void monitor_tick(Interno *in)
{
    if (++in->dados[1] % 4 == 0) atualiza(in); /* a cada ~2 s */
}

static void abre_monitor(void)
{
    Interno *in = novo_interno(app_por_id("monitor"), 500, 470);
    if (!in) return;
    in->desenha = desenha_monitor;
    in->tick = monitor_tick;
    mostra_interno(in);
}

/* ================================================================ Sobre */
static void desenha_sobre(Interno *in)
{
    Sup *s = in->tela.s;
    int W = s->w, H = s->h;
    alvos_zera(in);
    const Destaque *d = &destaques[T.cfg.destaque];
    pc_degrade(s, 0, 0, W, H, 0xfffdfefeu, 0xffe8edf3u);
    pc_degrade(s, 0, 0, W, 170, d->c1, d->c2);
    pc_degrade(s, 0, 0, W, 60, pc_pre(0x40ffffffu), 0);
    pc_sombra(s, 40, 150, 120, 10, 14, 0, 80);
    pc_icone(s, &ic_pytin_160, 20, 10, 255);
    pc_texto_sombra(s, &fonte_grande, 196, 80, "TipOS", 0xffffffffu, pc_pre(0x50000000u));
    pc_texto(s, &fonte_ui_negrito, 198, 106, "Toca Desktop " TOCA_VERSAO, pc_pre(0xf0ffffffu));
    pc_texto(s, &fonte_pequena, 198, 126, "kernel OvsbK · X11 via Xfbdev", pc_pre(0xd0ffffffu));
    static const char *linhas[] = {
        "Ambiente gráfico original do TipOS, escrito do zero:",
        "protocolo X11, biblioteca visual, janelas, painel e menu.",
        "",
        "Mascote: o Pytin, a caixa de ferramentas com orelhas de coelho.",
        "Fonte Noto Sans (SIL Open Font License 1.1).",
        "Ícones originais do Toca, gerados por tools/gerar_assets.py.",
    };
    int y = 200;
    for (int i = 0; i < 6; i++) { pc_texto(s, &fonte_ui, 24, y, linhas[i], 0xff2a3242u); y += 20; }
    w_botao(in, W - 120, H - 46, 100, 30, "Fechar", 1, 1);
    tela_suja_tudo(&in->tela);
}

static void sobre_clique(Interno *in, int x, int y, int b)
{
    if (b == 1 && alvo_em(in, x, y) == 1) {
        Cliente *c = cliente_de(in);
        if (c) wm_fecha(c);
    }
}

static void abre_sobre(void)
{
    Interno *in = novo_interno(app_por_id("sobre"), 470, 380);
    if (!in) return;
    in->desenha = desenha_sobre;
    in->clique = sobre_clique;
    in->move = hover_generico;
    mostra_interno(in);
}

void interno_fechado(Interno *in)
{
    for (int i = 0; i < MAX_INTERNOS; i++)
        if (internos[i] == in) internos[i] = NULL;
    if (in->fechando) in->fechando(in);
    in->tela.win = 0;           /* já destruída com a moldura */
    tela_destroi(&in->tela);
    if (in->dlg) { free(in->dlg); in->dlg = NULL; }
    free(in->ui);
    free(in->anterior);
    free(in);
}

Cliente *interno_cliente(Interno *in) { return cliente_de(in); }

int interno_eh_janela(XId w) { return interno_por_janela(w) != NULL; }
/* ================================================================ eventos */
int interno_evento(XEvento *e)
{
    Interno *in = interno_por_janela(e->janela);
    if (!in) return 0;
    if (in->quadro) {
        /* movimento: só o último da fila importa (cada quadro custa) */
        if (e->tipo == XE_MOVIMENTO) {
            XEvento prox;
            if (xp_espia(&T.x, &prox) && prox.tipo == XE_MOVIMENTO && prox.janela == e->janela) return 1;
        }
        return ui_evento(in, e);
    }
    switch (e->tipo) {
    case XE_EXPOSE: tela_expose(&in->tela, e->x, e->y, e->w, e->h); break;
    case XE_BOTAO: if (in->clique) in->clique(in, e->x, e->y, e->det); break;
    case XE_MOVIMENTO: if (in->move) in->move(in, e->x, e->y); break;
    case XE_SAI: if (in->hover != -1 && in->move) { in->hover = -1; atualiza(in); } break;
    default: break;
    }
    return 1;
}
void interno_tick(void)
{
    for (int i = 0; i < MAX_INTERNOS; i++) {
        Interno *in = internos[i];
        if (!in) continue;
        if (!cliente_de(in)) continue;
        if (in->tick) in->tick(in);
        if (in->quadro && in->ui && in->ui->precisa_tick) ui_executa(in);
    }
}
/* ================================================================ Executar */
static Tela tx;
static int ex_aberto, ex_sel;
static char ex_txt[128];
static const App *ex_sug[6];
static int ex_n;
/* Toca Busca: a mesma caixa do Alt+F2 também acha arquivos.
   O índice é montado ao abrir: o initramfs não muda, então ele é lido
   uma vez; o /tmp é relido a cada abertura. */
#define EX_MAX_IDX 4000
#define EX_MAX_ARQ 4
static char *ex_idx[EX_MAX_IDX];
static int ex_nidx, ex_nfixo;
static const char *ex_arq[EX_MAX_ARQ];
static int ex_narq;
#define EX_W 540
#define EX_TOPO 58
#define EX_ITEM 36

static void ex_indexa(const char *dir, int prof)
{
    Entrada *e;
    int n = fs_lista(dir, &e);
    if (n <= 0) return;
    for (int i = 0; i < n && ex_nidx < EX_MAX_IDX; i++) {
        if (e[i].nome[0] == '.') continue;
        char c[512];
        fs_junta(c, sizeof c, dir, e[i].nome);
        if (!strcmp(c, "/dev") || !strcmp(c, "/sys") || !strcmp(c, "/proc")) continue;
        ex_idx[ex_nidx++] = strdup(c);
        if (e[i].dir && prof < 6) ex_indexa(c, prof + 1);
    }
    free(e);
}

static void ex_reindexa(void)
{
    if (!ex_nfixo) {
        Entrada *e;
        int n = fs_lista("/", &e);
        for (int i = 0; i < n && ex_nidx < EX_MAX_IDX; i++) {
            if (!strcmp(e[i].nome, "tmp") || e[i].nome[0] == '.') continue;
            char c[128];
            fs_junta(c, sizeof c, "/", e[i].nome);
            if (!strcmp(c, "/dev") || !strcmp(c, "/sys") || !strcmp(c, "/proc")) continue;
            ex_idx[ex_nidx++] = strdup(c);
            if (e[i].dir) ex_indexa(c, 1);
        }
        if (n > 0) free(e);
        ex_nfixo = ex_nidx;
        LOG("busca: %d itens fixos no índice\n", ex_nfixo);
    }
    for (int i = ex_nfixo; i < ex_nidx; i++) free(ex_idx[i]);
    ex_nidx = ex_nfixo;
    ex_indexa("/tmp", 1);
}

static int ex_total(void) { return ex_n + ex_narq + (ex_txt[0] ? 1 : 0); }

static void ex_sugestoes(void)
{
    ex_n = 0; ex_narq = 0;
    char low[128]; int k = 0;
    for (; ex_txt[k] && k < 127; k++) low[k] = (char)tolower((unsigned char)ex_txt[k]);
    low[k] = 0;
    int max_apps = low[0] ? 3 : 5;
    for (int i = 0; i < n_apps && ex_n < max_apps; i++) {
        char nome[96]; int j = 0;
        for (; apps[i].nome[j] && j < 95; j++) nome[j] = (char)tolower((unsigned char)apps[i].nome[j]);
        nome[j] = 0;
        if (!low[0] || strstr(nome, low) || strstr(apps[i].id, low)) ex_sug[ex_n++] = &apps[i];
    }
    /* arquivos: só com 2+ letras e sem espaço (com espaço é comando) */
    if (k >= 2 && !strchr(low, ' ')) {
        /* primeiro o que começa com o texto, depois o que contém */
        for (int passo = 0; passo < 2; passo++)
            for (int i = ex_nidx - 1; i >= 0 && ex_narq < EX_MAX_ARQ; i--) {
                const char *nm = fs_nome(ex_idx[i]);
                const char *a = strcasestr(nm, low);
                if (!a || (passo == 0) != (a == nm)) continue;
                ex_arq[ex_narq++] = ex_idx[i];
            }
    }
    if (ex_sel >= ex_total()) ex_sel = 0;
}

static void ex_desenha(void)
{
    Sup *s = tx.s;
    int W = s->w, H = s->h;
    const Destaque *d = &destaques[T.cfg.destaque];
    sup_limpa(s, 0);
    pc_arredondado(s, 0, 0, W, H, 10, pc_pre(0xf41c2433u), pc_pre(0xf8121722u));
    pc_contorno_arred(s, 0, 0, W, H, 10, pc_pre((d->c1 & 0xffffff) | 0xb0000000u));
    pc_icone(s, &ic_executar_32, 14, 13, 255);
    pc_arredondado(s, 56, 12, W - 70, 34, 7, pc_pre(0xff2a3346u), pc_pre(0xff222a3au));
    if (ex_txt[0]) {
        int tw = pc_texto(s, &fonte_ui, 68, 34, ex_txt, 0xffffffffu);
        pc_retangulo(s, 69 + tw, 20, 2, 18, d->c1);
    } else {
        pc_retangulo(s, 68, 20, 2, 18, d->c1);
        pc_texto(s, &fonte_ui, 76, 34, "Digite um comando, um aplicativo ou um arquivo…", pc_pre(0x80ffffffu));
    }
    int y = EX_TOPO;
    int total = ex_total();
    for (int i = 0; i < total; i++) {
        int sel = i == ex_sel;
        if (sel) {
            pc_arredondado(s, 8, y, W - 16, EX_ITEM - 2, 6, d->c1, d->c2);
            pc_arredondado(s, 9, y + 1, W - 18, EX_ITEM / 2, 5, pc_pre(0x40ffffffu), pc_pre(0x08ffffffu));
        }
        char l[200];
        if (i < ex_n) {
            const char *bloq = app_bloqueio(ex_sug[i]);
            pc_icone(s, ex_sug[i]->ic22, 18, y + 6, 255);
            pc_texto(s, &fonte_ui_negrito, 52, y + 22, ex_sug[i]->nome, 0xffffffffu);
            pc_texto_corte(s, &fonte_pequena, 260, y + 22, bloq ? bloq : ex_sug[i]->desc,
                           pc_pre(0xc0dfe6f0u), W - 280);
        } else if (i < ex_n + ex_narq) {
            const char *c = ex_arq[i - ex_n];
            const App *ap = fs_eh_dir(c) ? app_por_id("arquivos") : assoc_app(c);
            pc_icone(s, ap ? ap->ic22 : &ic_arquivos_22, 18, y + 6, 255);
            pc_texto_corte(s, &fonte_ui_negrito, 52, y + 22, fs_nome(c), 0xffffffffu, 200);
            pc_texto_corte(s, &fonte_pequena, 260, y + 22, c, pc_pre(0xc0dfe6f0u), W - 280);
        } else {
            pc_icone(s, &ic_terminal_22, 18, y + 6, 255);
            snprintf(l, sizeof l, "Executar \"%s\"", ex_txt);
            pc_texto_corte(s, &fonte_ui_negrito, 52, y + 22, l, 0xffffffffu, W - 80);
        }
        y += EX_ITEM;
    }
    tela_suja_tudo(&tx);
}

static int ex_altura(void) { return EX_TOPO + ex_total() * EX_ITEM + 8; }

static void ex_recria(void)
{
    int h = ex_altura();
    if (tx.s && tx.s->h != h) {
        uint32_t v = (uint32_t)h;
        xp_configura(&T.x, tx.win, XC_H, &v);
        tela_redim(&tx, EX_W, h);
    }
    ex_desenha();
    tela_envia(&tx);
}

static void ex_fecha(void)
{
    if (!ex_aberto) return;
    ex_aberto = 0;
    xp_solta_ponteiro(&T.x);
    xp_solta_teclado(&T.x);
    tela_destroi(&tx);
}

void executar_abre(void)
{
    if (ex_aberto) return;
    menu_fecha();
    popup_fecha();
    ex_txt[0] = 0; ex_sel = 0;
    ex_reindexa();
    ex_sugestoes();
    tx.fundo = 0xff1c2433u;
    if (tela_cria(&tx, T.x.raiz, (T.W - EX_W) / 2, 70, EX_W, ex_altura(), 1, 1,
                  XM_TECLA | XM_BOTAO | XM_EXPOSE | XM_MOVIMENTO) < 0) return;
    ex_aberto = 1;
    ex_desenha();
    xp_mapeia(&T.x, tx.win);
    tela_envia(&tx);
    xp_agarra_teclado(&T.x, tx.win);
    xp_agarra_ponteiro(&T.x, tx.win, XM_BOTAO | XM_MOVIMENTO);
}

static void abre_executar(void) { executar_abre(); }

static void ex_confirma(void)
{
    char linha[128];
    snprintf(linha, sizeof linha, "%s", ex_txt);
    int sel = ex_sel;
    const App *a = sel < ex_n ? ex_sug[sel] : NULL;
    char arq[512] = "";
    if (sel >= ex_n && sel < ex_n + ex_narq) snprintf(arq, sizeof arq, "%s", ex_arq[sel - ex_n]);
    ex_fecha();
    if (a) app_abre(a);
    else if (arq[0]) { LOG("busca: abrindo %s\n", arq); assoc_abre(arq); }
    else app_executa_linha(linha);
}

static void apaga_ultimo(char *t)
{
    int n = (int)strlen(t);
    if (!n) return;
    n--;
    while (n > 0 && ((unsigned char)t[n] & 0xc0) == 0x80) n--;
    t[n] = 0;
}

int executar_evento(XEvento *e)
{
    if (!ex_aberto || e->janela != tx.win) return 0;
    switch (e->tipo) {
    case XE_EXPOSE: tela_expose(&tx, e->x, e->y, e->w, e->h); break;
    case XE_BOTAO: {
        if (e->x < 0 || e->y < 0 || e->x >= EX_W || e->y >= tx.s->h) { ex_fecha(); break; }
        int i = (e->y - EX_TOPO) / EX_ITEM;
        if (e->y >= EX_TOPO && i < ex_total()) { ex_sel = i; ex_confirma(); }
        break;
    }
    case XE_MOVIMENTO: {
        int i = (e->y - EX_TOPO) / EX_ITEM;
        if (e->y >= EX_TOPO && e->x >= 0 && e->x < EX_W && i < ex_total() && i != ex_sel) {
            ex_sel = i; ex_desenha(); tela_envia(&tx);
        }
        break;
    }
    case XE_TECLA: {
        int shift = e->estado & 1;
        uint32_t ks = xp_keysym(&T.x, e->det, shift);
        int total = ex_total();
        if (ks == 0xff1b) { ex_fecha(); break; }
        if (ks == 0xff0d || ks == 0xff8d) { if (total) ex_confirma(); break; }
        if (ks == 0xff54) { if (total) ex_sel = (ex_sel + 1) % total; ex_desenha(); tela_envia(&tx); break; }
        if (ks == 0xff52) { if (total) ex_sel = (ex_sel + total - 1) % total; ex_desenha(); tela_envia(&tx); break; }
        if (ks == 0xff08) { apaga_ultimo(ex_txt); ex_sel = 0; ex_sugestoes(); ex_recria(); break; }
        if (ks == 0xff09 && ex_n > 0) { snprintf(ex_txt, sizeof ex_txt, "%s", ex_sug[ex_sel < ex_n ? ex_sel : 0]->id); ex_sugestoes(); ex_recria(); break; }
        if (ks >= 0x20 && ks <= 0xff) {
            int n = (int)strlen(ex_txt);
            if (ks < 0x80 && n < 120) { ex_txt[n] = (char)ks; ex_txt[n + 1] = 0; }
            else if (ks >= 0xa0 && n < 119) {
                ex_txt[n] = (char)(0xc0 | (ks >> 6)); ex_txt[n + 1] = (char)(0x80 | (ks & 0x3f)); ex_txt[n + 2] = 0;
            }
            ex_sel = 0;
            ex_sugestoes();
            /* com texto, a primeira sugestão vira "executar" se nada casar */
            ex_recria();
        }
        break;
    }
    default: break;
    }
    return 1;
}

/* ================================================================ Sair */
/* Diálogo "Até logo!" (como a tela de saída do KDE 4): desligar e
   reiniciar pelo reboot(2) do OvsbK, ou só recarregar o Toca. */
static Tela ts;
static int sa_aberto, sa_hover = -1;
#define SA_W 520
#define SA_H 250
enum { SA_DESLIGAR, SA_REINICIAR, SA_TOCA, SA_CANCELAR, SA_N };

static Ret sa_botao(int i)
{
    if (i == SA_CANCELAR) return (Ret){ SA_W - 124, SA_H - 46, 104, 30 };
    return (Ret){ 150 + i * 120, 104, 110, 96 };
}

static void sa_desenha(void)
{
    Sup *s = ts.s;
    const Destaque *d = &destaques[T.cfg.destaque];
    static const char *rot[] = { "Desligar", "Reiniciar", "Recarregar o Toca" };
    const Icone *ic[] = { &ic_sair_48, &ic_reiniciar_48, &ic_pytin_48 };
    sup_limpa(s, 0);
    pc_arredondado(s, 0, 0, SA_W, SA_H, 12, pc_pre(0xf01c2433u), pc_pre(0xf6121722u));
    pc_arredondado(s, 1, 1, SA_W - 2, 60, 11, pc_pre(0x20ffffffu), pc_pre(0x02ffffffu));
    pc_contorno_arred(s, 0, 0, SA_W, SA_H, 12, pc_pre((d->c1 & 0xffffff) | 0xb0000000u));
    pc_icone(s, &ic_pytin_96, 26, 40, 255);
    pc_texto(s, &fonte_titulo, 150, 46, "Até logo!", 0xffffffffu);
    pc_texto(s, &fonte_pequena, 151, 70, "O que você quer fazer?", pc_pre(0xc0dfe6f0u));
    for (int i = 0; i < SA_N; i++) {
        Ret r = sa_botao(i);
        int hov = i == sa_hover;
        if (i == SA_CANCELAR) {
            pc_arredondado(s, r.x, r.y, r.w, r.h, 6, pc_pre(hov ? 0x50ffffffu : 0x28ffffffu),
                           pc_pre(hov ? 0x30ffffffu : 0x10ffffffu));
            int tw = pc_largura(&fonte_ui, "Cancelar");
            pc_texto(s, &fonte_ui, r.x + (r.w - tw) / 2, r.y + 20, "Cancelar", 0xffffffffu);
            continue;
        }
        if (hov) {
            pc_arredondado(s, r.x, r.y, r.w, r.h, 8, d->c1, d->c2);
            pc_arredondado(s, r.x + 1, r.y + 1, r.w - 2, r.h / 2, 7, pc_pre(0x40ffffffu), pc_pre(0x08ffffffu));
        } else {
            pc_arredondado(s, r.x, r.y, r.w, r.h, 8, pc_pre(0x1effffffu), pc_pre(0x0affffffu));
        }
        pc_icone(s, ic[i], r.x + (r.w - 48) / 2, r.y + 12, 255);
        int tw = pc_largura(&fonte_pequena, rot[i]);
        pc_texto(s, &fonte_pequena, r.x + (r.w - tw) / 2, r.y + 82, rot[i], 0xffffffffu);
    }
    tela_suja_tudo(&ts);
}

static void sa_fecha(void)
{
    if (!sa_aberto) return;
    sa_aberto = 0;
    xp_solta_ponteiro(&T.x);
    xp_solta_teclado(&T.x);
    tela_destroi(&ts);
}

void sair_abre(void)
{
    if (sa_aberto) return;
    menu_fecha();
    popup_fecha();
    sa_hover = -1;
    ts.fundo = 0xff1c2433u;
    if (tela_cria(&ts, T.x.raiz, (T.W - SA_W) / 2, (T.H - ALT_PAINEL - SA_H) / 2, SA_W, SA_H, 1, 1,
                  XM_BOTAO | XM_BOTAO_SOLTO | XM_MOVIMENTO | XM_EXPOSE | XM_TECLA) < 0) return;
    sa_aberto = 1;
    sa_desenha();
    xp_mapeia(&T.x, ts.win);
    tela_envia(&ts);
    xp_agarra_ponteiro(&T.x, ts.win, XM_BOTAO | XM_BOTAO_SOLTO | XM_MOVIMENTO);
    xp_agarra_teclado(&T.x, ts.win);
}

static void encerra_sistema(long cmd, const char *quem)
{
    LOG("%s: fechando as janelas\n", quem);
    for (Cliente *c = T.clientes; c; c = c->prox)
        if (!c->interno) wm_fecha(c);
    xp_sync(&T.x);
    usleep(400000);
    long r = sc(169 /* reboot */, 0xfee1dead, 672274793, cmd);
    char m[160];
    snprintf(m, sizeof m, "O kernel recusou o pedido (reboot devolveu %ld). Este TipOS tem o patch de energia?", r);
    notif_envia("Não deu para desligar", m, &ic_info_32);
}

static void sa_executa(int i)
{
    sa_fecha();
    if (i == SA_DESLIGAR) encerra_sistema(0x4321FEDC, "desligar");
    else if (i == SA_REINICIAR) encerra_sistema(0x01234567, "reiniciar");
    else if (i == SA_TOCA) { T.reiniciar = 1; T.rodando = 0; }
}

static int sa_em(int x, int y)
{
    for (int i = 0; i < SA_N; i++) {
        Ret r = sa_botao(i);
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
    }
    return -1;
}

int sair_evento(XEvento *e)
{
    if (!sa_aberto || e->janela != ts.win) return 0;
    switch (e->tipo) {
    case XE_EXPOSE: tela_expose(&ts, e->x, e->y, e->w, e->h); break;
    case XE_MOVIMENTO: {
        int i = sa_em(e->x, e->y);
        if (i != sa_hover) { sa_hover = i; sa_desenha(); tela_envia(&ts); }
        break;
    }
    case XE_BOTAO:
        if (e->x < 0 || e->y < 0 || e->x >= SA_W || e->y >= SA_H) sa_fecha();
        break;
    case XE_BOTAO_SOLTO: {
        int i = sa_em(e->x, e->y);
        if (e->det == 1 && i >= 0) {
            if (i == SA_CANCELAR) sa_fecha();
            else sa_executa(i);
        }
        break;
    }
    case XE_TECLA:
        if (xp_keysym(&T.x, e->det, 0) == 0xff1b) sa_fecha();
        break;
    default: break;
    }
    return 1;
}
