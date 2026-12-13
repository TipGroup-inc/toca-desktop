/* dispositivos.c — Toca Dispositivos: CPU, memória, vídeo, entrada e drivers.
 *
 * Só mostra o que dá para obter do sistema de verdade: cpuid, sysinfo,
 * uname, o servidor X e os nós de /dev que o kernel expõe. O /sys do
 * OvsbK devolve fabricante/modelo FIXOS para a placa de vídeo (não lidos
 * do hardware) — esses valores não aparecem aqui.
 */
#include "../toca.h"
#include "../fs.h"

#include <cpuid.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

typedef struct { int aba, rol; } Disp;
static Interno *D_in;
static Disp *D;

static int linha(Sup *s, int y, const char *k, const char *v)
{
    pc_texto(s, &fonte_ui_negrito, 24, y, k, ui_cor_texto());
    pc_texto_corte(s, &fonte_ui, 200, y, v, 0xff4a5262u, s->w - 220);
    return y + 24;
}

static void cpu(Sup *s, int y)
{
    unsigned a, b, c, d;
    char fab[13] = { 0 }, marca[49] = { 0 }, v[160];
    __cpuid(0, a, b, c, d);
    unsigned max = a;
    memcpy(fab, &b, 4); memcpy(fab + 4, &d, 4); memcpy(fab + 8, &c, 4);
    __cpuid(0x80000000, a, b, c, d);
    if (a >= 0x80000004) {
        unsigned r[12];
        for (int i = 0; i < 3; i++) __cpuid(0x80000002 + i, r[4 * i], r[4 * i + 1], r[4 * i + 2], r[4 * i + 3]);
        memcpy(marca, r, 48);
    }
    const char *m = marca; while (*m == ' ') m++;
    y = linha(s, y, "Processador", *m ? m : "(sem nome de marca no cpuid)");
    y = linha(s, y, "Fabricante", fab);
    __cpuid(1, a, b, c, d);
    int fam = (a >> 8) & 15, mod = (a >> 4) & 15, step = a & 15;
    if (fam == 15) fam += (a >> 20) & 0xff;
    if (fam >= 6) mod += ((a >> 16) & 15) << 4;
    snprintf(v, sizeof v, "família %d, modelo %d, revisão %d (leaf máximo %u)", fam, mod, step, max);
    y = linha(s, y, "Identificação", v);
    snprintf(v, sizeof v, "%u (pelo cpuid; o OvsbK usa uma só)", (b >> 16) & 0xff ? (b >> 16) & 0xff : 1);
    y = linha(s, y, "Processadores lógicos", v);
    static const struct { int reg, bit; const char *n; } fl[] = {
        { 3, 0, "FPU" }, { 3, 4, "TSC" }, { 3, 23, "MMX" }, { 3, 25, "SSE" }, { 3, 26, "SSE2" }, { 2, 0, "SSE3" },
        { 2, 9, "SSSE3" }, { 2, 19, "SSE4.1" }, { 2, 20, "SSE4.2" }, { 2, 23, "POPCNT" }, { 2, 25, "AES" },
        { 2, 28, "AVX" }, { 2, 30, "RDRAND" }, { 2, 31, "hipervisor" },
    };
    char f[200] = "";
    for (unsigned i = 0; i < sizeof fl / sizeof *fl; i++) {
        unsigned r = fl[i].reg == 3 ? d : c;
        if (r & (1u << fl[i].bit)) { strcat(f, fl[i].n); strcat(f, " "); }
    }
    y = linha(s, y, "Recursos", f);
    struct utsname u; uname(&u);
    snprintf(v, sizeof v, "OvsbK — ABI de compatibilidade %s %s %s", u.sysname, u.release, u.machine);
    linha(s, y + 10, "Kernel", v);
}

static void memoria(Sup *s, int y)
{
    struct sysinfo si;
    char v[200];
    if (sysinfo(&si) == 0) {
        unsigned long tot = si.totalram * si.mem_unit >> 20, liv = si.freeram * si.mem_unit >> 20;
        snprintf(v, sizeof v, "%lu MiB (arena anônima do kernel)", tot);
        y = linha(s, y, "Memória para programas", v);
        snprintf(v, sizeof v, "%lu MiB", liv);
        y = linha(s, y, "Livre", v);
        int bw = s->w - 224, us = tot ? (int)((tot - liv) * (unsigned long)bw / tot) : 0;
        pc_arredondado(s, 200, y - 10, bw, 14, 7, 0xffdfe4eau, 0xffd3d9e1u);
        if (us > 0) pc_arredondado(s, 200, y - 10, us < 14 ? 14 : us, 14, 7, destaques[T.cfg.destaque].c1, destaques[T.cfg.destaque].c2);
        y += 18;
        snprintf(v, sizeof v, "%u (contados pelo kernel)", si.procs);
        y = linha(s, y, "Processos", v);
    } else y = linha(s, y, "Memória", "sysinfo indisponível");
    long up = (long)time(NULL);
    snprintf(v, sizeof v, "%ldh %02ldmin %02lds", up / 3600, (up / 60) % 60, up % 60);
    y = linha(s, y, "Ligado há", v);
    y += 10;
    pc_texto(s, &fonte_pequena, 24, y, "O sysinfo do OvsbK informa a arena de memória dos programas, não a RAM física da máquina.",
             ui_cor_suave());
}

