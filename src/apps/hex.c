/* hex.c — Toca Hex: visualizador e editor hexadecimal.
 *
 * Mostra deslocamento, bytes em hexadecimal e a representação ASCII.
 * Lê o arquivo aos pedaços (dá para abrir o Xfbdev de 8 MB sem carregar
 * tudo). Edição: digite dígitos hex (ou texto na coluna ASCII, Tab troca);
 * os bytes mudados ficam em laranja e só vão para o disco depois da
 * confirmação. No TipOS só o /tmp grava (até 64 KB): arquivos de fora
 * podem ser salvos como cópia no /tmp se couberem.
 */
#include "../toca.h"
#include "../fs.h"

#include <ctype.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PAG 65536
#define MAX_EDICOES 8192

typedef struct {
    char caminho[256];
    long tam;
    int fd;
    long pag_ini;               /* cache de leitura */
    uint8_t pag[PAG];
    int pag_ok;
    long cursor, topo;
    int nibble, coluna_ascii;
    long ed_pos[MAX_EDICOES];
    uint8_t ed_val[MAX_EDICOES];
    int ned;
    char ir[32];
} Hex;

static Interno *H_in;
static Hex *H;

static int byte_original(long off)
{
    if (off < 0 || off >= H->tam || H->fd < 0) return -1;
    if (!H->pag_ok || off < H->pag_ini || off >= H->pag_ini + PAG) {
        H->pag_ini = off & ~(long)(PAG - 1);
        lseek(H->fd, H->pag_ini, SEEK_SET);
        long n = 0;
        while (n < PAG) { ssize_t r = read(H->fd, H->pag + n, PAG - n); if (r <= 0) break; n += r; }
        H->pag_ok = 1;
    }
    return H->pag[off - H->pag_ini];
}

static int edicao(long off)
{
    for (int i = H->ned - 1; i >= 0; i--) if (H->ed_pos[i] == off) return i;
    return -1;
}

static int byte_em(long off)
{
    int e = edicao(off);
    return e >= 0 ? H->ed_val[e] : byte_original(off);
}

static void edita(long off, uint8_t v)
{
    int e = edicao(off);
    if (e >= 0) { H->ed_val[e] = v; return; }
    if (H->ned >= MAX_EDICOES) { dlg_mensagem(H_in, "Hex", "Edições demais sem salvar (máximo de 8192 bytes)."); return; }
    H->ed_pos[H->ned] = off; H->ed_val[H->ned] = v; H->ned++;
}

static void titulo(void)
{
    char t[320];
    snprintf(t, sizeof t, "%s%s — Hex", H->ned ? "*" : "", H->caminho[0] ? fs_nome(H->caminho) : "Hex");
    interno_titulo(H_in, t);
}

static void abre(const char *p)
{
    if (H->fd >= 0) close(H->fd);
    H->fd = open(p, O_RDONLY);
    H->ned = 0; H->cursor = 0; H->topo = 0; H->nibble = 0; H->pag_ok = 0;
    if (H->fd < 0) {
        H->caminho[0] = 0; H->tam = 0;
        dlg_mensagem(H_in, "Abrir", fs_erro(-2));
        return;
    }
    snprintf(H->caminho, sizeof H->caminho, "%s", p);
    H->tam = fs_tamanho(p);
    titulo();
    LOG("hex: abriu %s (%ld bytes)\n", p, H->tam);
}

static int grava_em(const char *destino)
{
    if (H->tam > FS_TMP_MAX_ARQUIVO) return -27;
    uint8_t *b = malloc((size_t)H->tam + 1);
    if (!b) return -12;
    for (long i = 0; i < H->tam; i++) b[i] = (uint8_t)byte_em(i);
    char p[256]; snprintf(p, sizeof p, "%s", destino);
    int r = fs_grava(p, b, H->tam);
    free(b);
    if (r == 0) {
        LOG("hex: gravou %d bytes alterados em %s\n", H->ned, p);
        abre(p);
    }
    return r;
}

static void resp_salvar(Interno *in, int ok, const char *t)
{
    (void)in; (void)t;
    if (!ok) return;
    int r = grava_em(H->caminho);
    if (r < 0) dlg_mensagem(H_in, "Salvar", fs_erro(r));
}

static void resp_salvar_como(Interno *in, int ok, const char *p)
{
    (void)in;
    if (!ok) return;
    int r = grava_em(p);
    if (r < 0) dlg_mensagem(H_in, "Salvar como", fs_erro(r));
}

static void salvar(void)
{
    if (!H->ned) { dlg_mensagem(H_in, "Salvar", "Nenhum byte foi alterado."); return; }
    if (!fs_gravavel(H->caminho)) {
        dlg_arquivo(H_in, 1, "/tmp", fs_nome(H->caminho), NULL, resp_salvar_como);
        return;
    }
    char m[300];
    snprintf(m, sizeof m, "Gravar %d byte(s) alterado(s) em %s?\nO arquivo original será substituído.", H->ned, fs_nome(H->caminho));
    dlg_confirma(H_in, "Salvar alterações", m, "Gravar", resp_salvar);
}

