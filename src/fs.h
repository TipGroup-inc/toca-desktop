/* fs.h — operações de arquivo do Toca, com os limites reais do TipOS.
 *
 * No OvsbK só o /tmp aceita escrita (tmpfs em RAM: até 16 arquivos de
 * 64 KB, some no próximo boot). Tudo fora dele é o initramfs, somente
 * leitura. As funções devolvem 0 ou -errno; fs_erro() traduz.
 */
#ifndef TOCA_FS_H
#define TOCA_FS_H

typedef struct {
    char nome[96];
    long tam;
    int dir;
    int modo;
} Entrada;

#define FS_TMP_MAX_ARQUIVO 65536L

/* Lista `dir` (pastas primeiro, depois por nome). *out é malloc: free(). */
int  fs_lista(const char *dir, Entrada **out);
/* Lê o arquivo inteiro (até max bytes). *buf é malloc com '\0' no fim. */
int  fs_le(const char *caminho, char **buf, long *tam, long max);
int  fs_grava(const char *caminho, const void *dados, long n);
int  fs_copia(const char *de, const char *para);
int  fs_move(const char *de, const char *para);
int  fs_apaga(const char *caminho);           /* pasta: apaga o conteúdo também */
int  fs_mkdir(const char *caminho);
int  fs_existe(const char *caminho);
int  fs_eh_dir(const char *caminho);
long fs_tamanho(const char *caminho);
int  fs_gravavel(const char *caminho);        /* está dentro do /tmp? */
void fs_junta(char *out, int max, const char *dir, const char *nome);
void fs_pai(char *caminho);                   /* sobe um nível, no lugar */
const char *fs_nome(const char *caminho);     /* última parte */
const char *fs_ext(const char *caminho);      /* extensão sem o ponto ("" se não tem) */
void fs_tamanho_humano(long n, char *out);    /* "12,3 KB" (out: 32 bytes) */
const char *fs_erro(int e);                   /* mensagem em português para -errno */
/* nome livre em `dir` a partir de "base.ext" -> "base (2).ext" */
void fs_nome_livre(char *out, int max, const char *dir, const char *nome);

#endif
