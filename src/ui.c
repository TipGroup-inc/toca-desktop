/* ui.c — kit de interface do Toca em modo imediato (ver ui.h). */
#include "toca.h"
#include "fs.h"

#include <stdlib.h>
#include <string.h>

int ui_lista_menu = -1;
int ui_lista_arrasto = -1;

/* ------------------------------------------------------------ tema */
uint32_t ui_cor_texto(void) { return 0xff222a38u; }
uint32_t ui_cor_suave(void) { return 0xff6a7486u; }
uint32_t ui_cor_fundo(void) { return 0xfff3f5f8u; }
uint32_t ui_cor_borda(void) { return 0xffb4bcc8u; }
static const Destaque *dest(void) { return &destaques[T.cfg.destaque]; }

int ui_id(Ui *ui) { return ui->prox_id++; }

int ui_dentro(Ui *ui, int x, int y, int w, int h)
{
    return ui->mx >= x && ui->mx < x + w && ui->my >= y && ui->my < y + h;
}

/* Lógica comum de botão: devolve 1 no soltar dentro, depois de apertar dentro. */
static int logica_botao(Ui *ui, int id, int x, int y, int w, int h)
{
    if (ui->bloqueado) return 0;
    int dentro = ui_dentro(ui, x, y, w, h);
    if (dentro) ui->quente = id;
    if (dentro && ui->apertou == 1) ui->ativo = id;
    if (ui->soltou == 1 && ui->ativo == id) {
        ui->ativo = 0;
        return dentro;
    }
    return 0;
}

void ui_fundo(Ui *ui) { sup_limpa(ui->s, ui_cor_fundo()); }

void ui_rotulo(Ui *ui, int x, int y, const char *txt, const Fonte *f, uint32_t cor)
{
    pc_texto(ui->s, f ? f : &fonte_ui, x, y, txt, cor ? cor : ui_cor_texto());
}

void ui_grupo(Ui *ui, int x, int y, int w, int h, const char *titulo)
{
    pc_arredondado(ui->s, x, y, w, h, 6, 0xfffafbfcu, 0xfff0f3f7u);
    pc_contorno_arred(ui->s, x, y, w, h, 6, 0xffd5dbe3u);
    if (titulo) pc_texto(ui->s, &fonte_ui_negrito, x + 10, y + 18, titulo, ui_cor_texto());
}

void ui_separador(Ui *ui, int x, int y, int w) { pc_linha_h(ui->s, x, y, w, 0xffd5dbe3u); }

/* ------------------------------------------------------------ botões */
static void desenha_botao(Ui *ui, int id, int x, int y, int w, int h, int forte, int ligado)
{
    Sup *s = ui->s;
    int hov = ui->quente == id && !ui->bloqueado, prs = ui->ativo == id && hov;
    const Destaque *d = dest();
    if (forte || ligado) {
        pc_arredondado(s, x, y, w, h, 6, prs ? d->c2 : (hov ? d->c1 : d->c2), prs ? d->escuro : (hov ? d->c2 : d->escuro));
        pc_contorno_arred(s, x, y, w, h, 6, d->escuro);
    } else {
        uint32_t c1 = prs ? 0xffdde3eau : (hov ? 0xffffffffu : 0xfffbfcfdu);
        uint32_t c2 = prs ? 0xffe9eef4u : (hov ? 0xffe9eef5u : 0xffe3e8eeu);
        pc_arredondado(s, x, y, w, h, 6, c1, c2);
        pc_contorno_arred(s, x, y, w, h, 6, hov ? (d->c1 | 0xff000000u) : ui_cor_borda());
    }
    if (!prs) pc_arredondado(s, x + 1, y + 1, w - 2, h / 2, 5, pc_pre(0x40ffffffu), pc_pre(0x08ffffffu));
}

int ui_botao(Ui *ui, int x, int y, int w, int h, const char *txt, const Icone *ic)
{
    int id = ui_id(ui);
    int r = logica_botao(ui, id, x, y, w, h);
    desenha_botao(ui, id, x, y, w, h, 0, 0);
    int tw = txt ? pc_largura(&fonte_ui, txt) : 0;
    int iw = ic ? ic->w + (txt ? 6 : 0) : 0;
    int x0 = x + (w - tw - iw) / 2;
    if (ic) pc_icone(ui->s, ic, x0, y + (h - ic->h) / 2, 255);
    if (txt) pc_texto(ui->s, &fonte_ui, x0 + iw, y + h / 2 + 5, txt, ui_cor_texto());
    return r;
}

int ui_botao_forte(Ui *ui, int x, int y, int w, int h, const char *txt)
{
    int id = ui_id(ui);
    int r = logica_botao(ui, id, x, y, w, h);
    desenha_botao(ui, id, x, y, w, h, 1, 0);
    int tw = pc_largura(&fonte_ui, txt);
    pc_texto(ui->s, &fonte_ui, x + (w - tw) / 2, y + h / 2 + 5, txt, 0xffffffffu);
    return r;
}

int ui_botao_icone(Ui *ui, int x, int y, int w, int h, const Icone *ic, int ligado)
{
    int id = ui_id(ui);
    int r = logica_botao(ui, id, x, y, w, h);
    int hov = ui->quente == id && !ui->bloqueado;
    if (ligado) desenha_botao(ui, id, x, y, w, h, 0, 1);
    else if (hov) desenha_botao(ui, id, x, y, w, h, 0, 0);
    if (ic) pc_icone(ui->s, ic, x + (w - ic->w) / 2, y + (h - ic->h) / 2, 255);
    return r;
}

int ui_caixa(Ui *ui, int x, int y, const char *txt, int *valor)
{
    int id = ui_id(ui);
    int w = 22 + (txt ? pc_largura(&fonte_ui, txt) : 0);
    int r = logica_botao(ui, id, x, y, w, 18);
    if (r) *valor = !*valor;
    const Destaque *d = dest();
    if (*valor) {
        pc_arredondado(ui->s, x, y + 1, 16, 16, 3, d->c1, d->c2);
        for (int k = 0; k < 3; k++) {
            pc_circulo(ui->s, x + 4 + k + 0.5f, y + 9 + k + 0.5f, 1.0f, 0xffffffffu);
        }
        for (int k = 0; k < 6; k++) pc_circulo(ui->s, x + 7 + k + 0.5f, y + 11 - k + 0.5f, 1.0f, 0xffffffffu);
    } else {
        pc_arredondado(ui->s, x, y + 1, 16, 16, 3, 0xffffffffu, 0xffe9edf2u);
        pc_contorno_arred(ui->s, x, y + 1, 16, 16, 3, ui->quente == id ? d->c2 : ui_cor_borda());
    }
    if (txt) pc_texto(ui->s, &fonte_ui, x + 22, y + 14, txt, ui_cor_texto());
    return r;
}

