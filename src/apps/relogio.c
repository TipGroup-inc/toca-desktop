/* relogio.c — Toca Relógio: relógio, cronômetro e temporizador.
 *
 * O OvsbK não tem RTC: time() conta desde o boot. O relógio mostra isso
 * claramente em vez de inventar uma hora. Cronômetro e temporizador usam
 * CLOCK_MONOTONIC (PIT do kernel). O temporizador avisa por notificação
 * mesmo com a janela minimizada.
 */
#include "../toca.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    int aba;
    /* cronômetro */
    int cr_rodando;
    long cr_ini, cr_acum;
    long voltas[12];
    int nv;
    /* temporizador */
    int tm_min, tm_seg;
    int tm_rodando;
    long tm_fim, tm_resta;
} Rel;

static Interno *R_in;
static Rel *R;

static long ms(void) { return agora_ms(); }

static void fmt_tempo(long t, char *out, int dec)
{
    long s = t / 1000;
    if (dec) snprintf(out, 32, "%02ld:%02ld:%02ld,%ld", s / 3600, (s / 60) % 60, s % 60, (t % 1000) / 100);
    else snprintf(out, 32, "%02ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
}

static void texto_centro(Sup *s, const Fonte *f, int cx, int y, const char *t, uint32_t c)
{
    pc_texto(s, f, cx - pc_largura(f, t) / 2, y, t, c);
}

static void ponteiro(Sup *s, float cx, float cy, float ang, float comp, float larg, uint32_t c)
{
    for (float k = 0; k <= comp; k += 0.7f)
        pc_circulo(s, cx + k * sinf(ang), cy - k * cosf(ang), larg, c);
}

static void aba_relogio(Ui *ui)
{
    Sup *s = ui->s;
    int W = s->w, H = s->h;
    long t = (long)time(NULL);
    int rtc = t > 946684800;
    struct tm tm;
    if (rtc) { time_t tt = t; gmtime_r(&tt, &tm); }
    else { tm.tm_hour = (int)(t / 3600 % 24); tm.tm_min = (int)(t / 60 % 60); tm.tm_sec = (int)(t % 60); }
    float cx = W / 2.0f, cy = 64 + (H - 160) / 2.0f, r = (H - 190) / 2.0f;
    if (r > 140) r = 140;
    if (r < 40) r = 40;
    pc_sombra(s, (int)(cx - r), (int)(cy - r), (int)(2 * r), (int)(2 * r), 14, 4, 70);
    pc_circulo(s, cx, cy, r + 4, 0xff5c6678u);
    pc_circulo(s, cx, cy, r, 0xfffdfefeu);
    pc_brilho(s, (int)cx, (int)(cy - r / 2), (int)(r * 0.8f), (int)(r * 0.4f), pc_pre(0x30ffffffu));
    for (int k = 0; k < 60; k++) {
        float a = k * (float)M_PI / 30, r1 = k % 5 ? r - 8 : r - 16;
        for (float q = r1; q < r - 3; q += 0.8f)
            pc_circulo(s, cx + q * sinf(a), cy - q * cosf(a), k % 5 ? 0.7f : 1.6f, 0xff4a5262u);
    }
    float hh = (tm.tm_hour % 12 + tm.tm_min / 60.0f) * (float)M_PI / 6;
    float mm = (tm.tm_min + tm.tm_sec / 60.0f) * (float)M_PI / 30;
    float ss = tm.tm_sec * (float)M_PI / 30;
    ponteiro(s, cx, cy, hh, r * 0.5f, 3.2f, 0xff2a3242u);
    ponteiro(s, cx, cy, mm, r * 0.75f, 2.2f, 0xff2a3242u);
    ponteiro(s, cx, cy, ss, r * 0.85f, 0.9f, destaques[T.cfg.destaque].c2);
    pc_circulo(s, cx, cy, 5, destaques[T.cfg.destaque].c2);
    char d[32];
    snprintf(d, sizeof d, "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
    texto_centro(s, &fonte_grande, W / 2, H - 52, d, ui_cor_texto());
    texto_centro(s, &fonte_pequena, W / 2, H - 24,
                 rtc ? "hora UTC lida do relógio do sistema"
                     : "o TipOS ainda não tem relógio de hardware (RTC): este é o tempo desde o boot",
                 ui_cor_suave());
    ui->precisa_tick = 1;
}

static void aba_cronometro(Ui *ui)
{
    Sup *s = ui->s;
    int W = s->w;
    long total = R->cr_acum + (R->cr_rodando ? ms() - R->cr_ini : 0);
    char t[32];
    fmt_tempo(total, t, 1);
    pc_arredondado(s, 20, 60, W - 40, 80, 8, 0xff22293au, 0xff151a26u);
    texto_centro(s, &fonte_grande, W / 2, 112, t, 0xfff0f4fau);
    int bw = (W - 60) / 3;
    if (ui_botao_forte(ui, 20, 156, bw, 34, R->cr_rodando ? "Pausar" : "Iniciar")) {
        if (R->cr_rodando) { R->cr_acum += ms() - R->cr_ini; R->cr_rodando = 0; }
        else { R->cr_ini = ms(); R->cr_rodando = 1; }
    }
    if (ui_botao(ui, 30 + bw, 156, bw, 34, "Volta", NULL) && R->cr_rodando) {
        if (R->nv == 12) { memmove(R->voltas, R->voltas + 1, sizeof(long) * 11); R->nv--; }
        R->voltas[R->nv++] = total;
    }
    if (ui_botao(ui, 40 + 2 * bw, 156, bw, 34, "Zerar", NULL)) { R->cr_rodando = 0; R->cr_acum = 0; R->nv = 0; }
    for (int i = R->nv - 1, y = 220; i >= 0 && y < s->h - 10; i--, y += 22) {
        char v[64], a[32];
        fmt_tempo(R->voltas[i] - (i ? R->voltas[i - 1] : 0), a, 1);
        fmt_tempo(R->voltas[i], t, 1);
        snprintf(v, sizeof v, "Volta %d", i + 1);
        pc_texto(s, &fonte_ui_negrito, 30, y, v, ui_cor_texto());
        pc_texto(s, &fonte_ui, 130, y, a, ui_cor_texto());
        pc_texto(s, &fonte_ui, W - 140, y, t, ui_cor_suave());
    }
    ui->precisa_tick = R->cr_rodando;
}

static void aba_temporizador(Ui *ui)
{
    Sup *s = ui->s;
    int W = s->w;
    long resta = R->tm_rodando ? R->tm_fim - ms() : R->tm_resta;
    if (R->tm_rodando && resta <= 0) {
        R->tm_rodando = 0; R->tm_resta = 0; resta = 0;
    }
    char t[32];
    fmt_tempo(resta > 0 ? resta + 999 : 0, t, 0);
    pc_arredondado(s, 20, 60, W - 40, 80, 8, 0xff22293au, 0xff151a26u);
    texto_centro(s, &fonte_grande, W / 2, 112, t, resta > 0 || !R->tm_resta ? 0xfff0f4fau : 0xffff8a7cu);
    if (!R->tm_rodando) {
        pc_texto(s, &fonte_ui, 20, 176, "Minutos", ui_cor_texto());
        ui_deslizador(ui, 100, 164, W - 170, &R->tm_min, 0, 60);
        char v[8]; snprintf(v, sizeof v, "%d", R->tm_min);
        pc_texto(s, &fonte_ui_negrito, W - 54, 176, v, ui_cor_texto());
        pc_texto(s, &fonte_ui, 20, 210, "Segundos", ui_cor_texto());
        ui_deslizador(ui, 100, 198, W - 170, &R->tm_seg, 0, 59);
        snprintf(v, sizeof v, "%d", R->tm_seg);
        pc_texto(s, &fonte_ui_negrito, W - 54, 210, v, ui_cor_texto());
        R->tm_resta = (R->tm_min * 60L + R->tm_seg) * 1000;
    }
    int bw = (W - 50) / 2;
    if (ui_botao_forte(ui, 20, 236, bw, 34, R->tm_rodando ? "Pausar" : "Iniciar")) {
        if (R->tm_rodando) { R->tm_resta = R->tm_fim - ms(); R->tm_rodando = 0; }
        else if (R->tm_resta > 0) { R->tm_fim = ms() + R->tm_resta; R->tm_rodando = 1; }
    }
    if (ui_botao(ui, 30 + bw, 236, bw, 34, "Zerar", NULL)) { R->tm_rodando = 0; R->tm_min = 0; R->tm_seg = 0; R->tm_resta = 0; }
    ui->precisa_tick = R->tm_rodando;
}

/* o temporizador precisa avisar mesmo sem redesenhar a janela */
static void tick(Interno *in)
{
    (void)in;
    if (R && R->tm_rodando && R->tm_fim - ms() <= 0) {
        R->tm_rodando = 0; R->tm_resta = 0;
        notif_envia("Tempo esgotado!", "O temporizador do Toca Relógio chegou a zero.", &ic_relogio_32);
        LOG("relogio: temporizador terminou\n");
        if (R_in) interno_redesenha(R_in);
    }
}

static void quadro(Interno *in, Ui *ui)
{
    (void)in;
    ui_fundo(ui);
    static const char *abas[] = { "Relógio", "Cronômetro", "Temporizador" };
    ui_abas(ui, 10, 8, ui->s->w - 20, abas, 3, &R->aba);
    if (R->aba == 0) aba_relogio(ui);
    else if (R->aba == 1) aba_cronometro(ui);
    else aba_temporizador(ui);
}

static void fechando(Interno *in) { (void)in; free(R); R = NULL; R_in = NULL; }

void relogio_abre(void)
{
    if (R_in && interno_cliente(R_in)) { wm_restaura(interno_cliente(R_in)); return; }
    Interno *in = interno_novo(app_por_id("relogio"), 420, 470);
    if (!in) return;
    R = calloc(1, sizeof *R);
    if (!R) return;
    R->tm_min = 1;
    R_in = in;
    in->estado = R;
    in->quadro = quadro;
    in->fechando = fechando;
    in->tick = tick;
    interno_mostra(in);
}
