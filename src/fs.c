/* fs.c — operações de arquivo do Toca (ver fs.h). */
#include "fs.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

int fs_gravavel(const char *p) { return !strcmp(p, "/tmp") || !strncmp(p, "/tmp/", 5); }

void fs_junta(char *out, int max, const char *dir, const char *nome)
{
    if (nome[0] == '/') { snprintf(out, max, "%s", nome); return; }
    int n = (int)strlen(dir);
    snprintf(out, max, "%s%s%s", dir, (n && dir[n - 1] == '/') ? "" : "/", nome);
}

void fs_pai(char *p)
{
    int n = (int)strlen(p);
    while (n > 1 && p[n - 1] == '/') p[--n] = 0;
    char *b = strrchr(p, '/');
    if (!b) { strcpy(p, "/"); return; }
    if (b == p) p[1] = 0;
    else *b = 0;
}

const char *fs_nome(const char *p)
{
    const char *b = strrchr(p, '/');
    return b && b[1] ? b + 1 : p;
}

const char *fs_ext(const char *p)
{
    const char *n = fs_nome(p);
    const char *d = strrchr(n, '.');
    return d && d != n ? d + 1 : "";
}

void fs_tamanho_humano(long n, char *out)
{
    if (n < 1024) snprintf(out, 32, "%ld bytes", n);
    else if (n < 1024 * 1024) snprintf(out, 32, "%ld,%ld KB", n / 1024, (n % 1024) * 10 / 1024);
    else snprintf(out, 32, "%ld,%ld MB", n / (1024 * 1024), (n % (1024 * 1024)) * 10 / (1024 * 1024));
}

const char *fs_erro(int e)
{
    if (e < 0) e = -e;
    switch (e) {
    case EROFS: return "Fora do /tmp o TipOS é somente leitura.";
    case ENOENT: return "O arquivo ou a pasta não existe.";
    case EEXIST: return "Já existe um item com esse nome.";
    case ENOTEMPTY: return "A pasta não está vazia.";
    case EXDEV: return "Só dá para mover dentro do /tmp.";
    case EFBIG: return "O /tmp do TipOS aceita no máximo 64 KB por arquivo.";
    case ENOSPC: return "O /tmp do TipOS está cheio (máximo de 16 arquivos).";
    case EISDIR: return "É uma pasta.";
    case ENOTDIR: return "Não é uma pasta.";
    case ENOMEM: return "Sem memória para isso.";
    case ENAMETOOLONG: return "O nome é comprido demais (máximo de 64 caracteres no /tmp).";
    case ENOSYS: return "O kernel não implementa essa operação.";
    case EINVAL: return "Operação inválida.";
    default: return strerror(e);
    }
}

static int cmp_ent(const void *a, const void *b)
{
    const Entrada *x = a, *y = b;
    if (x->dir != y->dir) return y->dir - x->dir;
    return strcasecmp(x->nome, y->nome);
}

int fs_lista(const char *dir, Entrada **out)
{
    *out = NULL;
    DIR *d = opendir(dir);
    if (!d) return -errno;
    int cap = 64, n = 0;
    Entrada *e = malloc(sizeof(Entrada) * cap);
    if (!e) { closedir(d); return -ENOMEM; }
    struct dirent *de;
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if (n == cap) {
            Entrada *ne = realloc(e, sizeof(Entrada) * cap * 2);
            if (!ne) break;
            e = ne; cap *= 2;
        }
        Entrada *x = &e[n];
        memset(x, 0, sizeof *x);
        snprintf(x->nome, sizeof x->nome, "%s", de->d_name);
        char p[512]; fs_junta(p, sizeof p, dir, de->d_name);
        struct stat st;
        if (stat(p, &st) == 0) {
            x->dir = S_ISDIR(st.st_mode);
            x->tam = (long)st.st_size;
            x->modo = (int)st.st_mode;
        } else {
            x->dir = de->d_type == DT_DIR;
        }
        n++;
    }
    closedir(d);
    qsort(e, n, sizeof *e, cmp_ent);
    *out = e;
    return n;
}

int fs_existe(const char *p) { struct stat st; return stat(p, &st) == 0; }
int fs_eh_dir(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISDIR(st.st_mode); }
long fs_tamanho(const char *p) { struct stat st; return stat(p, &st) == 0 ? (long)st.st_size : -errno; }