static void resp_abrir(Interno *in, int ok, const char *p) { (void)in; if (ok) abre(p); }

static void quadro(Interno *in, Ui *ui)
{
    (void)in;
    Sup *s = ui->s;
    int W = s->w, Hh = s->h;
    ui_fundo(ui);
    pc_degrade(s, 0, 0, W, 40, 0xfffbfcfdu, 0xffe6ebf1u);
    pc_linha_h(s, 0, 40, W, 0xffd0d6de);
    if (ui_botao(ui, 6, 5, 70, 30, "Abrir…", NULL)) dlg_arquivo(H_in, 0, "/bin", NULL, NULL, resp_abrir);
    if (ui_botao(ui, 80, 5, 70, 30, "Salvar", NULL)) salvar();
    if (ui_botao(ui, 154, 5, 104, 30, "Desfazer tudo", NULL)) { H->ned = 0; titulo(); }
    pc_texto(s, &fonte_pequena, 272, 25, "Ir para:", ui_cor_suave());
    if (ui_campo(ui, 320, 6, 120, H->ir, sizeof H->ir) == 1) {
        long v = strtol(H->ir, NULL, 0);
        if (v >= 0 && v < H->tam) { H->cursor = v; H->topo = v & ~15L; H->nibble = 0; }
        ui->foco = 0;
    }
    pc_texto(s, &fonte_pequena, 450, 25, "(0x… = hex)", ui_cor_suave());
    int lin_h = 17, y0 = 70, vis = (Hh - y0 - 30) / lin_h;
    /* cabeçalho de colunas */
    pc_texto(s, &fonte_pequena, 12, 60, "Deslocamento", ui_cor_suave());
    for (int k = 0; k < 16; k++) {
        char c[4]; snprintf(c, sizeof c, "%02X", k);
        pc_texto(s, &fonte_pequena, 104 + k * 24 + (k >= 8 ? 8 : 0), 60, c, ui_cor_suave());
    }
    pc_texto(s, &fonte_pequena, 510, 60, "ASCII", ui_cor_suave());
    if (!H->caminho[0]) {
        pc_texto(s, &fonte_ui, 20, 120, "Abra um arquivo (ou arraste um do Toca Arquivos para cá).", ui_cor_suave());
        return;
    }
    long linhas = (H->tam + 15) / 16;
    /* teclado */
    if (!ui->bloqueado && !ui->foco_texto && ui->ks) {
        long c = H->cursor;
        if (ui->ks == UI_TECLA_DIR) { c++; H->nibble = 0; }
        else if (ui->ks == UI_TECLA_ESQ) { c--; H->nibble = 0; }
        else if (ui->ks == UI_TECLA_BAIXO) c += 16;
        else if (ui->ks == UI_TECLA_CIMA) c -= 16;
        else if (ui->ks == UI_TECLA_PGDN) c += 16L * vis;
        else if (ui->ks == UI_TECLA_PGUP) c -= 16L * vis;
        else if (ui->ks == UI_TECLA_INICIO) c = 0;
        else if (ui->ks == UI_TECLA_FIM) c = H->tam - 1;
        else if (ui->ks == UI_TECLA_TAB) H->coluna_ascii = !H->coluna_ascii;
        else if (ui_atalho(ui, 4, 's')) salvar();
        else if (H->coluna_ascii && ui->ch >= 0x20 && ui->ch < 0x7f) { edita(c, (uint8_t)ui->ch); c++; titulo(); }
        else if (!H->coluna_ascii && isxdigit(ui->ch)) {
            int d = isdigit(ui->ch) ? ui->ch - '0' : tolower(ui->ch) - 'a' + 10;
            int v = byte_em(c);
            v = H->nibble ? (v & 0xf0) | d : (v & 0x0f) | (d << 4);
            edita(c, (uint8_t)v);
            if (H->nibble) { c++; H->nibble = 0; } else H->nibble = 1;
            titulo();
        }
        if (c < 0) c = 0;
        if (c >= H->tam) c = H->tam - 1;
        H->cursor = c;
        if (c / 16 < H->topo / 16) H->topo = (c / 16) * 16;
        if (c / 16 >= H->topo / 16 + vis) H->topo = (c / 16 - vis + 1) * 16;
    }
    if (!ui->bloqueado && ui->roda && ui_dentro(ui, 0, y0, W, vis * lin_h)) {
        H->topo += ui->roda * 3 * 16;
        if (H->topo > (linhas - vis) * 16) H->topo = (linhas - vis) * 16;
        if (H->topo < 0) H->topo = 0;
    }
    /* clique escolhe o byte */
    if (!ui->bloqueado && ui->apertou == 1 && ui_dentro(ui, 100, y0, W - 120, vis * lin_h)) {
        int l = (ui->my - y0) / lin_h, k;
        if (ui->mx >= 506) { k = (ui->mx - 510) / 8; H->coluna_ascii = 1; }
        else { int xx = ui->mx - 104; if (xx > 8 * 24) xx -= 8; k = xx / 24; H->coluna_ascii = 0; }
        if (k >= 0 && k < 16 && H->topo + l * 16 + k < H->tam) { H->cursor = H->topo + l * 16 + k; H->nibble = 0; }
        ui->foco = 0;
    }
    pc_retangulo(s, 6, y0 - 2, W - 26, vis * lin_h + 4, 0xffffffffu);
    pc_contorno_arred(s, 6, y0 - 2, W - 26, vis * lin_h + 4, 3, ui_cor_borda());
    const Destaque *d = &destaques[T.cfg.destaque];
    for (int l = 0; l < vis; l++) {
        long base = H->topo + l * 16L;
        if (base >= H->tam) break;
        int y = y0 + l * lin_h;
        char o[16]; snprintf(o, sizeof o, "%08lX", base);
        pc_texto(s, &fonte_ui, 12, y + 13, o, ui_cor_suave());
        char asc[2] = { 0, 0 };
        for (int k = 0; k < 16 && base + k < H->tam; k++) {
            long off = base + k;
            int v = byte_em(off), mud = edicao(off) >= 0;
            int hx = 104 + k * 24 + (k >= 8 ? 8 : 0), ax = 510 + k * 8;
            if (off == H->cursor) {
                if (!H->coluna_ascii) pc_arredondado(s, hx - 3, y, 22, lin_h, 3, d->c1, d->c2);
                else pc_arredondado(s, hx - 3, y, 22, lin_h, 3, pc_pre(0x40000000u | (d->c1 & 0xffffff)), pc_pre(0x40000000u | (d->c1 & 0xffffff)));
                if (H->coluna_ascii) pc_arredondado(s, ax - 1, y, 10, lin_h, 2, d->c1, d->c2);
                else pc_arredondado(s, ax - 1, y, 10, lin_h, 2, pc_pre(0x40000000u | (d->c1 & 0xffffff)), pc_pre(0x40000000u | (d->c1 & 0xffffff)));
            }
            char hb[4]; snprintf(hb, sizeof hb, "%02X", v);
            uint32_t cor = off == H->cursor && !H->coluna_ascii ? 0xffffffffu : mud ? 0xffd9650cu : ui_cor_texto();
            pc_texto(s, mud ? &fonte_ui_negrito : &fonte_ui, hx, y + 13, hb, cor);
            asc[0] = (char)(v >= 0x20 && v < 0x7f ? v : '.');
            pc_texto(s, &fonte_ui, ax, y + 13, asc, mud ? 0xffd9650cu : (off == H->cursor && H->coluna_ascii ? 0xffffffffu : 0xff4a5262u));
        }
    }
    long pos = H->topo / 16;
    int ip = (int)pos;
    if (ui_rolagem(ui, W - 18, y0 - 2, vis * lin_h + 4, (int)linhas, vis, &ip)) H->topo = (long)ip * 16;
    char st[300];
    int v = byte_em(H->cursor);
    snprintf(st, sizeof st, "%s · %ld bytes · cursor 0x%lX (%ld) = 0x%02X %d · %d alterado(s) · %s · Tab troca hex/ASCII",
             fs_nome(H->caminho), H->tam, H->cursor, H->cursor, v < 0 ? 0 : v, v < 0 ? 0 : v, H->ned,
             fs_gravavel(H->caminho) ? "gravável" : "somente leitura");
    pc_texto_corte(s, &fonte_pequena, 10, Hh - 10, st, ui_cor_suave(), W - 20);
}

static void fechando(Interno *in) { (void)in; if (H) { if (H->fd >= 0) close(H->fd); free(H); } H = NULL; H_in = NULL; }

static void soltar(Interno *in, int tipo, const char *dados, int x, int y)
{
    (void)in; (void)x; (void)y;
    if (tipo == DND_ARQUIVOS) abre(dados);
}

static int janela(void)
{
    if (H_in && interno_cliente(H_in)) { wm_restaura(interno_cliente(H_in)); return 1; }
    Interno *in = interno_novo(app_por_id("hex"), 680, 480);
    if (!in) return 0;
    H = calloc(1, sizeof *H);
    if (!H) return 0;
    H->fd = -1;
    H_in = in;
    in->estado = H;
    in->quadro = quadro;
    in->fechando = fechando;
    in->soltar = soltar;
    interno_mostra(in);
    return 1;
}

void hex_abre(void) { if (janela()) { if (!H->caminho[0]) abre("/bin/toca-notifica"); interno_redesenha(H_in); } }
void hex_abre_arquivo(const char *p) { if (janela()) { abre(p); interno_redesenha(H_in); } }
