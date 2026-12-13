/* testes.c — testes automatizados do Toca que rodam no host.
 *
 * Cobrem as partes que não dependem do servidor X:
 *   - pincel: mistura de cores, cantos arredondados, texto e recorte;
 *   - xp: codificação de pedidos e decodificação de eventos do X11;
 *   - conf: leitura e gravação das preferências.
 * Os testes de integração (no TipOS real, via QEMU) estão em
 * tests/qemu_interacao.py.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "toca.h"
#include "zip.h"
#include "vetores_zip.h"

Toca T; /* conf.c usa o estado global */

static int total, falhas;
#define CONFERE(cond, ...) do { total++; if (!(cond)) { falhas++; printf("FALHA %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void testa_cores(void)
{
    CONFERE(pc_pre(0xff102030u) == 0xff102030u, "opaca não muda");
    CONFERE(pc_pre(0x00ffffffu) == 0, "transparente vira zero");
    uint32_t meio = pc_pre(0x80ffffffu);
    CONFERE((meio >> 24) == 0x80 && ((meio >> 16) & 0xff) == 0x80, "pré-multiplica: %08x", meio);
    CONFERE(pc_sobre(0xff000000u, 0xffffffffu) == 0xffffffffu, "opaca por cima cobre");
    CONFERE(pc_sobre(0xff123456u, 0) == 0xff123456u, "transparente por cima não muda");
    uint32_t c = pc_sobre(0xff000000u, pc_pre(0x80ffffffu));
    int r = (c >> 16) & 0xff;
    CONFERE(r >= 126 && r <= 130, "50%% branco sobre preto ~ 128 (deu %d)", r);
    CONFERE(pc_mistura(0xff000000u, 0xffffffffu, 255) == 0xffffffffu, "mistura t=255");
    CONFERE(pc_escala(0xffffffffu, 0) == 0, "escala 0");
}

static void testa_desenho(void)
{
    Sup *s = sup_nova(40, 30);
    CONFERE(s && s->px[0] == 0, "superfície nasce transparente");
    pc_retangulo(s, -10, -10, 15, 15, 0xffff0000u);
    CONFERE(s->px[0] == 0xffff0000u && s->px[5] == 0, "retângulo recortado na borda");
    sup_limpa(s, 0);
    pc_arredondado(s, 0, 0, 40, 30, 10, 0xff00ff00u, 0xff00ff00u);
    CONFERE(s->px[0] == 0, "canto arredondado fica vazio");
    CONFERE(s->px[15 * 40 + 20] == 0xff00ff00u, "miolo preenchido");
    uint32_t borda = s->px[2 * 40 + 3]; /* (3,2): metade dentro do arco de raio 10 */
    CONFERE((borda >> 24) > 0 && (borda >> 24) < 255, "antialias no canto (alfa %u)", borda >> 24);
    pc_recorte(s, 10, 10, 5, 5);
    sup_limpa(s, 0);
    pc_retangulo(s, 0, 0, 40, 30, 0xff0000ffu);
    int n = 0;
    for (int i = 0; i < 40 * 30; i++) if (s->px[i]) n++;
    CONFERE(n == 25, "recorte limita a 5x5 (pintou %d)", n);
    pc_sem_recorte(s);
    sup_libera(s);
}

static void testa_texto(void)
{
    int w1 = pc_largura(&fonte_ui, "Olá, user!");
    CONFERE(w1 > 40 && w1 < 120, "largura plausível (%d)", w1);
    CONFERE(pc_largura(&fonte_ui, "") == 0, "texto vazio tem largura 0");
    CONFERE(pc_largura(&fonte_ui, "ação") > pc_largura(&fonte_ui, "aca"), "acentos ocupam espaço");
    Sup *s = sup_nova(60, 20);
    int w = pc_texto_corte(s, &fonte_ui, 0, 14, "Central de Configurações", 0xffffffffu, 60);
    CONFERE(w <= 60, "texto cortado cabe no limite (%d)", w);
    int pintados = 0;
    for (int i = 0; i < 60 * 20; i++) if (s->px[i]) pintados++;
    CONFERE(pintados > 30, "texto pinta pixels (%d)", pintados);
    sup_libera(s);
}