int ui_radio(Ui *ui, int x, int y, const char *txt, int *valor, int este)
{
    int id = ui_id(ui);
    int w = 22 + (txt ? pc_largura(&fonte_ui, txt) : 0);
    int r = logica_botao(ui, id, x, y, w, 18);
    if (r) *valor = este;
    const Destaque *d = dest();
    pc_circulo(ui->s, x + 8, y + 9, 8, ui->quente == id ? d->c2 : ui_cor_borda());
    pc_circulo(ui->s, x + 8, y + 9, 7, 0xffffffffu);
    if (*valor == este) pc_circulo(ui->s, x + 8, y + 9, 4.5f, d->c2);
    if (txt) pc_texto(ui->s, &fonte_ui, x + 22, y + 14, txt, ui_cor_texto());
    return r;
}

int ui_chave(Ui *ui, int x, int y, const char *txt, int *valor)
{
    int id = ui_id(ui);
    int w = 54 + (txt ? pc_largura(&fonte_ui, txt) : 0);
    int r = logica_botao(ui, id, x, y, w, 22);
    if (r) *valor = !*valor;
    const Destaque *d = dest();
    if (*valor) pc_arredondado(ui->s, x, y, 42, 22, 11, d->c1, d->c2);
    else pc_arredondado(ui->s, x, y, 42, 22, 11, 0xffc7ced8u, 0xffb4bcc8u);
    pc_circulo(ui->s, *valor ? x + 31 : x + 11, y + 11, 8, 0xffffffffu);
    if (txt) pc_texto(ui->s, &fonte_ui, x + 54, y + 16, txt, ui_cor_texto());
    return r;
}

int ui_abas(Ui *ui, int x, int y, int w, const char *const *rot, int n, int *sel)
{
    int r = 0, cx = x;
    pc_linha_h(ui->s, x, y + 29, w, ui_cor_borda());
    for (int i = 0; i < n; i++) {
        int id = ui_id(ui);
        int tw = pc_largura(&fonte_ui, rot[i]) + 28;
        if (logica_botao(ui, id, cx, y, tw, 30) && *sel != i) { *sel = i; r = 1; }
        if (*sel == i) {
            pc_arredondado(ui->s, cx, y, tw, 34, 6, 0xffffffffu, ui_cor_fundo());
            pc_contorno_arred(ui->s, cx, y, tw, 34, 6, ui_cor_borda());
            pc_retangulo(ui->s, cx + 1, y + 29, tw - 2, 5, ui_cor_fundo());
            pc_retangulo(ui->s, cx + 6, y + 1, tw - 12, 2, dest()->c2);
        } else if (ui->quente == id) {
            pc_arredondado(ui->s, cx + 2, y + 3, tw - 4, 26, 5, pc_pre(0x60ffffffu), pc_pre(0x20ffffffu));
        }
        pc_texto(ui->s, *sel == i ? &fonte_ui_negrito : &fonte_ui, cx + 14, y + 20, rot[i], ui_cor_texto());
        cx += tw + 2;
    }
    return r;
}

int ui_deslizador(Ui *ui, int x, int y, int w, int *valor, int min, int max)
{
    int id = ui_id(ui);
    int r = 0;
    if (!ui->bloqueado) {
        if (ui_dentro(ui, x - 6, y - 4, w + 12, 22)) ui->quente = id;
        if (ui->apertou == 1 && ui->quente == id) ui->ativo = id;
        if (ui->ativo == id && ui->segurando) {
            int v = min + (ui->mx - x) * (max - min) / (w > 1 ? w : 1);
            if (v < min) v = min;
            if (v > max) v = max;
            if (v != *valor) { *valor = v; r = 1; }
        }
        if (ui->soltou && ui->ativo == id) ui->ativo = 0;
    }
    int p = max > min ? (*valor - min) * w / (max - min) : 0;
    pc_arredondado(ui->s, x, y + 6, w, 6, 3, 0xffd5dbe3u, 0xffc7ced8u);
    pc_arredondado(ui->s, x, y + 6, p, 6, 3, dest()->c1, dest()->c2);
    pc_circulo(ui->s, x + p, y + 9, 8.5f, pc_pre(0x30000000u));
    pc_circulo(ui->s, x + p, y + 8.5f, 8, 0xffffffffu);
    pc_circulo(ui->s, x + p, y + 8.5f, 3, dest()->c2);
    return r;
}

/* ------------------------------------------------------------ texto */
int ui_utf8(int cp, char out[5])
{
    if (cp < 0x80) { out[0] = (char)cp; out[1] = 0; return 1; }
    if (cp < 0x800) { out[0] = (char)(0xc0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3f)); out[2] = 0; return 2; }
    out[0] = (char)(0xe0 | (cp >> 12)); out[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
    out[2] = (char)(0x80 | (cp & 0x3f)); out[3] = 0;
    return 3;
}

static int volta_um(const char *b, int i) { if (i <= 0) return 0; i--; while (i > 0 && ((unsigned char)b[i] & 0xc0) == 0x80) i--; return i; }
static int avanca_um(const char *b, int i) { if (!b[i]) return i; i++; while (((unsigned char)b[i] & 0xc0) == 0x80) i++; return i; }

static int largura_n(const char *b, int n)
{
    char tmp[1024];
    if (n > 1023) n = 1023;
    memcpy(tmp, b, n); tmp[n] = 0;
    return pc_largura(&fonte_ui, tmp);
}

