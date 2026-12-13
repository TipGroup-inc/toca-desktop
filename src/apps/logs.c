/* logs.c — Toca Logs: registros do Toca e diagnóstico do sistema.
 *
 * Fontes reais disponíveis no TipOS:
 *   - Toca: as últimas 400 linhas registradas nesta sessão (em memória);
 *   - Diagnóstico: roda a /bin/toca-sonda e mostra o que ela mediu;
 *   - arquivos .log no /tmp.
 * O kernel OvsbK só escreve no serial: não há klogctl, /dev/kmsg nem
 * /proc/kmsg. O app explica isso em vez de inventar um log do kernel.
 */
#include "../toca.h"
#include "../fs.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MAX_LIN 2000

typedef struct {
    int fonte;                  /* 0 Toca, 1 diagnóstico, 2 arquivo, 3 kernel */
    char *texto;                /* texto da fonte (linhas separadas por \n) */
    char *lin[MAX_LIN];
    int nlin;
    int vis[MAX_LIN];           /* índices das linhas que passam no filtro */
    int nvis, sel, rol;
    char filtro[96];
    int so_falhas;
    char arquivo[256];
    char status[200];
} Logs;

static Interno *L_in;
static Logs *L;

static const char *nota_kernel =
    "O kernel OvsbK escreve o log dele só na porta serial (COM1).\n"
    "Não há klogctl(2), /dev/kmsg nem /proc/kmsg no TipOS: um programa não tem como ler esse log.\n"
    "Para ver: rode o QEMU com -serial stdio (o rodar-tipos.sh já faz isso) e olhe o terminal do host.\n"
    "O diagnóstico (toca-sonda) confere essa ausência a cada execução: veja a fonte Diagnóstico.";

static void quebra(void)
{
    L->nlin = 0;
    for (char *p = L->texto; p && *p && L->nlin < MAX_LIN;) {
        L->lin[L->nlin++] = p;
        char *nl = strchr(p, '\n');
        if (!nl) break;
        *nl = 0;
        p = nl + 1;
    }
}

static int eh_falha(const char *l)
{
    return strstr(l, "FALHA") || strstr(l, "erro") || strstr(l, "Erro") || strstr(l, "EXC") || strstr(l, "falhou");
}

static void filtra(void)
{
    L->nvis = 0;
    for (int i = 0; i < L->nlin; i++) {
        if (L->so_falhas && !eh_falha(L->lin[i])) continue;
        if (L->filtro[0] && !strcasestr(L->lin[i], L->filtro)) continue;
        L->vis[L->nvis++] = i;
    }
    if (L->sel >= L->nvis) L->sel = L->nvis - 1;
}

static void carrega(void)
{
    free(L->texto); L->texto = NULL;
    if (L->fonte == 0) {
        const char *ls[400];
        int n = toca_log_linhas(ls, 400);
        size_t tot = 1;
        for (int i = 0; i < n; i++) tot += strlen(ls[i]) + 1;
        L->texto = malloc(tot);
        if (L->texto) {
            L->texto[0] = 0;
            for (int i = 0; i < n; i++) { strcat(L->texto, ls[i]); strcat(L->texto, "\n"); }
        }
        snprintf(L->status, sizeof L->status, "%d linhas registradas pelo Toca nesta sessão (as mais antigas saem depois de 400)", n);
    } else if (L->fonte == 1) {
        long n;
        if (fs_le("/tmp/toca-sonda.log", &L->texto, &n, 65536) < 0) {
            L->texto = strdup("Clique em \"Rodar diagnóstico\" para medir o sistema agora.");
            snprintf(L->status, sizeof L->status, "o diagnóstico ainda não rodou nesta sessão");
        } else snprintf(L->status, sizeof L->status, "saída da /bin/toca-sonda (%ld bytes, /tmp/toca-sonda.log)", n);
    } else if (L->fonte == 2) {
        long n;
        if (!L->arquivo[0] || fs_le(L->arquivo, &L->texto, &n, 1 << 20) < 0) {
            L->texto = strdup("Escolha um arquivo .log com \"Abrir arquivo…\".");
            snprintf(L->status, sizeof L->status, "nenhum arquivo aberto");
        } else snprintf(L->status, sizeof L->status, "%s (%ld bytes)", L->arquivo, n);
    } else {
        L->texto = strdup(nota_kernel);
        snprintf(L->status, sizeof L->status, "o log do kernel não é acessível de dentro do TipOS");
    }
    quebra();
    filtra();
    L->rol = L->nvis > 0 ? L->nvis - 1 : 0;
}

static void diagnostico(void)
{
    static const char *const argv[] = { "/bin/toca-sonda", NULL };
    LOG("logs: rodando o diagnóstico (toca-sonda)\n");
    int r = app_executa_e_espera(argv, "/tmp/toca-sonda.log", 20000);
    LOG("logs: diagnóstico terminou (código %d)\n", r);
    L->fonte = 1;
    carrega();
}