static void testa_protocolo(void)
{
    uint8_t b[64];
    uint32_t vals[2] = { 0x00112233, 0x8000 };
    size_t n = xp_enc_cria_janela(b, 0x400001, 0x100, 10, 20, 300, 200, 24, 0, XA_FUNDO_PIXEL | XA_EVENTOS, vals);
    CONFERE(n == 40, "CreateWindow com 2 valores = 40 bytes (%zu)", n);
    CONFERE(b[0] == 1 && b[1] == 24, "opcode 1, profundidade 24");
    CONFERE(b[2] == 10 && b[3] == 0, "comprimento em palavras = 10");
    CONFERE(b[4] == 0x01 && b[6] == 0x40, "id da janela little-endian");
    CONFERE(b[16] == 44 && b[17] == 1, "largura 300");
    CONFERE(b[22] == 1, "classe InputOutput");
    CONFERE(b[28] == 0x02 && b[29] == 0x08, "máscara de valores");
    CONFERE(b[32] == 0x33 && b[36] == 0x00 && b[37] == 0x80, "valores na ordem dos bits");

    uint8_t ev[32] = { 0 };
    ev[0] = XE_BOTAO | 0x80; ev[1] = 3;
    ev[12] = 0x05; ev[14] = 0x40;          /* janela 0x400005 */
    ev[20] = 0x10; ev[21] = 0x01;          /* root-x 272 */
    ev[22] = 0xff; ev[23] = 0xff;          /* root-y -1 */
    ev[28] = 0x08;                         /* Alt */
    XEvento e;
    xp_decodifica_evento(ev, &e);
    CONFERE(e.tipo == XE_BOTAO, "bit de sintético é removido");
    CONFERE(e.det == 3 && e.janela == 0x400005, "botão e janela");
    CONFERE(e.rx == 272 && e.ry == -1, "coordenadas com sinal (%d,%d)", e.rx, e.ry);
    CONFERE(e.estado == 8, "estado dos modificadores");

    memset(ev, 0, 32);
    ev[0] = XE_PEDE_CONFIG; ev[1] = 1;
    ev[8] = 0x07; ev[10] = 0x40;
    ev[20] = 0x80; ev[21] = 0x02;          /* largura 640 */
    ev[26] = XC_W | XC_H;
    xp_decodifica_evento(ev, &e);
    CONFERE(e.janela == 0x400007 && e.w == 640 && e.mascara == (XC_W | XC_H), "ConfigureRequest");
}

static void testa_config(void)
{
    Config c;
    conf_padrao(&c);
    CONFERE(c.n_areas == 4 && c.transparencia == 1, "padrões");
    CONFERE(conf_linha(&c, "destaque = 2\n") == 1 && c.destaque == 2, "lê destaque");
    CONFERE(conf_linha(&c, "areas=9") == 1 && c.n_areas == MAX_AREAS, "limita áreas");
    CONFERE(conf_linha(&c, "# comentário") == 0, "ignora comentário");
    CONFERE(conf_linha(&c, "chave_inexistente = 1") == -1, "rejeita chave desconhecida");
    CONFERE(conf_linha(&c, "papel = -3") == 1 && c.papel == 0, "limita papel");
    char caminho[] = "/tmp/toca-teste-conf-XXXXXX";
    int fd = mkstemp(caminho);
    CONFERE(fd >= 0, "arquivo temporário");
    if (fd >= 0) {
        close(fd);
        c.segundos = 1; c.destaque = 3;
        CONFERE(conf_grava(&c, caminho) == 0, "grava");
        Config d;
        conf_padrao(&d);
        CONFERE(conf_le(&d, caminho) == 7, "lê as 7 chaves");
        CONFERE(d.segundos == 1 && d.destaque == 3, "ida e volta");
        unlink(caminho);
    }
}