int fs_le(const char *p, char **buf, long *tam, long max)
{
    *buf = NULL;
    if (tam) *tam = 0;
    int fd = open(p, O_RDONLY);
    if (fd < 0) return -errno;
    long cap = 65536, n = 0;
    char *b = malloc(cap + 1);
    if (!b) { close(fd); return -ENOMEM; }
    for (;;) {
        if (n == cap) {
            if (cap >= max) break;
            long nc = cap * 2 > max ? max : cap * 2;
            char *nb = realloc(b, nc + 1);
            if (!nb) break;
            b = nb; cap = nc;
        }
        ssize_t r = read(fd, b + n, cap - n);
        if (r <= 0) break;
        n += r;
    }
    close(fd);
    b[n] = 0;
    *buf = b;
    if (tam) *tam = n;
    return 0;
}

int fs_grava(const char *p, const void *dados, long n)
{
    if (!fs_gravavel(p)) return -EROFS;
    if (n > FS_TMP_MAX_ARQUIVO) return -EFBIG;
    if (strlen(p) - 5 > 64) return -ENAMETOOLONG;
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return errno == ENOSPC || errno == ENFILE || errno == EMFILE ? -ENOSPC : -errno;
    long tot = 0;
    while (tot < n) {
        ssize_t w = write(fd, (const char *)dados + tot, n - tot);
        if (w <= 0) break;
        tot += w;
    }
    close(fd);
    return tot == n ? 0 : -EFBIG;
}

int fs_copia(const char *de, const char *para)
{
    if (fs_eh_dir(de)) {
        int r = fs_mkdir(para);
        if (r < 0 && r != -EEXIST) return r;
        Entrada *e; int n = fs_lista(de, &e);
        if (n < 0) return n;
        for (int i = 0; i < n; i++) {
            char a[512], b[512];
            fs_junta(a, sizeof a, de, e[i].nome);
            fs_junta(b, sizeof b, para, e[i].nome);
            if ((r = fs_copia(a, b)) < 0) { free(e); return r; }
        }
        free(e);
        return 0;
    }
    char *buf; long n;
    long t = fs_tamanho(de);
    if (t > FS_TMP_MAX_ARQUIVO && fs_gravavel(para)) return -EFBIG;
    int r = fs_le(de, &buf, &n, FS_TMP_MAX_ARQUIVO + 1);
    if (r < 0) return r;
    r = fs_grava(para, buf, n);
    free(buf);
    return r;
}

int fs_move(const char *de, const char *para)
{
    if (!fs_gravavel(de)) {
        /* fora do /tmp não dá para apagar a origem: só copiar */
        return -EROFS;
    }
    if (rename(de, para) == 0) return 0;
    int e = errno;
    if (e != ENOSYS && e != EXDEV) return -e;
    /* kernel sem rename (TipOS antigo): copia e apaga */
    int r = fs_copia(de, para);
    if (r < 0) return r;
    return fs_apaga(de);
}

int fs_apaga(const char *p)
{
    if (!fs_gravavel(p) || !strcmp(p, "/tmp")) return -EROFS;
    if (fs_eh_dir(p)) {
        Entrada *e; int n = fs_lista(p, &e);
        if (n > 0) {
            for (int i = 0; i < n; i++) {
                char a[512]; fs_junta(a, sizeof a, p, e[i].nome);
                int r = fs_apaga(a);
                if (r < 0) { free(e); return r; }
            }
        }
        free(e);
        return rmdir(p) == 0 ? 0 : -errno;
    }
    return unlink(p) == 0 ? 0 : -errno;
}

int fs_mkdir(const char *p)
{
    if (!fs_gravavel(p)) return -EROFS;
    if (fs_existe(p)) return -EEXIST;
    return mkdir(p, 0755) == 0 ? 0 : -errno;
}

void fs_nome_livre(char *out, int max, const char *dir, const char *nome)
{
    fs_junta(out, max, dir, nome);
    if (!fs_existe(out)) return;
    char base[96], ext[32] = "";
    snprintf(base, sizeof base, "%s", nome);
    char *d = strrchr(base, '.');
    if (d && d != base) { snprintf(ext, sizeof ext, "%s", d); *d = 0; }
    for (int k = 2; k < 100; k++) {
        char n[160]; snprintf(n, sizeof n, "%s (%d)%s", base, k, ext);
        fs_junta(out, max, dir, n);
        if (!fs_existe(out)) return;
    }
}
