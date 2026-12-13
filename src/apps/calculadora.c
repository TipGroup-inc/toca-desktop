/* calculadora.c — Toca Calculadora: básica, científica e programador.
 *
 * A conta é uma expressão (dá para digitar ou usar os botões), avaliada
 * por um analisador recursivo próprio:
 *   básica/científica: + - * / % ^ ( ) sin cos tan asin acos atan sqrt
 *                      log ln abs exp, constantes pi e e, ângulos em graus;
 *   programador:       inteiros de 64 bits, + - * / % & | ^ ~ << >> ( ),
 *                      números 0x.. 0b.. 0o.. ou na base escolhida.
 */
#include "../toca.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int modo;                   /* 0 básica, 1 científica, 2 programador */
    int base;                   /* programador: 16, 10, 8, 2 */
    char expr[256];
    char resultado[128];
    char erro[96];
    char hist[8][160];
    int nh;
} Calc;

static Interno *C_in;
static Calc *C;

/* ------------------------------------------------------------ avaliador */
typedef struct { const char *p; int erro; int prog; int base; } Analise;

static void espacos(Analise *a) { while (*a->p == ' ') a->p++; }

static double expr_d(Analise *a);
static long long expr_i(Analise *a);

static int casa(Analise *a, const char *s)
{
    espacos(a);
    size_t n = strlen(s);
    if (!strncmp(a->p, s, n)) { a->p += n; return 1; }
    return 0;
}

static double primario_d(Analise *a)
{
    espacos(a);
    if (casa(a, "(")) { double v = expr_d(a); if (!casa(a, ")")) a->erro = 1; return v; }
    if (casa(a, "-")) return -primario_d(a);
    if (casa(a, "+")) return primario_d(a);
    static const struct { const char *n; double (*f)(double); int grau; } fn[] = {
        { "asin", asin, 2 }, { "acos", acos, 2 }, { "atan", atan, 2 }, { "sin", sin, 1 }, { "cos", cos, 1 },
        { "tan", tan, 1 }, { "sqrt", sqrt, 0 }, { "log", log10, 0 }, { "ln", log, 0 }, { "abs", fabs, 0 },
        { "exp", exp, 0 },
    };
    for (unsigned i = 0; i < sizeof fn / sizeof *fn; i++) {
        if (casa(a, fn[i].n)) {
            double x = primario_d(a);
            if (fn[i].grau == 1) x = x * M_PI / 180.0;
            double r = fn[i].f(x);
            if (fn[i].grau == 2) r = r * 180.0 / M_PI;
            return r;
        }
    }
    if (casa(a, "pi") || casa(a, "π")) return M_PI;
    if (*a->p == 'e' && !isalpha((unsigned char)a->p[1])) { a->p++; return M_E; }
    char *fim;
    double v = strtod(a->p, &fim);
    if (fim == a->p) { a->erro = 1; return 0; }
    a->p = fim;
    return v;
}

static double potencia_d(Analise *a)
{
    double b = primario_d(a);
    if (casa(a, "^")) return pow(b, potencia_d(a)); /* associa à direita */
    return b;
}

static double termo_d(Analise *a)
{
    double v = potencia_d(a);
    for (;;) {
        if (casa(a, "*") || casa(a, "×")) v *= potencia_d(a);
        else if (casa(a, "/") || casa(a, "÷")) { double d = potencia_d(a); if (d == 0) a->erro = 2; else v /= d; }
        else if (casa(a, "%")) { double d = potencia_d(a); if (d == 0) a->erro = 2; else v = fmod(v, d); }
        else return v;
    }
}

static double expr_d(Analise *a)
{
    double v = termo_d(a);
    for (;;) {
        if (casa(a, "+")) v += termo_d(a);
        else if (casa(a, "-") || casa(a, "−")) v -= termo_d(a);
        else return v;
    }
}