/* Teclas de edição comuns a campo e editor. Devolve 1 se o texto mudou. */
static int edita(Ui *ui, char *buf, int max, int *cur, int multilinha)
{
    int n = (int)strlen(buf), mudou = 0;
    if (*cur > n) *cur = n;
    if (ui->substitui) {
        /* texto selecionado: apagar ou digitar troca tudo; setas desmarcam */
        ui->substitui = 0;
        if (ui->ks == UI_TECLA_BS || ui->ks == UI_TECLA_DEL) { buf[0] = 0; *cur = 0; return 1; }
        if (ui->ch >= 0x20 && !(ui->mods & 4)) { buf[0] = 0; *cur = 0; n = 0; }
    }
    if (ui->ks == UI_TECLA_ESQ) *cur = volta_um(buf, *cur);
    else if (ui->ks == UI_TECLA_DIR) *cur = avanca_um(buf, *cur);
    else if (ui->ks == UI_TECLA_INICIO && !multilinha) *cur = 0;
    else if (ui->ks == UI_TECLA_FIM && !multilinha) *cur = n;
    else if (ui->ks == UI_TECLA_BS && *cur > 0) {
        int p = volta_um(buf, *cur);
        memmove(buf + p, buf + *cur, n - *cur + 1);
        *cur = p; mudou = 1;
    } else if (ui->ks == UI_TECLA_DEL && *cur < n) {
        int p = avanca_um(buf, *cur);
        memmove(buf + *cur, buf + p, n - p + 1);
        mudou = 1;
    } else if (ui_atalho(ui, 4, 'v')) {
        const char *c = clip_pega_texto();
        if (c) {
            int k = (int)strlen(c);
            if (!multilinha) { const char *nl = strchr(c, '\n'); if (nl) k = (int)(nl - c); }
            if (n + k < max) { memmove(buf + *cur + k, buf + *cur, n - *cur + 1); memcpy(buf + *cur, c, k); *cur += k; mudou = 1; }
        }
    } else if (ui_atalho(ui, 4, 'c') && !multilinha) {
        clip_texto(buf);
    } else if ((ui->ch >= 0x20 && !(ui->mods & 4)) || (multilinha && ui->ks == UI_TECLA_ENTER)) {
        char u[5];
        int k = ui->ks == UI_TECLA_ENTER ? (u[0] = '\n', u[1] = 0, 1) : ui_utf8(ui->ch, u);
        if (n + k < max) {
            memmove(buf + *cur + k, buf + *cur, n - *cur + 1);
            memcpy(buf + *cur, u, k);
            *cur += k; mudou = 1;
        }
    }
    return mudou;
}

int ui_campo(Ui *ui, int x, int y, int w, char *buf, int max)
{
    int id = ui_id(ui), h = 28, r = 0;
    Sup *s = ui->s;
    if (ui->foco_pedido) {
        ui->foco = id; ui->foco_pedido = 0; ui->cursor = (int)strlen(buf);
        ui->substitui = buf[0] != 0;
    }
    if (!ui->bloqueado) {
        if (ui_dentro(ui, x, y, w, h)) ui->quente = id;
        if (ui->apertou == 1 && ui_dentro(ui, x, y, w, h)) {
            ui->foco = id;
            ui->substitui = 0;
            /* cursor no ponto clicado */
            int n = (int)strlen(buf), c = 0;
            while (c < n && largura_n(buf, avanca_um(buf, c)) < ui->mx - x - 8) c = avanca_um(buf, c);
            ui->cursor = c;
        }
        if (ui->foco == id && ui->ks) {
            if (ui->ks == UI_TECLA_ENTER) r = 1;
            else if (edita(ui, buf, max, &ui->cursor, 0)) r = 2;
        }
    }
    int foco = ui->foco == id;
    if (foco) ui->foco_texto = 1;
    pc_arredondado(s, x, y, w, h, 5, 0xffffffffu, 0xfffafbfcu);
    pc_contorno_arred(s, x, y, w, h, 5, foco ? dest()->c2 : ui_cor_borda());
    pc_recorte(s, x + 4, y, w - 8, h);
    int cw = largura_n(buf, ui->cursor);
    int desl = cw > w - 20 ? cw - (w - 20) : 0;
    if (foco && ui->substitui && buf[0]) {
        int tw = pc_largura(&fonte_ui, buf);
        pc_arredondado(s, x + 6 - desl, y + 5, tw + 4, 18, 3, dest()->c1, dest()->c2);
        pc_texto(s, &fonte_ui, x + 8 - desl, y + 19, buf, 0xffffffffu);
    } else
    pc_texto(s, &fonte_ui, x + 8 - desl, y + 19, buf, ui_cor_texto());
    if (foco) pc_retangulo(s, x + 8 - desl + cw, y + 6, 1, 16, dest()->c2);
    pc_sem_recorte(s);
    return r;
}

/* Editor de várias linhas: quebra em '\n' (sem quebra automática). */
static int calc_linhas(const char *buf, int **ini_out)
{
    int n = (int)strlen(buf), nl = 1;
    for (int i = 0; i < n; i++) if (buf[i] == '\n') nl++;
    int *ini = malloc(sizeof(int) * (nl + 1));
    if (!ini) return 0;
    int k = 0; ini[k++] = 0;
    for (int i = 0; i < n; i++) if (buf[i] == '\n') ini[k++] = i + 1;
    ini[nl] = n + 1;
    *ini_out = ini;
    return nl;
}

static int linha_do(const int *ini, int nl, int pos)
{
    int lc = 0;
    for (int i = 0; i < nl; i++) if (pos >= ini[i]) lc = i;
    return lc;
}

