/* archive.c — Toca Archive: arquivos compactados (.tar, .tar.gz, .tgz, .gz).
 *
 * Formatos tecnicamente viáveis hoje: tar (ustar) e gzip, com o DEFLATE do
 * próprio Toca (zip.c). Lista o conteúdo, extrai para o /tmp e cria
 * .tar.gz a partir de arquivos adicionados. Limites do TipOS: a extração
 * só grava no /tmp, até 16 arquivos de 64 KB — o app avisa o que não coube.
 */
#include "../toca.h"
#include "../fs.h"
#include "../zip.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MAX_ITENS 256

typedef struct { char nome[100]; long tam; long off; int dir; } Item;

typedef struct {
    char caminho[256];
    uint8_t *dados;             /* conteúdo descompactado (tar ou o arquivo do .gz) */
    long n;
    int eh_tar;
    Item it[MAX_ITENS];
    int ni, sel, rol;
    /* criação */
    int criando;
    char add[16][256];
    int nadd;
    char status[200];
} Arc;

static Interno *A_in;
static Arc *A;

static long octal(const char *s, int n)
{
    long v = 0;
    for (int i = 0; i < n && s[i]; i++) if (s[i] >= '0' && s[i] <= '7') v = v * 8 + (s[i] - '0');
    return v;
}

static void le_tar(void)
{
    A->ni = 0;
    long p = 0;
    while (p + 512 <= A->n && A->ni < MAX_ITENS) {
        const char *h = (const char *)A->dados + p;
        if (!h[0]) break;
        Item *it = &A->it[A->ni];
        char pre[156] = { 0 };
        if (!memcmp(h + 257, "ustar", 5) && h[345]) snprintf(pre, sizeof pre, "%.155s/", h + 345);
        snprintf(it->nome, sizeof it->nome, "%s%.100s", pre, h);
        it->tam = octal(h + 124, 12);
        it->dir = h[156] == '5' || (it->nome[0] && it->nome[strlen(it->nome) - 1] == '/');
        it->off = p + 512;
        if (h[156] == '0' || h[156] == 0 || h[156] == '5') A->ni++;
        p += 512 + ((it->tam + 511) / 512) * 512;
    }
}

static void abre(const char *p)
{
    free(A->dados); A->dados = NULL; A->n = 0; A->ni = 0; A->sel = -1; A->criando = 0;
    snprintf(A->caminho, sizeof A->caminho, "%s", p);
    char *bruto; long nb;
    int r = fs_le(p, &bruto, &nb, 32L * 1024 * 1024);
    if (r < 0) { snprintf(A->status, sizeof A->status, "%s", fs_erro(r)); return; }
    const char *x = fs_ext(p);
    int gz = nb > 2 && (uint8_t)bruto[0] == 0x1f && (uint8_t)bruto[1] == 0x8b;
    if (gz) {
        uint8_t *d;
        long k = zip_gunzip((uint8_t *)bruto, (size_t)nb, &d, 64L * 1024 * 1024);
        free(bruto);
        if (k < 0) { snprintf(A->status, sizeof A->status, k == -3 ? "CRC do gzip não confere: arquivo corrompido." : "Não consegui descompactar (gzip inválido)."); return; }
        A->dados = d; A->n = k;
    } else {
        A->dados = (uint8_t *)bruto; A->n = nb;
    }
    A->eh_tar = A->n >= 512 && (!memcmp(A->dados + 257, "ustar", 5) || !strcasecmp(x, "tar") || !strcasecmp(x, "tgz") ||
                                strstr(fs_nome(p), ".tar.gz"));
    if (A->eh_tar) le_tar();
    else {
        /* .gz de um arquivo só: o item é o próprio conteúdo */
        A->ni = 1;
        char nome[100]; snprintf(nome, sizeof nome, "%s", fs_nome(p));
        char *ponto = strrchr(nome, '.');
        if (ponto && !strcasecmp(ponto, ".gz")) *ponto = 0;
        snprintf(A->it[0].nome, sizeof A->it[0].nome, "%s", nome);
        A->it[0].tam = A->n; A->it[0].off = 0; A->it[0].dir = 0;
    }
    snprintf(A->status, sizeof A->status, "%s: %d item(ns), %ld bytes descompactados%s", gz ? "gzip" : "tar", A->ni, A->n,
             A->eh_tar ? "" : (gz ? " (gzip de um arquivo só)" : ""));
    char t[300]; snprintf(t, sizeof t, "%s — Archive", fs_nome(p));
    interno_titulo(A_in, t);
    LOG("archive: abriu %s (%d itens)\n", p, A->ni);
}

static int extrai_item(int i, const char *dest, char *msg, int nmsg)
{
    Item *it = &A->it[i];
    char p[512]; fs_junta(p, sizeof p, dest, it->nome);
    int n = (int)strlen(p);
    if (n && p[n - 1] == '/') p[n - 1] = 0;
    /* cria as pastas do caminho dentro do destino */
    for (char *b = p + strlen(dest) + 1; *b; b++) if (*b == '/') { *b = 0; fs_mkdir(p); *b = '/'; }
    if (it->dir) { int r = fs_mkdir(p); return r == -17 ? 0 : r; }
    if (it->off + it->tam > A->n) { snprintf(msg, nmsg, "%s: dados truncados", it->nome); return -22; }
    int r = fs_grava(p, A->dados + it->off, it->tam);
    if (r < 0) snprintf(msg, nmsg, "%s: %s", it->nome, fs_erro(r));
    return r;
}