static long long numero_i(Analise *a)
{
    espacos(a);
    int base = a->base;
    if (a->p[0] == '0' && (a->p[1] == 'x' || a->p[1] == 'X')) { base = 16; a->p += 2; }
    else if (a->p[0] == '0' && (a->p[1] == 'b' || a->p[1] == 'B')) { base = 2; a->p += 2; }
    else if (a->p[0] == '0' && (a->p[1] == 'o' || a->p[1] == 'O')) { base = 8; a->p += 2; }
    char *fim;
    unsigned long long v = strtoull(a->p, &fim, base);
    if (fim == a->p) { a->erro = 1; return 0; }
    a->p = fim;
    return (long long)v;
}

static long long primario_i(Analise *a)
{
    espacos(a);
    if (casa(a, "(")) { long long v = expr_i(a); if (!casa(a, ")")) a->erro = 1; return v; }
    if (casa(a, "-")) return -primario_i(a);
    if (casa(a, "~")) return ~primario_i(a);
    return numero_i(a);
}

static long long termo_i(Analise *a)
{
    long long v = primario_i(a);
    for (;;) {
        if (casa(a, "*")) v *= primario_i(a);
        else if (casa(a, "/")) { long long d = primario_i(a); if (!d) a->erro = 2; else v /= d; }
        else if (casa(a, "%")) { long long d = primario_i(a); if (!d) a->erro = 2; else v %= d; }
        else return v;
    }
}

static long long soma_i(Analise *a)
{
    long long v = termo_i(a);
    for (;;) {
        if (casa(a, "+")) v += termo_i(a);
        else if (casa(a, "-")) v -= termo_i(a);
        else return v;
    }
}

static long long desl_i(Analise *a)
{
    long long v = soma_i(a);
    for (;;) {
        if (casa(a, "<<")) v = (long long)((unsigned long long)v << (soma_i(a) & 63));
        else if (casa(a, ">>")) v = (long long)((unsigned long long)v >> (soma_i(a) & 63));
        else return v;
    }
}

static long long e_i(Analise *a) { long long v = desl_i(a); while (casa(a, "&")) v &= desl_i(a); return v; }
static long long xou_i(Analise *a) { long long v = e_i(a); while (casa(a, "^")) v ^= e_i(a); return v; }
static long long expr_i(Analise *a) { long long v = xou_i(a); while (casa(a, "|")) v |= xou_i(a); return v; }

static void binario(unsigned long long v, char *out)
{
    if (!v) { strcpy(out, "0"); return; }
    char t[80]; int n = 0;
    while (v && n < 64) { t[n++] = (char)('0' + (v & 1)); v >>= 1; }
    int k = 0;
    for (int i = n - 1; i >= 0; i--) { out[k++] = t[i]; if (i && i % 4 == 0) out[k++] = ' '; }
    out[k] = 0;
}

static long long valor_i;

static void calcula(int registra)
{
    C->erro[0] = 0;
    Analise a = { C->expr, 0, C->modo == 2, C->base };
    if (!C->expr[0]) { C->resultado[0] = 0; return; }
    if (C->modo == 2) {
        long long v = expr_i(&a);
        espacos(&a);
        if (*a.p) a.erro = 1;
        if (a.erro) { snprintf(C->erro, sizeof C->erro, a.erro == 2 ? "Divisão por zero" : "Expressão incompleta"); return; }
        valor_i = v;
        if (C->base == 16) snprintf(C->resultado, sizeof C->resultado, "%llX", (unsigned long long)v);
        else if (C->base == 8) snprintf(C->resultado, sizeof C->resultado, "%llo", (unsigned long long)v);
        else if (C->base == 2) binario((unsigned long long)v, C->resultado);
        else snprintf(C->resultado, sizeof C->resultado, "%lld", v);
    } else {
        double v = expr_d(&a);
        espacos(&a);
        if (*a.p) a.erro = 1;
        if (a.erro || isnan(v) || isinf(v)) {
            snprintf(C->erro, sizeof C->erro, a.erro == 2 ? "Divisão por zero" : a.erro ? "Expressão incompleta" : "Resultado indefinido");
            return;
        }
        snprintf(C->resultado, sizeof C->resultado, "%.12g", v);
        for (char *p = C->resultado; *p; p++) if (*p == '.') *p = ','; /* vírgula decimal */
    }
    if (registra && C->resultado[0]) {
        LOG("calculadora: %s = %s\n", C->expr, C->resultado);
        if (C->nh == 8) { memmove(C->hist[0], C->hist[1], sizeof C->hist[0] * 7); C->nh--; }
        snprintf(C->hist[C->nh++], sizeof C->hist[0], "%s = %s", C->expr, C->resultado);
        /* o resultado vira o começo da próxima conta */
        snprintf(C->expr, sizeof C->expr, "%s", C->resultado);
        for (char *p = C->expr; *p; p++) if (*p == ',') *p = '.';
        if (C->modo == 2 && C->base == 2) { char *w = C->expr; for (char *r = C->expr; *r; r++) if (*r != ' ') *w++ = *r; *w = 0; }
    }
}

