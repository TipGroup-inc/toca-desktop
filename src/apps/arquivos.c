/* arquivos.c — Toca Arquivos: gerenciador de arquivos (inspirado no Dolphin).
 *
 * Navega por todo o initramfs (somente leitura) e pelo /tmp, o único
 * lugar gravável do TipOS. Copiar/recortar/colar, renomear, criar,
 * excluir (com confirmação), propriedades, lista ou ícones, menu de
 * contexto e arrastar arquivos para outros apps do Toca.
 */
#include "../toca.h"
#include "../fs.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define HIST 24

typedef struct {
    char dir[256];
    char hist[HIST][256];
    int nh, ih;                 /* histórico (voltar/avançar) */
    Entrada *ent;
    int n, sel, rol;
    int icones;                 /* 0 = lista, 1 = ícones */
    char endereco[256];
    int lugar;
} Arq;

static Interno *A_in;           /* só uma janela do Arquivos por vez */
static Arq *A;

static const struct { const char *nome, *dir; const Icone *ic; } lugares[] = {
    { "Raiz", "/", &ic_computador_16 },
    { "Pasta pessoal", "/home/user", &ic_pasta_16 },
    { "Temporários (gravável)", "/tmp", &ic_arquivos_16 },
    { "Programas", "/bin", &ic_terminal_16 },
    { "Configuração", "/etc", &ic_config_16 },
    { "Dados", "/share", &ic_pasta_16 },
    { "Dispositivos", "/dev", &ic_dispositivos_16 },
};
#define N_LUGARES ((int)(sizeof lugares / sizeof *lugares))

static void erro(const char *acao, int r)
{
    char m[300];
    snprintf(m, sizeof m, "%s\n%s", acao, fs_erro(r));
    dlg_mensagem(A_in, "Não deu certo", m);
}

static void recarrega(void)
{
    free(A->ent);
    A->ent = NULL;
    int n = fs_lista(A->dir, &A->ent);
    A->n = n < 0 ? 0 : n;
    if (A->sel >= A->n) A->sel = A->n - 1;
    snprintf(A->endereco, sizeof A->endereco, "%s", A->dir);
    char t[300];
    snprintf(t, sizeof t, "%s — Arquivos", A->dir);
    interno_titulo(A_in, t);
    if (n < 0) erro("Não consegui abrir a pasta.", n);
}

static void navega(const char *dir, int registra)
{
    LOG("arquivos: abriu %s\n", dir);
    if (!fs_eh_dir(dir)) { erro(dir, -20); return; }
    snprintf(A->dir, sizeof A->dir, "%s", dir);
    if (registra) {
        if (A->ih < A->nh - 1) A->nh = A->ih + 1;
        if (A->nh == HIST) { memmove(A->hist[0], A->hist[1], sizeof A->hist[0] * (HIST - 1)); A->nh--; }
        snprintf(A->hist[A->nh], sizeof A->hist[0], "%s", dir);
        A->ih = A->nh++;
    }
    A->sel = -1; A->rol = 0;
    recarrega();
}

static void caminho_sel(char *out, int max)
{
    out[0] = 0;
    if (A->sel >= 0 && A->sel < A->n) fs_junta(out, max, A->dir, A->ent[A->sel].nome);
}

static void abre_item(int i)
{
    char p[512];
    fs_junta(p, sizeof p, A->dir, A->ent[i].nome);
    if (A->ent[i].dir) navega(p, 1);
    else if (assoc_abre(p) < 0) erro("Nenhum app abre esse arquivo.", -22);
}

/* ------------------------------------------------------------ ações */
static void acao_copiar(int cortar)
{
    char p[512];
    caminho_sel(p, sizeof p);
    if (!p[0]) return;
    if (cortar && !fs_gravavel(p)) { erro("Não dá para recortar daqui.", -30); return; }
    clip_arquivos(p, cortar);
    char m[200]; snprintf(m, sizeof m, "%s: %s", cortar ? "Recortado" : "Copiado", fs_nome(p));
    LOG("arquivos: %s\n", m);
}