static void testa_alocador(void)
{
    /* o alocador do Toca (src/aloca.c) substitui o da libc */
    void *a = malloc(100), *b = malloc(5000), *c = malloc(300 * 1024);
    CONFERE(a && b && c, "aloca pequeno, médio e grande");
    CONFERE(((uintptr_t)a & 15) == 0 && ((uintptr_t)c & 15) == 0, "alinhamento de 16");
    memset(a, 1, 100); memset(b, 2, 5000); memset(c, 3, 300 * 1024);
    free(a);
    void *d = malloc(64);
    CONFERE(d != NULL, "aloca depois de liberar");
    /* estresse: blocos vivos nunca se sobrepõem (o bug que derrubava o
       Toca com o alocador do Zig no OvsbK) */
    enum { N = 300 };
    unsigned char *v[N] = { 0 };
    size_t t[N] = { 0 };
    unsigned semente = 12345;
    int estragos = 0;
    for (int rodada = 0; rodada < 4000; rodada++) {
        semente = semente * 1103515245u + 12345u;
        int k = (int)((semente >> 8) % N);
        if (v[k]) {
            for (size_t i = 0; i < t[k]; i++) if (v[k][i] != (unsigned char)k) { estragos++; break; }
            free(v[k]); v[k] = NULL;
        } else {
            t[k] = ((semente >> 12) % 3 == 0) ? 1 + (semente >> 4) % 300000 : 1 + (semente >> 4) % 3000;
            v[k] = malloc(t[k]);
            if (v[k]) memset(v[k], k, t[k]);
        }
    }
    for (int k = 0; k < N; k++) if (v[k]) {
        for (size_t i = 0; i < t[k]; i++) if (v[k][i] != (unsigned char)k) { estragos++; break; }
        free(v[k]);
    }
    CONFERE(estragos == 0, "nenhum bloco vivo foi sobrescrito (%d estragos)", estragos);
    CONFERE(((unsigned char *)b)[4999] == 2, "vizinho intacto");
    b = realloc(b, 20000);
    CONFERE(b && ((unsigned char *)b)[4999] == 2, "realloc preserva o conteúdo");
    free(b); free(c); free(d);
    void *e = calloc(1000, 4);
    int zero = 1;
    for (int i = 0; i < 4000; i++) if (((unsigned char *)e)[i]) zero = 0;
    CONFERE(zero, "calloc zera");
    free(e);
}

/* ---- kit de interface (ui.c): simula quadros de apertar e soltar ---- */
static Ui uit;
static void quadro_ui(Sup *s) { uit.s = s; uit.prox_id = 1; uit.quente = 0; uit.foco_texto = 0; }
static void fim_quadro(void) { uit.apertou = uit.soltou = uit.duplo = uit.roda = 0; uit.ks = 0; uit.ch = 0; }