static void resp_extrair(Interno *in, int ok, const char *dest)
{
    (void)in;
    if (!ok || !dest[0]) return;
    if (!fs_gravavel(dest)) { dlg_mensagem(A_in, "Extrair", fs_erro(-30)); return; }
    if (!fs_eh_dir(dest)) { int r = fs_mkdir(dest); if (r < 0) { dlg_mensagem(A_in, "Extrair", fs_erro(r)); return; } }
    int ok_n = 0, falhas = 0;
    char ultima[200] = "";
    int so_um = in->dados[0];
    for (int i = 0; i < A->ni; i++) {
        if (so_um && i != A->sel) continue;
        if (extrai_item(i, dest, ultima, sizeof ultima) == 0) ok_n++; else falhas++;
    }
    char m[400];
    snprintf(m, sizeof m, "%d item(ns) extraído(s) em %s.%s%s", ok_n, dest, falhas ? "\nNão couberam: " : "", falhas ? ultima : "");
    if (falhas) snprintf(m + strlen(m), sizeof m - strlen(m), "\n(%d falha(s) — o /tmp do TipOS guarda até 16 arquivos de 64 KB)", falhas);
    LOG("archive: extraiu %d item(ns) em %s (%d falha(s))\n", ok_n, dest, falhas);
    dlg_mensagem(A_in, "Extrair", m);
}

static void extrair(int so_selecionado)
{
    if (!A->ni) return;
    char dest[256], base[96];
    snprintf(base, sizeof base, "%s", fs_nome(A->caminho));
    char *p = strstr(base, ".tar"); if (p) *p = 0;
    p = strrchr(base, '.'); if (p && !strcasecmp(p, ".gz")) *p = 0;
    snprintf(dest, sizeof dest, "/tmp/%s", base);
    A_in->dados[0] = so_selecionado && A->sel >= 0;
    dlg_texto(A_in, so_selecionado ? "Extrair item" : "Extrair tudo", "Extrair para a pasta:", dest, resp_extrair);
}

/* ------------------------------------------------------------ criar .tar.gz */
static void cab_tar(uint8_t *h, const char *nome, long tam)
{
    memset(h, 0, 512);
    snprintf((char *)h, 100, "%s", nome);
    snprintf((char *)h + 100, 8, "%07o", 0644);
    snprintf((char *)h + 108, 8, "%07o", 0);
    snprintf((char *)h + 116, 8, "%07o", 0);
    snprintf((char *)h + 124, 12, "%011lo", tam);
    snprintf((char *)h + 136, 12, "%011o", 0);
    memset(h + 148, ' ', 8);
    h[156] = '0';
    memcpy(h + 257, "ustar", 6);
    memcpy(h + 263, "00", 2);
    unsigned soma = 0;
    for (int i = 0; i < 512; i++) soma += h[i];
    snprintf((char *)h + 148, 8, "%06o", soma);
}

static void resp_criar(Interno *in, int ok, const char *destino)
{
    (void)in;
    if (!ok || !A->nadd) return;
    long cap = 1024;
    for (int i = 0; i < A->nadd; i++) cap += 512 + ((fs_tamanho(A->add[i]) + 511) / 512) * 512;
    uint8_t *tar = calloc(1, (size_t)cap);
    if (!tar) { dlg_mensagem(A_in, "Criar", fs_erro(-12)); return; }
    long p = 0;
    for (int i = 0; i < A->nadd; i++) {
        char *d; long n;
        if (fs_le(A->add[i], &d, &n, cap) < 0) continue;
        cab_tar(tar + p, fs_nome(A->add[i]), n);
        memcpy(tar + p + 512, d, (size_t)n);
        p += 512 + ((n + 511) / 512) * 512;
        free(d);
    }
    p += 1024; /* dois blocos zerados fecham o tar */
    uint8_t *gz;
    long k = zip_gzip(tar, (size_t)p, NULL, &gz);
    free(tar);
    if (k < 0) { dlg_mensagem(A_in, "Criar", "Falha ao compactar."); return; }
    char dest[256]; snprintf(dest, sizeof dest, "%s", destino);
    if (!strstr(dest, ".tar.gz") && strcasecmp(fs_ext(dest), "tgz")) strncat(dest, ".tar.gz", sizeof dest - strlen(dest) - 1);
    int r = fs_grava(dest, gz, k);
    free(gz);
    if (r < 0) {
        char m[300]; snprintf(m, sizeof m, "Não consegui gravar %s (%ld bytes).\n%s", dest, k, fs_erro(r));
        dlg_mensagem(A_in, "Criar", m);
        return;
    }
    LOG("archive: criou %s com %d arquivo(s), %ld bytes\n", dest, A->nadd, k);
    A->nadd = 0;
    abre(dest);
}