static void acao_colar(void)
{
    int cortar = 0;
    const char *lista = clip_pega_arquivos(&cortar);
    if (!lista) { dlg_mensagem(A_in, "Colar", "A área de transferência não tem arquivos."); return; }
    if (!fs_gravavel(A->dir)) { erro("Não dá para colar aqui.", -30); return; }
    char copia[2048]; snprintf(copia, sizeof copia, "%s", lista);
    for (char *p = strtok(copia, "\n"); p; p = strtok(NULL, "\n")) {
        char destino[512];
        fs_nome_livre(destino, sizeof destino, A->dir, fs_nome(p));
        int r = cortar ? fs_move(p, destino) : fs_copia(p, destino);
        if (r < 0) { erro(fs_nome(p), r); break; }
        LOG("arquivos: %s %s -> %s\n", cortar ? "moveu" : "copiou", p, destino);
    }
    if (cortar) clip_texto("");
    recarrega();
}

static void resp_renomear(Interno *in, int ok, const char *nome)
{
    (void)in;
    if (!ok || !nome[0]) return;
    char de[512], para[512];
    caminho_sel(de, sizeof de);
    fs_junta(para, sizeof para, A->dir, nome);
    int r = fs_move(de, para);
    if (r < 0) erro("Não consegui renomear.", r);
    else LOG("arquivos: renomeou %s -> %s\n", de, para);
    recarrega();
}

static void acao_renomear(void)
{
    char p[512]; caminho_sel(p, sizeof p);
    if (!p[0]) return;
    if (!fs_gravavel(p)) { erro("Não dá para renomear.", -30); return; }
    dlg_texto(A_in, "Renomear", "Novo nome:", fs_nome(p), resp_renomear);
}

static void resp_excluir(Interno *in, int ok, const char *t)
{
    (void)in; (void)t;
    if (!ok) return;
    char p[512]; caminho_sel(p, sizeof p);
    int r = fs_apaga(p);
    if (r < 0) erro("Não consegui excluir.", r);
    else LOG("arquivos: excluiu %s\n", p);
    recarrega();
}

static void acao_excluir(void)
{
    char p[512]; caminho_sel(p, sizeof p);
    if (!p[0]) return;
    if (!fs_gravavel(p)) { erro("Não dá para excluir.", -30); return; }
    char m[400];
    snprintf(m, sizeof m, "Excluir \"%s\"%s?\nIsso não pode ser desfeito.", fs_nome(p),
             fs_eh_dir(p) ? " e tudo o que tem dentro" : "");
    dlg_confirma(A_in, "Excluir", m, "Excluir", resp_excluir);
}

static void resp_nova_pasta(Interno *in, int ok, const char *nome)
{
    (void)in;
    if (!ok || !nome[0]) return;
    char p[512]; fs_junta(p, sizeof p, A->dir, nome);
    int r = fs_mkdir(p);
    if (r < 0) erro("Não consegui criar a pasta.", r);
    else LOG("arquivos: criou a pasta %s\n", p);
    recarrega();
}

static void resp_novo_arquivo(Interno *in, int ok, const char *nome)
{
    (void)in;
    if (!ok || !nome[0]) return;
    char p[512]; fs_junta(p, sizeof p, A->dir, nome);
    if (fs_existe(p)) { erro(nome, -17); return; }
    int r = fs_grava(p, "", 0);
    if (r < 0) erro("Não consegui criar o arquivo.", r);
    else LOG("arquivos: criou o arquivo %s\n", p);
    recarrega();
}

static void acao_nova_pasta(void)
{
    if (!fs_gravavel(A->dir)) { erro("Não dá para criar pastas aqui.", -30); return; }
    dlg_texto(A_in, "Nova pasta", "Nome da pasta:", "Nova pasta", resp_nova_pasta);
}

static void acao_novo_arquivo(void)
{
    if (!fs_gravavel(A->dir)) { erro("Não dá para criar arquivos aqui.", -30); return; }
    dlg_texto(A_in, "Novo arquivo", "Nome do arquivo:", "novo.txt", resp_novo_arquivo);
}

static void acao_propriedades(void)
{
    char p[512]; caminho_sel(p, sizeof p);
    if (!p[0]) snprintf(p, sizeof p, "%s", A->dir);
    struct stat st;
    char m[400], tam[32] = "-";
    if (stat(p, &st) != 0) { erro(p, -2); return; }
    int dir = S_ISDIR(st.st_mode);
    int itens = 0;
    if (dir) { Entrada *e; itens = fs_lista(p, &e); if (itens > 0) free(e); }
    else fs_tamanho_humano((long)st.st_size, tam);
    const App *a = assoc_app(p);
    snprintf(m, sizeof m,
             "Nome: %s\nLocal: %s\nTipo: %s\n%s%s\nPermissões: %03o\nGravável: %s\nAbre com: %s",
             fs_nome(p), p, dir ? "pasta" : (fs_ext(p)[0] ? fs_ext(p) : "arquivo"),
             dir ? "Itens: " : "Tamanho: ", dir ? (snprintf(tam, sizeof tam, "%d", itens < 0 ? 0 : itens), tam) : tam,
             (int)(st.st_mode & 0777), fs_gravavel(p) ? "sim (/tmp, some no próximo boot)" : "não (initramfs)",
             a ? a->nome : "-");
    dlg_mensagem(A_in, "Propriedades", m);
}

