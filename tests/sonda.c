/* sonda.c — /bin/toca-sonda: mede o que o TipOS realmente oferece.
 *
 * Cada linha impressa tem a forma "SONDA <área> <teste>: OK|FALHA|INFO <detalhe>".
 * Roda dentro do TipOS (o /etc/init de teste chama antes do desktop) e
 * serve de teste reproduzível para os relatórios de bugs e limitações.
 * Nada aqui simula: cada resultado vem de uma syscall de verdade.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/klog.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static void r(const char *area, const char *teste, int ok, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));
#include <stdarg.h>
static void r(const char *area, const char *teste, int ok, const char *fmt, ...)
{
    char d[256];
    va_list ap; va_start(ap, fmt); vsnprintf(d, sizeof d, fmt, ap); va_end(ap);
    printf("SONDA %s %s: %s %s\n", area, teste, ok == 1 ? "OK" : ok == 0 ? "FALHA" : "INFO", d);
    fflush(stdout);
}

static int escreve(const char *p, const void *b, size_t n)
{
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return -errno;
    ssize_t w = write(fd, b, n);
    size_t tot = w > 0 ? (size_t)w : 0;
    while (w > 0 && tot < n) { w = write(fd, (const char *)b + tot, n - tot); if (w > 0) tot += (size_t)w; }
    close(fd);
    return (int)tot;
}

static long tamanho(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 ? (long)st.st_size : -errno;
}

static void arquivos(void)
{
    char buf[256];
    int n = escreve("/tmp/sonda-a.txt", "ola tipos\n", 10);
    r("arquivos", "criar_em_tmp", n == 10, "write=%d", n);
    r("arquivos", "stat_em_tmp", tamanho("/tmp/sonda-a.txt") == 10, "size=%ld", tamanho("/tmp/sonda-a.txt"));
    int fd = open("/tmp/sonda-a.txt", O_RDONLY);
    n = fd >= 0 ? (int)read(fd, buf, sizeof buf) : -errno;
    if (fd >= 0) close(fd);
    r("arquivos", "ler_em_tmp", n == 10 && !memcmp(buf, "ola tipos\n", 10), "read=%d", n);
    /* listar o /tmp com um arquivo dentro */
    DIR *dt = opendir("/tmp");
    int viu = 0;
    if (dt) { struct dirent *de; while ((de = readdir(dt))) if (!strcmp(de->d_name, "sonda-a.txt")) viu = 1; closedir(dt); }
    r("arquivos", "listar_tmp_com_arquivo", viu, "sonda-a.txt %s na listagem", viu ? "aparece" : "NAO aparece");
    int e = link("/tmp/sonda-a.txt", "/tmp/sonda-c.txt") == 0 ? 0 : errno;
    r("arquivos", "link_em_tmp", e == 0 && tamanho("/tmp/sonda-c.txt") == 10, "errno=%d", e);
    e = rename("/tmp/sonda-a.txt", "/tmp/sonda-b.txt") == 0 ? 0 : errno;
    r("arquivos", "rename_em_tmp", e == 0 && tamanho("/tmp/sonda-b.txt") == 10 && tamanho("/tmp/sonda-a.txt") < 0,
      "errno=%d (%s)", e, strerror(e));
    const char *vivo = tamanho("/tmp/sonda-b.txt") == 10 ? "/tmp/sonda-b.txt" : "/tmp/sonda-a.txt";
    e = unlink(vivo) == 0 ? 0 : errno;
    r("arquivos", "unlink_em_tmp", e == 0 && tamanho(vivo) < 0, "%s errno=%d", vivo, e);
    unlink("/tmp/sonda-c.txt");
    e = mkdir("/tmp/sonda-dir", 0755) == 0 ? 0 : errno;
    r("arquivos", "mkdir_em_tmp", e == 0, "errno=%d", e);
    n = escreve("/tmp/sonda-dir/dentro.txt", "x", 1);
    r("arquivos", "arquivo_em_subpasta", n == 1, "write=%d", n);
    DIR *d = opendir("/tmp/sonda-dir");
    int ach = 0;
    if (d) { struct dirent *de; while ((de = readdir(d))) if (!strcmp(de->d_name, "dentro.txt")) ach = 1; closedir(d); }
    r("arquivos", "listar_subpasta_tmp", ach, "opendir=%s", d ? "ok" : strerror(errno));
    e = rmdir("/tmp/sonda-dir") == 0 ? 0 : errno;
    r("arquivos", "rmdir_nao_vazio_recusa", e == ENOTEMPTY, "errno=%d (%s)", e, strerror(e));
    e = rename("/tmp/sonda-dir", "/tmp/sonda-dir2") == 0 ? 0 : errno;
    r("arquivos", "rename_pasta_leva_conteudo", e == 0 && tamanho("/tmp/sonda-dir2/dentro.txt") == 1, "errno=%d", e);
    unlink("/tmp/sonda-dir2/dentro.txt");
    unlink("/tmp/sonda-dir/dentro.txt");
    e = rmdir("/tmp/sonda-dir2") == 0 ? 0 : (rmdir("/tmp/sonda-dir") == 0 ? 0 : errno);
    r("arquivos", "rmdir_em_tmp", e == 0, "errno=%d (%s)", e, strerror(e));
    e = rename("/tmp/x", "/etc/x") == 0 ? 0 : errno;
    r("arquivos", "rename_para_fora_recusa", e == EXDEV || e == EROFS || e == ENOENT, "errno=%d (%s)", e, strerror(e));
    DIR *de2 = opendir("/etc");
    int ne = 0;
    if (de2) { while (readdir(de2)) ne++; closedir(de2); }
    r("arquivos", "listar_etc", ne > 0, "/etc: %d entradas", ne);
    /* limites do tmpfs */
    static char grande[200000];
    memset(grande, 'z', sizeof grande);
    n = escreve("/tmp/sonda-grande.bin", grande, sizeof grande);
    r("arquivos", "limite_tamanho_tmp", -1, "escreveu %d de %zu bytes; stat=%ld", n, sizeof grande,
      tamanho("/tmp/sonda-grande.bin"));
    unlink("/tmp/sonda-grande.bin");
    int criados = 0;
    for (int i = 0; i < 40; i++) {
        snprintf(buf, sizeof buf, "/tmp/sonda-n%02d", i);
        if (escreve(buf, "1", 1) == 1) criados++; else break;
    }
    r("arquivos", "limite_quantidade_tmp", -1, "criou %d arquivos antes de falhar", criados);
    for (int i = 0; i < 40; i++) { snprintf(buf, sizeof buf, "/tmp/sonda-n%02d", i); unlink(buf); }
    e = escreve("/home/user/sonda.txt", "x", 1) == 1 ? 0 : errno;
    r("arquivos", "escrever_fora_de_tmp", -1, "/home/user: %s", e ? strerror(e) : "gravou (!)");
    static const char *dirs[] = { "/", "/bin", "/etc", "/share", "/home/user", "/tmp", "/dev", "/proc", "/sys", "/lib" };
    for (unsigned i = 0; i < sizeof dirs / sizeof *dirs; i++) {
        DIR *dd = opendir(dirs[i]);
        int k = 0;
        if (dd) { while (readdir(dd)) k++; closedir(dd); }
        r("arquivos", "listar", dd != NULL, "%s: %d entradas", dirs[i], k);
    }
}