int ui_texto(Ui *ui, int x, int y, int w, int h, char *buf, int max, int *rol)
{
    int id = ui_id(ui), r = 0;
    Sup *s = ui->s;
    int alt = 17, vis = (h - 8) / alt;
    int *ini = NULL;
    int nl = calc_linhas(buf, &ini);
    if (!nl) return 0;
    int n = (int)strlen(buf);
    if (ui->foco_pedido) { ui->foco = id; ui->foco_pedido = 0; }
    int foco = ui->foco == id;
    if (ui->cursor > n) ui->cursor = n;
    int lc = linha_do(ini, nl, ui->cursor);
    if (!ui->bloqueado) {
        if (ui_dentro(ui, x, y, w - 14, h)) ui->quente = id;
        if (ui->apertou == 1 && ui_dentro(ui, x, y, w - 14, h)) {
            ui->foco = id; foco = 1;
            int l = *rol + (ui->my - y - 4) / alt;
            if (l >= nl) l = nl - 1;
            if (l < 0) l = 0;
            int c = ini[l], fim = ini[l + 1] - 1;
            while (c < fim && largura_n(buf + ini[l], avanca_um(buf, c) - ini[l]) < ui->mx - x - 8) c = avanca_um(buf, c);
            ui->cursor = c; lc = l;
        }
        if (ui_dentro(ui, x, y, w, h) && ui->roda) *rol += ui->roda * 3;
        if (foco && ui->ks) {
            if (ui->ks == UI_TECLA_CIMA || ui->ks == UI_TECLA_BAIXO || ui->ks == UI_TECLA_PGUP || ui->ks == UI_TECLA_PGDN) {
                int pas = (ui->ks == UI_TECLA_CIMA || ui->ks == UI_TECLA_BAIXO) ? 1 : vis;
                int l = lc + ((ui->ks == UI_TECLA_CIMA || ui->ks == UI_TECLA_PGUP) ? -pas : pas);
                if (l < 0) l = 0;
                if (l >= nl) l = nl - 1;
                int col = largura_n(buf + ini[lc], ui->cursor - ini[lc]);
                int c = ini[l], fim = ini[l + 1] - 1;
                while (c < fim && largura_n(buf + ini[l], avanca_um(buf, c) - ini[l]) <= col) c = avanca_um(buf, c);
                ui->cursor = c;
            } else if (ui->ks == UI_TECLA_INICIO) ui->cursor = ini[lc];
            else if (ui->ks == UI_TECLA_FIM) ui->cursor = ini[lc + 1] - 1;
            else if (ui_atalho(ui, 4, 'c')) clip_texto(buf);
            else if (edita(ui, buf, max, &ui->cursor, 1)) {
                r = 2;
                free(ini);
                nl = calc_linhas(buf, &ini);
                if (!nl) return r;
            }
            lc = linha_do(ini, nl, ui->cursor);
            if (lc < *rol) *rol = lc;
            if (lc >= *rol + vis) *rol = lc - vis + 1;
        }
    }
    if (foco) ui->foco_texto = 1;
    if (*rol > nl - 1) *rol = nl - 1;
    if (*rol < 0) *rol = 0;
    pc_retangulo(s, x, y, w, h, 0xffffffffu);
    pc_contorno_arred(s, x, y, w, h, 3, foco ? dest()->c2 : ui_cor_borda());
    pc_recorte(s, x + 1, y + 1, w - 16, h - 2);
    char linha[1024];
    for (int l = *rol, yy = y + 4; l < nl && yy < y + h; l++, yy += alt) {
        int len = ini[l + 1] - 1 - ini[l];
        if (len > 1023) len = 1023;
        if (len < 0) len = 0;
        memcpy(linha, buf + ini[l], len); linha[len] = 0;
        pc_texto(s, &fonte_ui, x + 8, yy + 13, linha, ui_cor_texto());
        if (foco && l == lc)
            pc_retangulo(s, x + 8 + largura_n(buf + ini[l], ui->cursor - ini[l]), yy + 1, 1, 15, dest()->c2);
    }
    pc_sem_recorte(s);
    int pos = *rol;
    if (ui_rolagem(ui, x + w - 14, y + 1, h - 2, nl, vis, &pos)) *rol = pos;
    free(ini);
    return r;
}

/* ------------------------------------------------------------ rolagem e listas */
int ui_rolagem(Ui *ui, int x, int y, int h, int total, int visivel, int *pos)
{
    int id = ui_id(ui), r = 0;
    Sup *s = ui->s;
    int maxp = total - visivel;
    if (maxp < 0) maxp = 0;
    if (*pos > maxp) *pos = maxp;
    if (*pos < 0) *pos = 0;
    pc_retangulo(s, x, y, 13, h, 0xffeef1f5u);
    if (total <= visivel || h < 20) return 0;
    int th = h * visivel / total;
    if (th < 24) th = 24;
    int ty = y + (h - th) * *pos / (maxp ? maxp : 1);
    if (!ui->bloqueado) {
        if (ui_dentro(ui, x, y, 13, h)) ui->quente = id;
        if (ui->apertou == 1 && ui_dentro(ui, x, y, 13, h)) {
            if (ui->my >= ty && ui->my < ty + th) { ui->ativo = id; ui->arrasto_y = ui->my - ty; }
            else { *pos += (ui->my < ty ? -visivel : visivel); r = 1; }
        }
        if (ui->ativo == id && ui->segurando) {
            int np = (ui->my - ui->arrasto_y - y) * maxp / ((h - th) ? (h - th) : 1);
            if (np < 0) np = 0;
            if (np > maxp) np = maxp;
            if (np != *pos) { *pos = np; r = 1; }
        }
        if (ui->soltou && ui->ativo == id) ui->ativo = 0;
    }
    if (*pos > maxp) *pos = maxp;
    if (*pos < 0) *pos = 0;
    ty = y + (h - th) * *pos / (maxp ? maxp : 1);
    uint32_t c = ui->ativo == id ? dest()->c2 : (ui->quente == id ? 0xffa9b3c1u : 0xffc3cad5u);
    pc_arredondado(s, x + 2, ty, 9, th, 4, c, c);
    return r;
}