static void acao_voltar(void) { if (A->ih > 0) { A->ih--; navega(A->hist[A->ih], 0); } }
static void acao_avancar(void) { if (A->ih < A->nh - 1) { A->ih++; navega(A->hist[A->ih], 0); } }
static void acao_subir(void) { char d[256]; snprintf(d, sizeof d, "%s", A->dir); fs_pai(d); navega(d, 1); }

static void ctx(int a)
{
    switch (a) {
    case 1: if (A->sel >= 0) abre_item(A->sel); break;
    case 2: acao_copiar(0); break;
    case 3: acao_copiar(1); break;
    case 4: acao_colar(); break;
    case 5: acao_renomear(); break;
    case 6: acao_excluir(); break;
    case 7: acao_propriedades(); break;
    case 8: acao_nova_pasta(); break;
    case 9: acao_novo_arquivo(); break;
    case 10: recarrega(); break;
    case 11: { char p[512]; caminho_sel(p, sizeof p); app_executa_linha(p); break; }
    case 12: { char p[512]; caminho_sel(p, sizeof p); app_por_id("hex")->abre_arquivo(p); break; }
    case 13: { char p[512]; caminho_sel(p, sizeof p); app_por_id("notas")->abre_arquivo(p); break; }
    case 14: { char p[512]; caminho_sel(p, sizeof p); app_por_id("archive")->abre_arquivo(p); break; }
    }
    if (A_in) interno_redesenha(A_in);
}

/* ------------------------------------------------------------ desenho */
static const Icone *icone_de(const Entrada *e, int grande)
{
    if (e->dir) return grande ? &ic_pasta_48 : &ic_pasta_16;
    char p[512]; fs_junta(p, sizeof p, A->dir, e->nome);
    const App *a = assoc_app(p);
    if (!strcmp(A->dir, "/bin")) return grande ? &ic_terminal_48 : &ic_terminal_16;
    if (a) return grande ? a->ic48 : a->ic16;
    return grande ? &ic_janela_48 : &ic_janela_16;
}

static void item_lista(Ui *ui, int i, int x, int y, int w, int h, int sel, void *d)
{
    (void)d;
    const Entrada *e = &A->ent[i];
    uint32_t c = sel ? 0xffffffffu : ui_cor_texto(), cs = sel ? pc_pre(0xd8ffffffu) : ui_cor_suave();
    pc_icone(ui->s, icone_de(e, 0), x + 6, y + (h - 16) / 2, 255);
    pc_texto_corte(ui->s, &fonte_ui, x + 30, y + h / 2 + 5, e->nome, c, w - 260);
    char t[32];
    if (e->dir) snprintf(t, sizeof t, "pasta");
    else fs_tamanho_humano(e->tam, t);
    pc_texto(ui->s, &fonte_pequena, x + w - 220, y + h / 2 + 4, t, cs);
    const char *x2 = e->dir ? "" : fs_ext(e->nome);
    pc_texto(ui->s, &fonte_pequena, x + w - 110, y + h / 2 + 4, *x2 ? x2 : (e->dir ? "" : "-"), cs);
}