static void testa_ui(void)
{
    Sup *s = sup_nova(400, 300);
    int sel = 0;
    static const char *abas[] = { "Básica", "Científica", "Programador" };
    /* apertar no meio da 2ª aba ("Básica" vai de 10 a 75, "Científica" de 77 a 159) */
    uit.mx = 118; uit.my = 26; uit.apertou = 1; uit.segurando = 1;
    quadro_ui(s); int r = ui_abas(&uit, 10, 8, 380, abas, 3, &sel); fim_quadro();
    CONFERE(r == 0 && sel == 0, "aba não troca no apertar");
    uit.soltou = 1; uit.segurando = 0;
    quadro_ui(s); r = ui_abas(&uit, 10, 8, 380, abas, 3, &sel); fim_quadro();
    CONFERE(r == 1 && sel == 1, "aba troca ao soltar (sel=%d r=%d)", sel, r);
    /* botão: apertar dentro e soltar fora não conta */
    uit.mx = 50; uit.my = 50; uit.apertou = 1; uit.segurando = 1;
    quadro_ui(s); r = ui_botao(&uit, 40, 40, 80, 30, "OK", NULL); fim_quadro();
    uit.mx = 300; uit.soltou = 1; uit.segurando = 0;
    quadro_ui(s); r = ui_botao(&uit, 40, 40, 80, 30, "OK", NULL); fim_quadro();
    CONFERE(r == 0, "soltar fora do botão não clica");
    /* campo de texto: foco, digitação, backspace, Enter */
    char buf[32] = "abc";
    uit.mx = 60; uit.my = 110; uit.apertou = 1; uit.segurando = 1;
    quadro_ui(s); ui_campo(&uit, 20, 100, 200, buf, sizeof buf); fim_quadro();
    uit.soltou = 1; uit.segurando = 0;
    quadro_ui(s); ui_campo(&uit, 20, 100, 200, buf, sizeof buf); fim_quadro();
    uit.cursor = 3;
    const char *tec = "de";
    for (int i = 0; tec[i]; i++) {
        uit.ks = (uint32_t)tec[i]; uit.ch = tec[i];
        quadro_ui(s); ui_campo(&uit, 20, 100, 200, buf, sizeof buf); fim_quadro();
    }
    CONFERE(!strcmp(buf, "abcde"), "digitação no campo (%s)", buf);
    uit.ks = UI_TECLA_BS;
    quadro_ui(s); ui_campo(&uit, 20, 100, 200, buf, sizeof buf); fim_quadro();
    CONFERE(!strcmp(buf, "abcd"), "backspace (%s)", buf);
    uit.ks = UI_TECLA_ENTER;
    quadro_ui(s); r = ui_campo(&uit, 20, 100, 200, buf, sizeof buf); fim_quadro();
    CONFERE(r == 1, "Enter no campo devolve 1");
    /* campo com foco pedido e texto inicial: digitar substitui tudo */
    char nome[32] = "novo.txt";
    uit.foco_pedido = 1;
    quadro_ui(s); ui_campo(&uit, 20, 150, 200, nome, sizeof nome); fim_quadro();
    uit.ks = 'x'; uit.ch = 'x';
    quadro_ui(s); ui_campo(&uit, 20, 150, 200, nome, sizeof nome); fim_quadro();
    CONFERE(!strcmp(nome, "x"), "texto selecionado é substituído (%s)", nome);
    sup_libera(s);
}

static void testa_zip(void)
{
    uint8_t *g = NULL;
    long n = zip_gunzip(vet_gz, sizeof vet_gz, &g, 1 << 20);
    CONFERE(n == (long)sizeof vet_txt && !memcmp(g, vet_txt, sizeof vet_txt), "gunzip de dados do zlib (dinâmico) %ld", n);
    free(g);
    uint8_t buf[8192];
    n = zip_zlib_descompacta(vet_zlib, sizeof vet_zlib, buf, sizeof buf);
    CONFERE(n == (long)sizeof vet_txt && !memcmp(buf, vet_txt, sizeof vet_txt), "inflate zlib %ld", n);
    uint8_t *c = NULL;
    long k = zip_zlib_compacta(vet_txt, sizeof vet_txt, &c);
    CONFERE(k > 0 && k < (long)sizeof vet_txt, "deflate compacta (%ld de %zu)", k, sizeof vet_txt);
    n = zip_zlib_descompacta(c, (size_t)k, buf, sizeof buf);
    CONFERE(n == (long)sizeof vet_txt && !memcmp(buf, vet_txt, sizeof vet_txt), "ida e volta deflate/inflate");
    free(c);
    CONFERE(zip_crc32(0, (const uint8_t *)"123456789", 9) == 0xcbf43926u, "crc32 de referência");
}

int main(void)
{
    testa_cores();
    testa_desenho();
    testa_texto();
    testa_protocolo();
    testa_config();
    testa_alocador();
    testa_ui();
    testa_zip();
    printf("%d verificações, %d falha(s)\n", total, falhas);
    return falhas ? 1 : 0;
}