int ui_lista(Ui *ui, int x, int y, int w, int h, int n, int alt, int *sel, int *rol, UiItem item, void *dados)
{
    int base = ui->prox_id;
    ui->prox_id += n + 1;
    int vis = h / alt, ativado = -1;
    Sup *s = ui->s;
    ui_lista_menu = -1;
    pc_retangulo(s, x, y, w, h, 0xffffffffu);
    pc_contorno_arred(s, x, y, w, h, 3, ui_cor_borda());
    if (!ui->bloqueado) {
        int dentro = ui_dentro(ui, x, y, w - 14, h);
        int i = dentro ? *rol + (ui->my - y) / alt : -1;
        if (i >= n) i = -1;
        if (i >= 0) ui->quente = base + 1 + i;
        if (dentro && ui->roda) *rol += ui->roda * 3;
        if (ui->apertou && dentro) {
            ui->foco = base;
            if (i >= 0) { *sel = i; ui->ativo = base + 1 + i; ui->arrasto_x = ui->mx; ui->arrasto_y = ui->my; }
            else *sel = -1;
            if (ui->apertou == 3) ui_lista_menu = i;
            if (ui->duplo && i >= 0) ativado = i;
        }
        /* arrastar um item para fora da lista */
        if (ui->segurando && ui->ativo > base && ui->ativo <= base + n &&
            (abs(ui->mx - ui->arrasto_x) + abs(ui->my - ui->arrasto_y) > 12) && !ui_dentro(ui, x, y, w, h)) {
            ui_lista_arrasto = ui->ativo - base - 1;
            ui->ativo = 0;
        }
        if (ui->soltou) { if (ui->ativo > base && ui->ativo <= base + n) ui->ativo = 0; }
        if (ui->foco == base && ui->ks) {
            if (ui->ks == UI_TECLA_BAIXO && *sel < n - 1) (*sel)++;
            else if (ui->ks == UI_TECLA_CIMA && *sel > 0) (*sel)--;
            else if (ui->ks == UI_TECLA_PGDN) { *sel += vis; if (*sel >= n) *sel = n - 1; }
            else if (ui->ks == UI_TECLA_PGUP) { *sel -= vis; if (*sel < 0) *sel = 0; }
            else if (ui->ks == UI_TECLA_INICIO) *sel = 0;
            else if (ui->ks == UI_TECLA_FIM) *sel = n - 1;
            else if (ui->ks == UI_TECLA_ENTER && *sel >= 0) ativado = *sel;
            if (*sel >= 0 && *sel < *rol) *rol = *sel;
            if (*sel >= *rol + vis) *rol = *sel - vis + 1;
        }
    }
    if (*rol > n - vis) *rol = n - vis;
    if (*rol < 0) *rol = 0;
    pc_recorte(s, x + 1, y + 1, w - 16, h - 2);
    for (int i = *rol; i < n && (i - *rol) * alt < h; i++) {
        int iy = y + (i - *rol) * alt;
        int eh_sel = i == *sel;
        if (eh_sel) {
            pc_arredondado(s, x + 2, iy + 1, w - 18, alt - 2, 4, dest()->c1, dest()->c2);
        } else if (ui->quente == base + 1 + i) {
            pc_arredondado(s, x + 2, iy + 1, w - 18, alt - 2, 4, pc_pre(0x30000000u | (dest()->c1 & 0xffffff)),
                           pc_pre(0x18000000u | (dest()->c1 & 0xffffff)));
        }
        item(ui, i, x + 2, iy, w - 18, alt, eh_sel, dados);
    }
    pc_sem_recorte(s);
    int pos = *rol;
    if (ui_rolagem(ui, x + w - 14, y + 1, h - 2, n, vis, &pos)) *rol = pos;
    return ativado;
}

/* ------------------------------------------------------------ cores */
static const uint32_t paleta[24] = {
    0xff000000, 0xff404040, 0xff808080, 0xffc0c0c0, 0xffffffff, 0xff7a3b10,
    0xffe02020, 0xffff7a1c, 0xffffd23c, 0xff8fd44a, 0xff2fae5a, 0xff1f8f8f,
    0xff3cc8f0, 0xff2b74d6, 0xff1d3f96, 0xff7a52e0, 0xffc04ad0, 0xffff6fb0,
    0xfff0c8a0, 0xffffe8b0, 0xffd8f0c8, 0xffc8e8f8, 0xffd8d0f8, 0xfff8d0e0,
};

int ui_cores(Ui *ui, int x, int y, uint32_t *cor)
{
    int r = 0;
    for (int i = 0; i < 24; i++) {
        int cx = x + (i % 6) * 26, cy = y + (i / 6) * 26;
        int id = ui_id(ui);
        if (logica_botao(ui, id, cx, cy, 22, 22)) { *cor = paleta[i]; r = 1; }
        pc_arredondado(ui->s, cx, cy, 22, 22, 4, paleta[i], paleta[i]);
        pc_contorno_arred(ui->s, cx, cy, 22, 22, 4, *cor == paleta[i] ? dest()->escuro : 0xff9aa3b0u);
    }
    int c[3] = { (int)((*cor >> 16) & 0xff), (int)((*cor >> 8) & 0xff), (int)(*cor & 0xff) };
    static const char *nomes[3] = { "R", "G", "B" };
    for (int k = 0; k < 3; k++) {
        int yy = y + 112 + k * 26;
        pc_texto(ui->s, &fonte_ui_negrito, x, yy + 14, nomes[k], ui_cor_texto());
        if (ui_deslizador(ui, x + 22, yy, 110, &c[k], 0, 255)) r = 1;
    }
    if (r == 1) *cor = 0xff000000u | ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | (uint32_t)c[2];
    pc_arredondado(ui->s, x, y + 194, 156, 22, 4, *cor | 0xff000000u, *cor | 0xff000000u);
    pc_contorno_arred(ui->s, x, y + 194, 156, 22, 4, 0xff9aa3b0u);
    return r;
}

int ui_atalho(Ui *ui, int mods, uint32_t ks)
{
    if (!ui->ks) return 0;
    uint32_t k = ui->ks;
    if (k >= 'A' && k <= 'Z') k += 32;
    return k == ks && (ui->mods & (4 | 8)) == mods;
}

void ui_menu(Ui *ui, const void *itens, int n)
{
    Cliente *c = interno_cliente(ui->in);
    if (!c) return;
    ui->ativo = 0;
    ui->segurando = 0;
    popup_abre(c->x + BORDA + ui->mx, c->y + ALT_TITULO + ui->my, (const ItemPopup *)itens, n);
}

/* ------------------------------------------------------------ área de transferência */
static int clip_t;
static char *clip_txt;
static int clip_corta;
static Sup *clip_img;

int clip_tipo(void) { return clip_t; }

static void clip_limpa(void)
{
    free(clip_txt); clip_txt = NULL;
    sup_libera(clip_img); clip_img = NULL;
    clip_t = CLIP_VAZIO;
}

void clip_texto(const char *txt)
{
    clip_limpa();
    clip_txt = strdup(txt ? txt : "");
    clip_t = CLIP_TEXTO;
}

const char *clip_pega_texto(void)
{
    return clip_t == CLIP_TEXTO || clip_t == CLIP_ARQUIVOS ? clip_txt : NULL;
}