static void grade(Ui *ui, int x, int y, int w, int h)
{
    int cw = 104, ch = 92, cols = (w - 14) / cw;
    if (cols < 1) cols = 1;
    int linhas = (A->n + cols - 1) / cols, vis = h / ch;
    Sup *s = ui->s;
    pc_retangulo(s, x, y, w, h, 0xffffffffu);
    pc_contorno_arred(s, x, y, w, h, 3, ui_cor_borda());
    if (!ui->bloqueado && ui_dentro(ui, x, y, w, h) && ui->roda) A->rol += ui->roda;
    if (A->rol > linhas - vis) A->rol = linhas - vis;
    if (A->rol < 0) A->rol = 0;
    ui_lista_menu = -1;
    int base = ui->prox_id;
    ui->prox_id += A->n + 1;
    pc_recorte(s, x + 1, y + 1, w - 16, h - 2);
    int clicou_vazio = ui->apertou && ui_dentro(ui, x, y, w - 14, h) && !ui->bloqueado;
    for (int i = A->rol * cols; i < A->n; i++) {
        int r = i / cols - A->rol, cidx = i % cols;
        if (r >= vis + 1) break;
        int cx = x + 6 + cidx * cw, cy = y + 6 + r * ch;
        int dentro = !ui->bloqueado && ui_dentro(ui, cx, cy, cw - 6, ch - 6);
        if (dentro) {
            ui->quente = base + 1 + i;
            if (ui->apertou) {
                A->sel = i; clicou_vazio = 0;
                ui->ativo = base + 1 + i; ui->arrasto_x = ui->mx; ui->arrasto_y = ui->my;
                if (ui->apertou == 3) ui_lista_menu = i;
                if (ui->duplo) { abre_item(i); return; }
            }
        }
        if (i == A->sel) pc_arredondado(s, cx, cy, cw - 6, ch - 6, 6, pc_pre(0xb0000000u | (destaques[T.cfg.destaque].c1 & 0xffffff)),
                                        destaques[T.cfg.destaque].c2);
        else if (dentro) pc_arredondado(s, cx, cy, cw - 6, ch - 6, 6, pc_pre(0x30000000u | (destaques[T.cfg.destaque].c1 & 0xffffff)),
                                        pc_pre(0x18000000u | (destaques[T.cfg.destaque].c1 & 0xffffff)));
        pc_icone(s, icone_de(&A->ent[i], 1), cx + (cw - 6 - 48) / 2, cy + 6, 255);
        int tw = pc_largura(&fonte_pequena, A->ent[i].nome);
        int tx = cx + ((cw - 6) - (tw < cw - 10 ? tw : cw - 10)) / 2;
        pc_texto_corte(s, &fonte_pequena, tx, cy + 72, A->ent[i].nome, i == A->sel ? 0xffffffffu : ui_cor_texto(), cw - 10);
    }
    pc_sem_recorte(s);
    if (clicou_vazio) { A->sel = -1; if (ui->apertou == 3) ui_lista_menu = -2; }
    if (ui->segurando && ui->ativo > base && ui->ativo <= base + A->n &&
        abs(ui->mx - ui->arrasto_x) + abs(ui->my - ui->arrasto_y) > 12 && !ui_dentro(ui, x, y, w, h)) {
        ui_lista_arrasto = ui->ativo - base - 1;
        ui->ativo = 0;
    }
    if (ui->soltou && ui->ativo > base && ui->ativo <= base + A->n) ui->ativo = 0;
    int pos = A->rol;
    if (ui_rolagem(ui, x + w - 14, y + 1, h - 2, linhas, vis, &pos)) A->rol = pos;
}