static void sistema(void)
{
    struct utsname u;
    uname(&u);
    r("sistema", "uname", 1, "%s %s %s %s", u.sysname, u.release, u.version, u.machine);
    struct sysinfo si;
    int ok = sysinfo(&si) == 0;
    r("sistema", "sysinfo", ok, "total=%lu livre=%lu procs=%u uptime=%ld", ok ? si.totalram * si.mem_unit : 0,
      ok ? si.freeram * si.mem_unit : 0, ok ? si.procs : 0, ok ? si.uptime : 0);
    unsigned a, b, c, d;
    char vend[13] = { 0 };
    __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0));
    memcpy(vend, &b, 4); memcpy(vend + 4, &d, 4); memcpy(vend + 8, &c, 4);
    r("sistema", "cpuid", 1, "fabricante=%s max_leaf=%u", vend, a);
    time_t t = time(NULL);
    struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
    r("sistema", "relogio", -1, "time=%ld realtime=%ld (sem RTC se < 946684800)", (long)t, (long)ts.tv_sec);
    char kb[512];
    int n = klogctl(3, kb, sizeof kb);
    r("sistema", "klogctl", n > 0, "retorno=%d errno=%d", n, n < 0 ? errno : 0);
    static const char *arqs[] = { "/dev/kmsg", "/proc/kmsg", "/proc/meminfo", "/proc/cpuinfo", "/proc/self/maps",
                                  "/dev/dsp", "/dev/snd/pcmC0D0p", "/dev/audio", "/dev/fb0", "/dev/input/event0",
                                  "/dev/input/event1", "/sys/dev/char/226:0/device/vendor" };
    for (unsigned i = 0; i < sizeof arqs / sizeof *arqs; i++) {
        int fd = open(arqs[i], O_RDONLY | O_NONBLOCK);
        char x[64] = { 0 };
        int k = fd >= 0 ? (int)read(fd, x, sizeof x - 1) : 0;
        r("sistema", "abrir", fd >= 0, "%s: %s%s%.*s", arqs[i], fd >= 0 ? "abriu" : strerror(errno),
          k > 0 ? " -> " : "", k > 0 ? (int)strcspn(x, "\n") : 0, x);
        if (fd >= 0) close(fd);
    }
}