void clip_arquivos(const char *lista, int cortar)
{
    clip_limpa();
    clip_txt = strdup(lista);
    clip_corta = cortar;
    clip_t = CLIP_ARQUIVOS;
}

const char *clip_pega_arquivos(int *cortar)
{
    if (clip_t != CLIP_ARQUIVOS) return NULL;
    if (cortar) *cortar = clip_corta;
    return clip_txt;
}

void clip_imagem(const Sup *img)
{
    clip_limpa();
    clip_img = sup_nova(img->w, img->h);
    if (!clip_img) return;
    memcpy(clip_img->px, img->px, (size_t)img->w * img->h * 4);
    clip_t = CLIP_IMAGEM;
}

const Sup *clip_pega_imagem(void) { return clip_t == CLIP_IMAGEM ? clip_img : NULL; }

/* ------------------------------------------------------------ arrastar e soltar */
static struct { int ativo, tipo; char *dados; Interno *origem; } dnd;

void dnd_comeca(Interno *origem, int tipo, const char *dados)
{
    free(dnd.dados);
    dnd.dados = strdup(dados);
    dnd.tipo = tipo;
    dnd.origem = origem;
    dnd.ativo = 1;
    xp_agarra_ponteiro(&T.x, origem->tela.win, XM_BOTAO_SOLTO | XM_MOVIMENTO);
}

int dnd_ativo(void) { return dnd.ativo; }

static void dnd_solta(void)
{
    dnd.ativo = 0;
    xp_solta_ponteiro(&T.x);
    int rx, ry; XId filho = 0;
    if (xp_ponteiro_filho(&T.x, &rx, &ry, &filho) < 0) return;
    Cliente *c = wm_por_janela(filho);
    if (!c || !c->interno || !c->interno->soltar) {
        notif_envia("Soltar aqui não faz nada", "Arraste para uma janela de app do Toca (Notas, Imagens, Hex, Archive…).",
                    &ic_info_32);
        return;
    }
    if (c->interno == dnd.origem) return;
    int x = rx - c->x - BORDA, y = ry - c->y - ALT_TITULO;
    wm_foca(c);
    c->interno->soltar(c->interno, dnd.tipo, dnd.dados, x, y);
    interno_redesenha(c->interno);
}

/* ------------------------------------------------------------ diálogos */
enum { DLG_MSG, DLG_CONFIRMA, DLG_TEXTO, DLG_ARQUIVO };
typedef struct Dialogo {
    int tipo, salvar;
    char titulo[96], texto[400], sim[32];
    char campo[256];
    char dir[256], filtro[64];
    UiResposta cb;
    Entrada *ent; int n_ent, sel, rol;
    int foco_feito;
} Dialogo;

int dlg_aberto(Interno *in) { return in && in->dlg != NULL; }

static unsigned dlg_geracao;   /* muda a cada diálogo aberto ou fechado */

static Dialogo *dlg_novo(Interno *in, int tipo, const char *titulo, const char *texto)
{
    dlg_geracao++;
    if (in->dlg) { free(in->dlg->ent); free(in->dlg); }
    Dialogo *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->tipo = tipo;
    snprintf(d->titulo, sizeof d->titulo, "%s", titulo ? titulo : "");
    snprintf(d->texto, sizeof d->texto, "%s", texto ? texto : "");
    snprintf(d->sim, sizeof d->sim, "OK");
    d->sel = -1;
    in->dlg = d;
    if (in->ui) { in->ui->foco = 0; in->ui->ativo = 0; }
    return d;
}

void dlg_mensagem(Interno *in, const char *titulo, const char *texto) { dlg_novo(in, DLG_MSG, titulo, texto); }

void dlg_confirma(Interno *in, const char *titulo, const char *texto, const char *sim, UiResposta cb)
{
    Dialogo *d = dlg_novo(in, DLG_CONFIRMA, titulo, texto);
    if (!d) return;
    d->cb = cb;
    if (sim) snprintf(d->sim, sizeof d->sim, "%s", sim);
}

void dlg_texto(Interno *in, const char *titulo, const char *rotulo, const char *inicial, UiResposta cb)
{
    Dialogo *d = dlg_novo(in, DLG_TEXTO, titulo, rotulo);
    if (!d) return;
    d->cb = cb;
    snprintf(d->campo, sizeof d->campo, "%s", inicial ? inicial : "");
    snprintf(d->sim, sizeof d->sim, "OK");
}

static int filtro_ok(const Dialogo *d, const Entrada *e)
{
    if (e->dir || !d->filtro[0]) return 1;
    const char *x = fs_ext(e->nome);
    if (!*x) return 0;
    char f[64]; snprintf(f, sizeof f, "%s", d->filtro);
    for (char *t = strtok(f, ","); t; t = strtok(NULL, ",")) if (!strcasecmp(t, x)) return 1;
    return 0;
}

static void dlg_le_dir(Dialogo *d)
{
    free(d->ent); d->ent = NULL; d->n_ent = 0;
    Entrada *e = NULL;
    int n = fs_lista(d->dir, &e);
    if (n < 0) return;
    int k = 0;
    for (int i = 0; i < n; i++) if (filtro_ok(d, &e[i])) e[k++] = e[i];
    d->ent = e; d->n_ent = k; d->sel = -1; d->rol = 0;
}

void dlg_arquivo(Interno *in, int salvar, const char *dir, const char *nome, const char *filtro, UiResposta cb)
{
    Dialogo *d = dlg_novo(in, DLG_ARQUIVO, salvar ? "Salvar como" : "Abrir arquivo", NULL);
    if (!d) return;
    d->salvar = salvar;
    d->cb = cb;
    snprintf(d->dir, sizeof d->dir, "%s", dir && *dir ? dir : (salvar ? "/tmp" : "/"));
    snprintf(d->campo, sizeof d->campo, "%s", nome ? nome : "");
    snprintf(d->filtro, sizeof d->filtro, "%s", filtro ? filtro : "");
    snprintf(d->sim, sizeof d->sim, "%s", salvar ? "Salvar" : "Abrir");
    dlg_le_dir(d);
}