static void resp_exportar(Interno *in, int ok, const char *p)
{
    (void)in;
    if (!ok) return;
    size_t tot = 256;
    for (int i = 0; i < L->nvis; i++) tot += strlen(L->lin[L->vis[i]]) + 1;
    char *b = malloc(tot);
    if (!b) return;
    static const char *nomes[] = { "Toca", "Diagnóstico (toca-sonda)", "Arquivo", "Kernel" };
    int k = snprintf(b, tot, "Relatório do Toca Logs\nFonte: %s\nFiltro: %s%s\nLinhas: %d\n\n", nomes[L->fonte],
                     L->filtro[0] ? L->filtro : "(nenhum)", L->so_falhas ? " · só falhas" : "", L->nvis);
    for (int i = 0; i < L->nvis; i++) k += snprintf(b + k, tot - k, "%s\n", L->lin[L->vis[i]]);
    int r = fs_grava(p, b, k);
    free(b);
    if (r < 0) dlg_mensagem(L_in, "Exportar", fs_erro(r));
    else {
        char m[300]; snprintf(m, sizeof m, "Relatório salvo em %s (%d linhas).", p, L->nvis);
        dlg_mensagem(L_in, "Exportar", m);
        LOG("logs: exportou %d linhas para %s\n", L->nvis, p);
    }
}

static void resp_abrir(Interno *in, int ok, const char *p)
{
    (void)in;
    if (!ok) return;
    snprintf(L->arquivo, sizeof L->arquivo, "%s", p);
    L->fonte = 2;
    carrega();
}

static void item(Ui *ui, int i, int x, int y, int w, int h, int sel, void *d)
{
    (void)d;
    const char *l = L->lin[L->vis[i]];
    uint32_t c = sel ? 0xffffffffu : eh_falha(l) ? 0xffb8342au : strstr(l, "INFO") ? 0xff6a5a20u : ui_cor_texto();
    if (!sel && eh_falha(l)) pc_retangulo(ui->s, x, y + 2, 3, h - 4, 0xffe0483au);
    pc_texto_corte(ui->s, &fonte_pequena, x + 8, y + h / 2 + 4, l, c, w - 12);
}

static void quadro(Interno *in, Ui *ui)
{
    (void)in;
    Sup *s = ui->s;
    int W = s->w, H = s->h;
    ui_fundo(ui);
    static const char *abas[] = { "Toca", "Diagnóstico", "Arquivo", "Kernel" };
    if (ui_abas(ui, 8, 8, W - 16, abas, 4, &L->fonte)) carrega();
    int y = 48;
    pc_texto(s, &fonte_pequena, 10, y + 18, "Filtro:", ui_cor_suave());
    if (ui_campo(ui, 54, y, 220, L->filtro, sizeof L->filtro)) filtra();
    if (ui_caixa(ui, 286, y + 5, "Só falhas", &L->so_falhas)) filtra();
    int x = W - 8;
    x -= 96; if (ui_botao(ui, x, y, 92, 28, "Exportar…", NULL)) dlg_arquivo(L_in, 1, "/tmp", "relatorio-logs.txt", NULL, resp_exportar);
    x -= 96; if (ui_botao(ui, x, y, 92, 28, "Atualizar", NULL)) carrega();
    if (L->fonte == 1) { x -= 150; if (ui_botao_forte(ui, x, y, 146, 28, "Rodar diagnóstico")) diagnostico(); }
    if (L->fonte == 2) { x -= 130; if (ui_botao(ui, x, y, 126, 28, "Abrir arquivo…", NULL)) dlg_arquivo(L_in, 0, "/tmp", NULL, "log,txt", resp_abrir); }
    ui_lista(ui, 8, y + 36, W - 16, H - y - 36 - 26, L->nvis, 20, &L->sel, &L->rol, item, NULL);
    char st[300];
    snprintf(st, sizeof st, "%s · mostrando %d de %d", L->status, L->nvis, L->nlin);
    pc_texto_corte(s, &fonte_pequena, 10, H - 9, st, ui_cor_suave(), W - 20);
    if (L->fonte == 0) ui->precisa_tick = 0;
}

static void fechando(Interno *in) { (void)in; if (L) { free(L->texto); free(L); } L = NULL; L_in = NULL; }

void logs_abre(void)
{
    if (L_in && interno_cliente(L_in)) { carrega(); wm_restaura(interno_cliente(L_in)); interno_redesenha(L_in); return; }
    Interno *in = interno_novo(app_por_id("logs"), 760, 480);
    if (!in) return;
    L = calloc(1, sizeof *L);
    if (!L) return;
    L->sel = -1;
    L_in = in;
    in->estado = L;
    in->quadro = quadro;
    in->fechando = fechando;
    carrega();
    interno_mostra(in);
}