static void video_entrada(Sup *s, int y)
{
    char v[200];
    snprintf(v, sizeof v, "%d × %d, %d bits de cor", T.W, T.H, T.x.prof);
    y = linha(s, y, "Tela (servidor X)", v);
    snprintf(v, sizeof v, "%s, release %u", T.x.fornecedor, T.x.versao_srv);
    y = linha(s, y, "Servidor X", v);
    snprintf(v, sizeof v, "SHAPE %s · Composite %s · RENDER %s · visual ARGB %s", T.x.shape_op ? "sim" : "não",
             T.x.composite_op ? "sim" : "não", T.x.render_op ? "sim" : "não", T.x.visual32 ? "sim" : "não");
    y = linha(s, y, "Extensões", v);
    y = linha(s, y, "Framebuffer", access("/dev/fb0", F_OK) == 0 ? "/dev/fb0 (VESA/VBE, linear)" : "ausente");
    char ue[96] = "";
    int fd_ok = 0;
    char *d; long n;
    if (fs_le("/sys/dev/char/226:0/device/uevent", &d, &n, 95) == 0) {
        if (n > 0) { snprintf(ue, sizeof ue, "%s", d); fd_ok = 1; char *nl = strchr(ue, '\n'); if (nl) *nl = 0; }
        free(d);
    }
    y = linha(s, y, "GPU virtio", fd_ok ? ue : "não detectada (QEMU com -vga std usa VESA)");
    y += 6;
    y = linha(s, y, "Teclado", access("/dev/input/event0", F_OK) == 0 ? "PS/2 (/dev/input/event0)" : "ausente");
    y = linha(s, y, "Mouse", access("/dev/input/event1", F_OK) == 0 ? "PS/2 (/dev/input/event1)" : "ausente");
    y = linha(s, y, "Áudio", access("/dev/dsp", F_OK) == 0 || access("/dev/snd", F_OK) == 0 ? "presente" : "nenhum dispositivo (sem /dev/dsp nem /dev/snd)");
    y = linha(s, y, "Disco", "nenhum: o sistema roda do initramfs; só o /tmp (RAM) grava");
    linha(s, y, "Rede", "nenhuma interface exposta");
}

static void drivers(Sup *s, int y)
{
    static const struct { const char *dev, *nome, *desc; } dv[] = {
        { "/dev/fb0", "VESA / framebuffer", "vídeo linear entregue pelo GRUB (Multiboot2)" },
        { "/dev/input/event0", "Teclado PS/2", "IRQ1, lido pelo Xfbdev via evdev" },
        { "/dev/input/event1", "Mouse PS/2", "IRQ12, lido pelo Xfbdev via evdev" },
        { "/dev/dri/card0", "DRM mínimo", "nó de vídeo para o Mesa/virgl (só com virtio-gpu)" },
        { "/dev/ptmx", "pty", "terminais virtuais (o st usa)" },
        { "/dev/null", "null", "descarta tudo" },
    };
    pc_texto(s, &fonte_pequena, 24, y, "Drivers do kernel com dispositivo em /dev (verificado agora):", ui_cor_suave());
    y += 22;
    for (unsigned i = 0; i < sizeof dv / sizeof *dv; i++) {
        int ok = access(dv[i].dev, F_OK) == 0;
        pc_circulo(s, 30, y - 4, 5, ok ? 0xff2fae5au : 0xffb8c0cau);
        pc_texto(s, &fonte_ui_negrito, 44, y, dv[i].nome, ui_cor_texto());
        char v[160]; snprintf(v, sizeof v, "%s — %s%s", dv[i].dev, dv[i].desc, ok ? "" : " (ausente)");
        pc_texto_corte(s, &fonte_pequena, 210, y, v, 0xff4a5262u, s->w - 230);
        y += 24;
    }
    y += 6;
    pc_texto(s, &fonte_pequena, 24, y, "Sem driver hoje: disco (ATA/virtio-blk), rede, áudio e USB.", ui_cor_suave());
}

static void quadro(Interno *in, Ui *ui)
{
    (void)in;
    ui_fundo(ui);
    static const char *abas[] = { "Processador", "Memória", "Vídeo e entrada", "Drivers" };
    ui_abas(ui, 8, 8, ui->s->w - 16, abas, 4, &D->aba);
    pc_icone(ui->s, &ic_dispositivos_48, ui->s->w - 64, 50, 255);
    int y = 72;
    if (D->aba == 0) cpu(ui->s, y);
    else if (D->aba == 1) { memoria(ui->s, y); ui->precisa_tick = 1; }
    else if (D->aba == 2) video_entrada(ui->s, y);
    else drivers(ui->s, y);
    if (D->aba != 1) ui->precisa_tick = 0;
}

static void fechando(Interno *in) { (void)in; free(D); D = NULL; D_in = NULL; }

void dispositivos_abre(void)
{
    if (D_in && interno_cliente(D_in)) { wm_restaura(interno_cliente(D_in)); return; }
    Interno *in = interno_novo(app_por_id("dispositivos"), 680, 420);
    if (!in) return;
    D = calloc(1, sizeof *D);
    if (!D) return;
    D_in = in;
    in->estado = D;
    in->quadro = quadro;
    in->fechando = fechando;
    interno_mostra(in);
}