static void quadro(Interno *in, Ui *ui)
{
    (void)in;
    Sup *s = ui->s;
    int W = s->w, H = s->h;
    ui_fundo(ui);
    /* barra de ferramentas */
    pc_degrade(s, 0, 0, W, 40, 0xfffbfcfdu, 0xffe6ebf1u);
    pc_linha_h(s, 0, 40, W, 0xffd0d6de);
    int x = 6;
    if (ui_botao(ui, x, 5, 30, 30, "<", NULL)) acao_voltar();
    x += 32;
    if (ui_botao(ui, x, 5, 30, 30, ">", NULL)) acao_avancar();
    x += 32;
    if (ui_botao(ui, x, 5, 30, 30, "^", NULL)) acao_subir();
    x += 40;
    if (ui_botao(ui, x, 5, 96, 30, "Nova pasta", NULL)) acao_nova_pasta();
    x += 100;
    if (ui_botao(ui, x, 5, 92, 30, "Novo arquivo", NULL)) acao_novo_arquivo();
    x += 102;
    if (ui_botao(ui, x, 5, 62, 30, "Copiar", NULL)) acao_copiar(0);
    x += 64;
    if (ui_botao(ui, x, 5, 70, 30, "Recortar", NULL)) acao_copiar(1);
    x += 72;
    if (ui_botao(ui, x, 5, 58, 30, "Colar", NULL)) acao_colar();
    x += 66;
    if (ui_botao(ui, x, 5, 70, 30, "Excluir", NULL)) acao_excluir();
    if (ui_botao_icone(ui, W - 70, 5, 30, 30, &ic_janela_16, !A->icones)) A->icones = 0;
    if (ui_botao_icone(ui, W - 38, 5, 30, 30, &ic_areas_16, A->icones)) A->icones = 1;
    /* barra de endereço */
    pc_texto(s, &fonte_pequena, 8, 66, "Local:", ui_cor_suave());
    if (ui_campo(ui, 50, 47, W - 58, A->endereco, sizeof A->endereco) == 1) navega(A->endereco, 1);
    /* painel lateral */
    int top = 82, bot = H - 26;
    pc_degrade(s, 0, top, 176, bot - top, 0xffe9edf2u, 0xffdfe4eau);
    pc_linha_v(s, 176, top, bot - top, 0xffd0d6de);
    pc_texto(s, &fonte_pequena, 12, top + 18, "LOCAIS", ui_cor_suave());
    for (int i = 0; i < N_LUGARES; i++) {
        int ly = top + 26 + i * 30, id = ui_id(ui);
        int ativo = !strcmp(A->dir, lugares[i].dir);
        int dentro = !ui->bloqueado && ui_dentro(ui, 6, ly, 164, 28);
        if (dentro) ui->quente = id;
        if (dentro && ui->apertou == 1) navega(lugares[i].dir, 1);
        if (ativo) pc_arredondado(s, 6, ly, 164, 28, 6, destaques[T.cfg.destaque].c1, destaques[T.cfg.destaque].c2);
        else if (dentro) pc_arredondado(s, 6, ly, 164, 28, 6, pc_pre(0x60ffffffu), pc_pre(0x30ffffffu));
        pc_icone(s, lugares[i].ic, 14, ly + 6, 255);
        pc_texto_corte(s, &fonte_ui, 38, ly + 19, lugares[i].nome, ativo ? 0xffffffffu : ui_cor_texto(), 128);
    }
    /* conteúdo */
    int cx = 184, cw = W - 190, ch = bot - top - 6;
    ui_lista_arrasto = -1;
    if (!A->icones) {
        pc_texto(s, &fonte_pequena, cx + 32, top + 16, "Nome", ui_cor_suave());
        pc_texto(s, &fonte_pequena, cx + cw - 220, top + 16, "Tamanho", ui_cor_suave());
        pc_texto(s, &fonte_pequena, cx + cw - 110, top + 16, "Tipo", ui_cor_suave());
        int at = ui_lista(ui, cx, top + 22, cw, ch - 22, A->n, 26, &A->sel, &A->rol, item_lista, NULL);
        if (at >= 0) abre_item(at);
    } else {
        grade(ui, cx, top + 4, cw, ch - 4);
    }
    /* menu de contexto */
    if (ui_lista_menu != -1) {
        int sobre_item = ui_lista_menu >= 0;
        if (sobre_item) {
            char p[512]; caminho_sel(p, sizeof p);
            int g = fs_gravavel(p), d = A->ent[A->sel].dir, bin = !strcmp(A->dir, "/bin");
            static ItemPopup it[16];
            int n = 0;
            it[n++] = (ItemPopup){ "Abrir", &ic_executar_16, ctx, 1, 0 };
            if (bin) it[n++] = (ItemPopup){ "Executar", &ic_terminal_16, ctx, 11, 0 };
            if (!d) {
                it[n++] = (ItemPopup){ "Abrir no Notas", &ic_notas_16, ctx, 13, 0 };
                it[n++] = (ItemPopup){ "Abrir no Hex", &ic_hex_16, ctx, 12, 0 };
                it[n++] = (ItemPopup){ "Abrir no Archive", &ic_archive_16, ctx, 14, 0 };
            }
            it[n++] = (ItemPopup){ NULL, NULL, NULL, 0, 1 };
            it[n++] = (ItemPopup){ "Copiar", NULL, ctx, 2, 0 };
            if (g) {
                it[n++] = (ItemPopup){ "Recortar", NULL, ctx, 3, 0 };
                it[n++] = (ItemPopup){ "Renomear", NULL, ctx, 5, 0 };
                it[n++] = (ItemPopup){ "Excluir", &ic_sair_16, ctx, 6, 0 };
            }
            it[n++] = (ItemPopup){ NULL, NULL, NULL, 0, 1 };
            it[n++] = (ItemPopup){ "Propriedades", &ic_info_16, ctx, 7, 0 };
            ui_menu(ui, it, n);
        } else {
            static ItemPopup it[8];
            int n = 0;
            if (fs_gravavel(A->dir)) {
                it[n++] = (ItemPopup){ "Colar", NULL, ctx, 4, 0 };
                it[n++] = (ItemPopup){ "Nova pasta", &ic_pasta_16, ctx, 8, 0 };
                it[n++] = (ItemPopup){ "Novo arquivo", &ic_notas_16, ctx, 9, 0 };
                it[n++] = (ItemPopup){ NULL, NULL, NULL, 0, 1 };
            }
            it[n++] = (ItemPopup){ "Atualizar", &ic_reiniciar_16, ctx, 10, 0 };
            it[n++] = (ItemPopup){ "Propriedades da pasta", &ic_info_16, ctx, 7, 0 };
            ui_menu(ui, it, n);
        }
    }
    /* arrastar um arquivo para outro app */
    if (ui_lista_arrasto >= 0 && ui_lista_arrasto < A->n) {
        char p[512]; fs_junta(p, sizeof p, A->dir, A->ent[ui_lista_arrasto].nome);
        dnd_comeca(A_in, DND_ARQUIVOS, p);
    }
    /* atalhos */
    if (!ui->bloqueado && !ui->foco_texto) {
        if (ui_atalho(ui, 4, 'c')) acao_copiar(0);
        else if (ui_atalho(ui, 4, 'x')) acao_copiar(1);
        else if (ui_atalho(ui, 4, 'v')) acao_colar();
        else if (ui->ks == UI_TECLA_DEL) acao_excluir();
        else if (ui->ks == UI_TECLA_F2) acao_renomear();
        else if (ui->ks == UI_TECLA_F5) recarrega();
        else if (ui->ks == UI_TECLA_BS) acao_subir();
        else if (ui_atalho(ui, 8, 0xff51)) acao_voltar();
    }
    /* barra de status */
    pc_degrade(s, 0, bot, W, H - bot, 0xffeef1f5u, 0xffe3e8ee);
    pc_linha_h(s, 0, bot, W, 0xffd0d6de);
    char st[200];
    snprintf(st, sizeof st, "%d itens · %s", A->n,
             fs_gravavel(A->dir) ? "pasta gravável (o /tmp some no próximo boot; até 16 arquivos de 64 KB)"
                                 : "somente leitura (initramfs)");
    pc_texto_corte(s, &fonte_pequena, 10, bot + 17, st, ui_cor_suave(), W - 20);
}