static void poe(const char *t)
{
    size_t n = strlen(C->expr);
    if (n + strlen(t) < sizeof C->expr - 1) strcat(C->expr, t);
    if (C_in->ui) C_in->ui->cursor = (int)strlen(C->expr);
    calcula(0);
}

/* ------------------------------------------------------------ tela */
static int tecla(Ui *ui, int x, int y, int w, int h, const char *rot, int forte)
{
    return forte ? ui_botao_forte(ui, x, y, w, h, rot) : ui_botao(ui, x, y, w, h, rot, NULL);
}

static void quadro(Interno *in, Ui *ui)
{
    (void)in;
    Sup *s = ui->s;
    int W = s->w, H = s->h;
    ui_fundo(ui);
    static const char *abas[] = { "Básica", "Científica", "Programador" };
    if (ui_abas(ui, 10, 8, W - 20, abas, 3, &C->modo)) { C->expr[0] = 0; C->resultado[0] = 0; C->erro[0] = 0; }
    /* visor */
    pc_arredondado(s, 10, 48, W - 20, 78, 6, 0xffe6f2e4u, 0xffcfe3cbu);
    pc_contorno_arred(s, 10, 48, W - 20, 78, 6, 0xff8fae8au);
    int r = ui_campo(ui, 16, 54, W - 32, C->expr, sizeof C->expr);
    if (r == 1) calcula(1);
    else if (r == 2) calcula(0);
    const char *mostra = C->erro[0] ? C->erro : C->resultado;
    int rw = pc_largura(&fonte_titulo, mostra);
    pc_texto(s, &fonte_titulo, W - 20 - rw, 114, mostra, C->erro[0] ? 0xffb03020u : 0xff1d3a1au);
    int y0 = 136;
    if (C->modo == 2) {
        /* resultado nas quatro bases */
        static const char *bn[] = { "HEX", "DEC", "OCT", "BIN" };
        static int bases[] = { 16, 10, 8, 2 };
        for (int k = 0; k < 4; k++) {
            char v[100];
            unsigned long long u = (unsigned long long)valor_i;
            if (!C->resultado[0]) v[0] = 0;
            else if (k == 0) snprintf(v, sizeof v, "%llX", u);
            else if (k == 1) snprintf(v, sizeof v, "%lld", valor_i);
            else if (k == 2) snprintf(v, sizeof v, "%llo", u);
            else binario(u, v);
            int sel = C->base == bases[k];
            if (ui_radio(ui, 14, y0 + k * 22, bn[k], &C->base, bases[k]) && !sel) { C->expr[0] = 0; calcula(0); }
            pc_texto_corte(s, &fonte_ui, 80, y0 + 14 + k * 22, v, ui_cor_texto(), W - 94);
        }
        y0 += 94;
    }
    /* teclado */
    const char *g[6][6];
    int lin = 5, col = 4;
    if (C->modo == 0) {
        static const char *b[5][4] = { { "C", "(", ")", "/" }, { "7", "8", "9", "*" }, { "4", "5", "6", "-" },
                                      { "1", "2", "3", "+" }, { "0", ".", "<", "=" } };
        for (int i = 0; i < 5; i++) for (int j = 0; j < 4; j++) g[i][j] = b[i][j];
    } else if (C->modo == 1) {
        static const char *b[5][6] = { { "sin", "cos", "tan", "C", "(", ")" }, { "asin", "acos", "atan", "7", "8", "9" },
                                      { "sqrt", "^", "%", "4", "5", "6" }, { "log", "ln", "pi", "1", "2", "3" },
                                      { "e", "/", "*", "0", "-", "+" } };
        col = 6;
        for (int i = 0; i < 5; i++) for (int j = 0; j < 6; j++) g[i][j] = b[i][j];
    } else {
        static const char *b[6][6] = { { "A", "B", "C", "D", "E", "F" }, { "7", "8", "9", "&", "|", "^" },
                                      { "4", "5", "6", "<<", ">>", "~" }, { "1", "2", "3", "+", "-", "*" },
                                      { "0", "(", ")", "/", "%", "<" }, { "Limpar", "", "", "", "", "=" } };
        col = 6; lin = 6;
        for (int i = 0; i < 6; i++) for (int j = 0; j < 6; j++) g[i][j] = b[i][j];
    }
    int bw = (W - 20 - (col - 1) * 6) / col, bh = (H - y0 - 14 - (lin - 1) * 6) / lin;
    if (bh > 48) bh = 48;
    for (int i = 0; i < lin; i++)
        for (int j = 0; j < col; j++) {
            const char *t = g[i][j];
            if (!t[0]) continue;
            int x = 10 + j * (bw + 6), y = y0 + i * (bh + 6);
            int forte = !strcmp(t, "=");
            /* no programador, dígitos fora da base ficam desligados */
            if (C->modo == 2 && strlen(t) == 1 && isxdigit((unsigned char)t[0])) {
                int d = isdigit((unsigned char)t[0]) ? t[0] - '0' : t[0] - 'A' + 10;
                if (d >= C->base) { pc_arredondado(s, x, y, bw, bh, 6, 0xffe9ecf0u, 0xffe9ecf0u);
                    int tw = pc_largura(&fonte_ui, t); pc_texto(s, &fonte_ui, x + (bw - tw) / 2, y + bh / 2 + 5, t, 0xffb8c0cau); ui_id(ui); continue; }
            }
            if (tecla(ui, x, y, bw, bh, t, forte)) {
                if (!strcmp(t, "=")) calcula(1);
                else if (!strcmp(t, "C") && C->modo != 2) { C->expr[0] = 0; C->resultado[0] = 0; C->erro[0] = 0; }
                else if (!strcmp(t, "Limpar")) { C->expr[0] = 0; C->resultado[0] = 0; C->erro[0] = 0; }
                else if (!strcmp(t, "<")) { size_t n = strlen(C->expr); if (n) C->expr[n - 1] = 0; calcula(0); }
                else if (C->modo == 1 && isalpha((unsigned char)t[0]) && strcmp(t, "pi") && strcmp(t, "e")) {
                    char f[16]; snprintf(f, sizeof f, "%s(", t); poe(f);
                } else poe(t);
            }
        }
    if (!ui->bloqueado && ui->ks == UI_TECLA_ESC) { C->expr[0] = 0; C->resultado[0] = 0; C->erro[0] = 0; }
}

static void fechando(Interno *in) { (void)in; free(C); C = NULL; C_in = NULL; }

void calculadora_abre(void)
{
    if (C_in && interno_cliente(C_in)) { wm_restaura(interno_cliente(C_in)); return; }
    Interno *in = interno_novo(app_por_id("calculadora"), 400, 470);
    if (!in) return;
    C = calloc(1, sizeof *C);
    if (!C) return;
    C->base = 10;
    C_in = in;
    in->estado = C;
    in->quadro = quadro;
    in->fechando = fechando;
    interno_mostra(in);
}