static void dlg_item(Ui *ui, int i, int x, int y, int w, int h, int sel, void *dados)
{
    Dialogo *d = dados;
    const Entrada *e = &d->ent[i];
    pc_icone(ui->s, e->dir ? &ic_pasta_16 : &ic_janela_16, x + 6, y + (h - 16) / 2, 255);
    pc_texto_corte(ui->s, &fonte_ui, x + 28, y + h / 2 + 5, e->nome, sel ? 0xffffffffu : ui_cor_texto(), w - 120);
    if (!e->dir) {
        char t[32]; fs_tamanho_humano(e->tam, t);
        pc_texto(ui->s, &fonte_pequena, x + w - 80, y + h / 2 + 4, t, sel ? 0xffffffffu : ui_cor_suave());
    }
}

static void dlg_fecha(Interno *in, int ok, const char *texto)
{
    Dialogo *d = in->dlg;
    UiResposta cb = d->cb;
    char copia[512];
    snprintf(copia, sizeof copia, "%s", texto ? texto : "");
    in->dlg = NULL;
    dlg_geracao++;
    free(d->ent);
    free(d);
    if (cb) cb(in, ok, copia);
}

static void dlg_quadro(Interno *in, Ui *ui)
{
    Dialogo *d = in->dlg;
    Sup *s = ui->s;
    /* escurece o app por baixo */
    pc_retangulo(s, 0, 0, s->w, s->h, pc_pre(0x60101828u));
    int w = d->tipo == DLG_ARQUIVO ? (s->w - 40 < 520 ? s->w - 40 : 520) : 400;
    int h = d->tipo == DLG_ARQUIVO ? (s->h - 40 < 380 ? s->h - 40 : 380) : (d->tipo == DLG_TEXTO ? 170 : 150);
    if (w < 260) w = 260;
    int x = (s->w - w) / 2, y = (s->h - h) / 2;
    if (y < 4) y = 4;
    pc_sombra(s, x, y, w, h, 12, 3, 90);
    pc_arredondado(s, x, y, w, h, 8, 0xfffdfefeu, 0xffeef2f6u);
    pc_contorno_arred(s, x, y, w, h, 8, 0xff9aa6b6u);
    pc_arredondado(s, x + 1, y + 1, w - 2, 34, 7, dest()->c1, dest()->c2);
    pc_retangulo(s, x + 1, y + 28, w - 2, 7, dest()->c2);
    pc_texto(s, &fonte_ui_negrito, x + 14, y + 23, d->titulo, 0xffffffffu);
    int by = y + h - 42;
    int ok = 0, cancela = ui->ks == UI_TECLA_ESC;
    if (d->tipo == DLG_MSG || d->tipo == DLG_CONFIRMA) {
        /* texto quebrado em linhas pelo '\n' e pela largura */
        char tmp[400]; snprintf(tmp, sizeof tmp, "%s", d->texto);
        int ty = y + 60;
        for (char *l = strtok(tmp, "\n"); l && ty < by - 4; l = strtok(NULL, "\n")) {
            pc_texto_corte(s, &fonte_ui, x + 18, ty, l, ui_cor_texto(), w - 36);
            ty += 20;
        }
        if (d->tipo == DLG_CONFIRMA) {
            if (ui_botao(ui, x + w - 230, by, 100, 30, "Cancelar", NULL)) cancela = 1;
            if (ui_botao_forte(ui, x + w - 120, by, 104, 30, d->sim)) ok = 1;
        } else if (ui_botao_forte(ui, x + w - 120, by, 104, 30, "OK")) ok = 1;
        if (ui->ks == UI_TECLA_ENTER) ok = 1;
        if (ok) { dlg_fecha(in, 1, NULL); return; }
        if (cancela) { dlg_fecha(in, 0, NULL); return; }
        return;
    }
    if (d->tipo == DLG_TEXTO) {
        pc_texto(s, &fonte_ui, x + 18, y + 60, d->texto, ui_cor_texto());
        if (!d->foco_feito) { ui->foco_pedido = 1; d->foco_feito = 1; }
        if (ui_campo(ui, x + 18, y + 72, w - 36, d->campo, sizeof d->campo) == 1) ok = 1;
        if (ui_botao(ui, x + w - 230, by, 100, 30, "Cancelar", NULL)) cancela = 1;
        if (ui_botao_forte(ui, x + w - 120, by, 104, 30, d->sim)) ok = 1;
        if (ok) { char c[256]; snprintf(c, sizeof c, "%s", d->campo); dlg_fecha(in, 1, c); return; }
        if (cancela) { dlg_fecha(in, 0, NULL); return; }
        return;
    }
    /* abrir / salvar */
    pc_texto(s, &fonte_pequena, x + 18, y + 54, "Pasta:", ui_cor_suave());
    if (ui_botao(ui, x + w - 52, y + 42, 34, 26, NULL, &ic_pasta_16) || (ui->ks == UI_TECLA_BS && !d->campo[0])) {
        fs_pai(d->dir); dlg_le_dir(d);
    }
    pc_texto_corte(s, &fonte_ui_negrito, x + 62, y + 60, d->dir, ui_cor_texto(), w - 130);
    int lh = h - 42 - 80 - (d->salvar ? 34 : 0);
    int at = ui_lista(ui, x + 18, y + 74, w - 36, lh, d->n_ent, 26, &d->sel, &d->rol, dlg_item, d);
    if (d->sel >= 0 && d->sel < d->n_ent && !d->ent[d->sel].dir && ui->apertou)
        snprintf(d->campo, sizeof d->campo, "%s", d->ent[d->sel].nome);
    if (at >= 0) {
        if (d->ent[at].dir) {
            char nd[256]; fs_junta(nd, sizeof nd, d->dir, d->ent[at].nome);
            snprintf(d->dir, sizeof d->dir, "%s", nd);
            dlg_le_dir(d);
            return;
        }
        ok = 1;
    }
    if (d->salvar) {
        pc_texto(s, &fonte_pequena, x + 18, by - 14, "Nome:", ui_cor_suave());
        if (!d->foco_feito) { ui->foco_pedido = 1; d->foco_feito = 1; }
        if (ui_campo(ui, x + 60, by - 32, w - 78, d->campo, sizeof d->campo) == 1) ok = 1;
        if (!fs_gravavel(d->dir))
            pc_texto(s, &fonte_pequena, x + 18, by + 22, "Só o /tmp aceita gravação no TipOS.", 0xffc43a2eu);
    }
    if (ui_botao(ui, x + w - 230, by, 100, 30, "Cancelar", NULL)) cancela = 1;
    if (ui_botao_forte(ui, x + w - 120, by, 104, 30, d->sim)) ok = 1;
    if (ok && d->campo[0]) {
        char p[512]; fs_junta(p, sizeof p, d->dir, d->campo);
        dlg_fecha(in, 1, p);
        return;
    }
    if (cancela) dlg_fecha(in, 0, NULL);
}