static void fechando(Interno *in)
{
    (void)in;
    if (A) { free(A->ent); free(A); }
    A = NULL; A_in = NULL;
}

static void soltar(Interno *in, int tipo, const char *dados, int x, int y)
{
    (void)in; (void)x; (void)y;
    if (tipo != DND_ARQUIVOS) return;
    if (!fs_gravavel(A->dir)) { erro("Só dá para soltar arquivos no /tmp.", -30); return; }
    char destino[512];
    fs_nome_livre(destino, sizeof destino, A->dir, fs_nome(dados));
    int r = fs_copia(dados, destino);
    if (r < 0) erro("Não consegui copiar.", r);
    recarrega();
}

void arquivos_abre_em(const char *dir)
{
    const App *app = app_por_id("arquivos");
    if (A_in && interno_cliente(A_in)) {
        if (dir) navega(dir, 1);
        wm_restaura(interno_cliente(A_in));
        interno_redesenha(A_in);
        return;
    }
    Interno *in = interno_novo(app, 760, 480);
    if (!in) return;
    A = calloc(1, sizeof *A);
    if (!A) return;
    A_in = in;
    in->estado = A;
    in->quadro = quadro;
    in->fechando = fechando;
    in->soltar = soltar;
    A->sel = -1;
    navega(dir && fs_eh_dir(dir) ? dir : "/home/user", 1);
    interno_mostra(in);
}

void arquivos_abre(void) { arquivos_abre_em(NULL); }

void arquivos_abre_arquivo(const char *p)
{
    if (fs_eh_dir(p)) { arquivos_abre_em(p); return; }
    char d[512]; snprintf(d, sizeof d, "%s", p); fs_pai(d);
    arquivos_abre_em(d);
    for (int i = 0; i < A->n; i++) if (!strcmp(A->ent[i].nome, fs_nome(p))) A->sel = i;
    interno_redesenha(A_in);
}