static void memoria(void)
{
    /* mmap + munmap parcial: o resto do mapeamento precisa continuar válido */
    size_t n = 64 * 4096;
    unsigned char *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) { r("memoria", "mmap", 0, "errno=%d", errno); return; }
    memset(p, 0xAB, n);
    munmap(p, 4096);                     /* devolve só a primeira página */
    unsigned char *q = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    int sobreposto = q != MAP_FAILED && q < p + n && q + n > p;
    if (q != MAP_FAILED) memset(q, 0x11, n);
    int intacto = 1;
    for (size_t i = 4096; i < n; i++) if (p[i] != 0xAB) { intacto = 0; break; }
    r("memoria", "munmap_parcial", !sobreposto && intacto, "p=%p q=%p sobreposto=%d resto_intacto=%d", (void *)p,
      (void *)q, sobreposto, intacto);
    /* vazamento: muitas alocações e liberações não podem esgotar a memória */
    struct sysinfo a, b;
    sysinfo(&a);
    for (int i = 0; i < 200; i++) {
        void *m = mmap(NULL, 256 * 1024, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (m == MAP_FAILED) { r("memoria", "ciclo_mmap", 0, "falhou na volta %d", i); return; }
        memset(m, 1, 4096);
        munmap(m, 256 * 1024);
    }
    sysinfo(&b);
    r("memoria", "ciclo_mmap_200x256k", 1, "livre antes=%lu depois=%lu", a.freeram, b.freeram);
}

static void processos(void)
{
    /* fork + exit + waitpid: o filho não pode estragar os dados do pai */
    static volatile int compartilhado = 7;
    pid_t pid = fork();
    if (pid == 0) { compartilhado = 99; _exit(3); }
    int st = 0;
    pid_t w = waitpid(pid, &st, 0);
    r("processos", "fork_waitpid", w == pid && WIFEXITED(st) && WEXITSTATUS(st) == 3, "pid=%d w=%d status=%d", pid, w,
      WEXITSTATUS(st));
    r("processos", "isolamento_fork", compartilhado == 7, "variavel do pai depois do filho escrever: %d (7 = isolado)",
      compartilhado);
    /* FPU/SSE entre processos: o filho mexe em XMM enquanto o pai calcula */
    double acc = 0;
    pid = fork();
    if (pid == 0) {
        volatile double x = 0;
        for (int i = 0; i < 2000000; i++) x += 1e9;
        _exit(0);
    }
    for (int i = 1; i <= 2000000; i++) acc += 0.5;
    waitpid(pid, &st, 0);
    r("processos", "fpu_entre_processos", acc == 1000000.0, "soma=%.1f (esperado 1000000.0)", acc);
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("SONDA inicio\n");
    arquivos();
    sistema();
    memoria();
    processos();
    printf("SONDA fim\n");
    return 0;
}