/* ------------------------------------------------------------ quadro e eventos */
static void envia_diferenca(Interno *in)
{
    Sup *s = in->tela.s;
    size_t n = (size_t)s->w * s->h;
    if (!in->anterior) {
        in->anterior = malloc(n * 4);
        tela_suja_tudo(&in->tela);
    } else {
        int x0 = s->w, y0 = s->h, x1 = -1, y1 = -1;
        for (int y = 0; y < s->h; y++) {
            const uint32_t *a = s->px + (size_t)y * s->w, *b = in->anterior + (size_t)y * s->w;
            if (!memcmp(a, b, (size_t)s->w * 4)) continue;
            if (y < y0) y0 = y;
            y1 = y;
            for (int x = 0; x < s->w; x++) if (a[x] != b[x]) { if (x < x0) x0 = x; break; }
            for (int x = s->w - 1; x >= 0; x--) if (a[x] != b[x]) { if (x > x1) x1 = x; break; }
        }
        if (y1 >= 0) tela_suja(&in->tela, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    }
    if (in->anterior) memcpy(in->anterior, s->px, n * 4);
    tela_envia(&in->tela);
}

void ui_executa(Interno *in)
{
    if (!in->quadro) return;
    if (!in->ui) { in->ui = calloc(1, sizeof(Ui)); if (!in->ui) return; in->ui->in = in; }
    Ui *ui = in->ui;
    Sup *s = in->tela.s;
    ui->s = s;
    ui->prox_id = 1;
    ui->quente = 0;
    ui->foco_texto = 0;
    pc_sem_recorte(s);
    if (in->dlg) {
        int ks = ui->ks, ch = ui->ch, ap = ui->apertou, so = ui->soltou, du = ui->duplo, ro = ui->roda;
        ui->bloqueado = 1;
        ui->ks = 0; ui->ch = 0; ui->apertou = 0; ui->soltou = 0; ui->duplo = 0; ui->roda = 0;
        in->quadro(in, ui);
        ui->bloqueado = 0;
        ui->ks = ks; ui->ch = ch; ui->apertou = ap; ui->soltou = so; ui->duplo = du; ui->roda = ro;
        ui->prox_id = 100000;
        pc_sem_recorte(s);
        unsigned g = dlg_geracao;
        dlg_quadro(in, ui);
        if (dlg_geracao != g) { /* fechou (e talvez abriu outro): redesenha o app limpo */
            ui->ks = 0; ui->ch = 0; ui->apertou = 0; ui->soltou = 0; ui->duplo = 0; ui->roda = 0;
            ui->prox_id = 1; ui->quente = 0;
            pc_sem_recorte(s);
            in->quadro(in, ui);
            if (in->dlg) { ui->prox_id = 100000; dlg_quadro(in, ui); }
        }
    } else {
        ui->bloqueado = 0;
        in->quadro(in, ui);
        if (in->dlg) { /* o app abriu um diálogo neste quadro */
            ui->ks = 0; ui->ch = 0; ui->apertou = 0; ui->soltou = 0; ui->duplo = 0; ui->roda = 0;
            ui->prox_id = 100000;
            pc_sem_recorte(s);
            dlg_quadro(in, ui);
        }
    }
    pc_sem_recorte(s);
    ui->apertou = ui->soltou = ui->duplo = ui->roda = 0;
    ui->ks = 0; ui->ch = 0;
    envia_diferenca(in);
}

int ui_evento(Interno *in, XEvento *e)
{
    if (!in->quadro) return 0;
    if (!in->ui) { in->ui = calloc(1, sizeof(Ui)); if (!in->ui) return 1; in->ui->in = in; }
    Ui *ui = in->ui;
    switch (e->tipo) {
    case XE_EXPOSE:
        tela_expose(&in->tela, e->x, e->y, e->w, e->h);
        return 1;
    case XE_MOVIMENTO:
        ui->mx = e->x; ui->my = e->y;
        break;
    case XE_SAI:
        if (ui->segurando) return 1;
        ui->mx = -1000; ui->my = -1000;
        break;
    case XE_BOTAO:
        ui->mx = e->x; ui->my = e->y;
        if (e->det == 4 || e->det == 5) { ui->roda = e->det == 4 ? -1 : 1; break; }
        if (e->det != 1 && e->det != 3) return 1;
        ui->apertou = e->det;
        if (e->det == 1) {
            ui->segurando = 1;
            long t = (long)e->tempo;
            ui->duplo = (t - in->ultimo_clique < 450 && abs(e->x - in->uc_x) < 6 && abs(e->y - in->uc_y) < 6);
            in->ultimo_clique = ui->duplo ? 0 : t;
            in->uc_x = e->x; in->uc_y = e->y;
        }
        break;
    case XE_BOTAO_SOLTO:
        ui->mx = e->x; ui->my = e->y;
        if (e->det != 1 && e->det != 3) return 1;
        ui->soltou = e->det;
        if (e->det == 1) ui->segurando = 0;
        if (dnd.ativo && dnd.origem == in) { ui->ativo = 0; ui_executa(in); dnd_solta(); return 1; }
        break;
    case XE_TECLA: {
        int shift = e->estado & 1;
        uint32_t ks = xp_keysym(&T.x, e->det, shift);
        if (!ks) return 1;
        if (ks >= 0xffe1 && ks <= 0xffee) return 1; /* só modificador */
        ui->ks = ks;
        ui->mods = e->estado & (1 | 4 | 8);
        ui->ch = (ks >= 0x20 && ks < 0x7f) || (ks >= 0xa0 && ks <= 0xff) ? (int)ks : 0;
        if (ui->ch && (ui->mods & (4 | 8))) ui->ch = 0;
        break;
    }
    default:
        return 1;
    }
    ui_executa(in);
    return 1;
}