static void resp_adicionar(Interno *in, int ok, const char *p)
{
    (void)in;
    if (!ok || fs_eh_dir(p)) return;
    if (A->nadd < 16) snprintf(A->add[A->nadd++], sizeof A->add[0], "%s", p);
}

static void item(Ui *ui, int i, int x, int y, int w, int h, int sel, void *d)
{
    (void)d;
    if (A->criando) {
        pc_icone(ui->s, &ic_janela_16, x + 6, y + (h - 16) / 2, 255);
        pc_texto_corte(ui->s, &fonte_ui, x + 28, y + h / 2 + 5, A->add[i], sel ? 0xffffffffu : ui_cor_texto(), w - 40);
        return;
    }
    const Item *it = &A->it[i];
    pc_icone(ui->s, it->dir ? &ic_pasta_16 : &ic_janela_16, x + 6, y + (h - 16) / 2, 255);
    pc_texto_corte(ui->s, &fonte_ui, x + 28, y + h / 2 + 5, it->nome, sel ? 0xffffffffu : ui_cor_texto(), w - 140);
    if (!it->dir) {
        char t[32]; fs_tamanho_humano(it->tam, t);
        pc_texto(ui->s, &fonte_pequena, x + w - 100, y + h / 2 + 4, t, sel ? 0xffffffffu : ui_cor_suave());
    }
}

static void resp_abrir(Interno *in, int ok, const char *p) { (void)in; if (ok) abre(p); }

static void quadro(Interno *in, Ui *ui)
{
    (void)in;
    Sup *s = ui->s;
    int W = s->w, H = s->h;
    ui_fundo(ui);
    pc_degrade(s, 0, 0, W, 40, 0xfffbfcfdu, 0xffe6ebf1u);
    pc_linha_h(s, 0, 40, W, 0xffd0d6de);
    int x = 6;
    if (ui_botao(ui, x, 5, 70, 30, "Abrir…", NULL))
        dlg_arquivo(A_in, 0, "/share/fonts/X11/misc", NULL, "tar,gz,tgz", resp_abrir);
    x += 74;
    if (!A->criando) {
        if (ui_botao(ui, x, 5, 104, 30, "Extrair tudo", NULL)) extrair(0);
        x += 108;
        if (ui_botao(ui, x, 5, 96, 30, "Extrair item", NULL) && A->sel >= 0) extrair(1);
        x += 106;
        if (ui_botao(ui, x, 5, 104, 30, "Novo .tar.gz", NULL)) { A->criando = 1; A->nadd = 0; A->sel = -1;
            snprintf(A->status, sizeof A->status, "Adicione arquivos (botão ou arrastando do Toca Arquivos) e crie."); }
    } else {
        if (ui_botao(ui, x, 5, 100, 30, "Adicionar…", NULL)) dlg_arquivo(A_in, 0, "/tmp", NULL, NULL, resp_adicionar);
        x += 104;
        if (ui_botao_forte(ui, x, 5, 110, 30, "Criar .tar.gz") && A->nadd)
            dlg_arquivo(A_in, 1, "/tmp", "pacote.tar.gz", NULL, resp_criar);
        x += 114;
        if (ui_botao(ui, x, 5, 80, 30, "Cancelar", NULL)) A->criando = 0;
    }
    int n = A->criando ? A->nadd : A->ni;
    int at = ui_lista(ui, 8, 48, W - 16, H - 48 - 30, n, 26, &A->sel, &A->rol, item, NULL);
    if (at >= 0 && !A->criando) extrair(1);
    pc_texto_corte(s, &fonte_pequena, 10, H - 10, A->status[0] ? A->status : "Abra um .tar, .tar.gz, .tgz ou .gz.",
                   ui_cor_suave(), W - 20);
}

static void fechando(Interno *in) { (void)in; if (A) { free(A->dados); free(A); } A = NULL; A_in = NULL; }

static void soltar(Interno *in, int tipo, const char *dados, int x, int y)
{
    (void)in; (void)x; (void)y;
    if (tipo != DND_ARQUIVOS) return;
    const char *e = fs_ext(dados);
    if (!A->criando && (!strcasecmp(e, "gz") || !strcasecmp(e, "tar") || !strcasecmp(e, "tgz"))) { abre(dados); return; }
    if (!A->criando) { A->criando = 1; A->nadd = 0; }
    if (A->nadd < 16 && !fs_eh_dir(dados)) snprintf(A->add[A->nadd++], sizeof A->add[0], "%s", dados);
}

static int janela(void)
{
    if (A_in && interno_cliente(A_in)) { wm_restaura(interno_cliente(A_in)); return 1; }
    Interno *in = interno_novo(app_por_id("archive"), 640, 440);
    if (!in) return 0;
    A = calloc(1, sizeof *A);
    if (!A) return 0;
    A->sel = -1;
    A_in = in;
    in->estado = A;
    in->quadro = quadro;
    in->fechando = fechando;
    in->soltar = soltar;
    interno_mostra(in);
    return 1;
}

void archive_abre(void) { janela(); }
void archive_abre_arquivo(const char *p) { if (janela()) { abre(p); interno_redesenha(A_in); } }
