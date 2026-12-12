/* notifica.c — /bin/toca-notifica: manda uma notificação para o Toca.
 *
 *   toca-notifica "Título" ["Texto"]
 *
 * Binário separado do /bin/toca, com base própria (0x3B800000): no OvsbK
 * todo ET_EXEC carrega no endereço fixo dele e não há CR3 por processo,
 * então uma segunda cópia do /bin/toca sobrescreveria o desktop.
 * Grava _TOCA_NOTIFY (UTF-8, "título\ntexto") na janela raiz; o Toca vê
 * o PropertyNotify e mostra o balão.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "xp.h"

int main(int argc, char **argv)
{
    if (argc < 2 || !strcmp(argv[1], "-h") || !strcmp(argv[1], "--ajuda")) {
        fprintf(stderr, "uso: toca-notifica \"Título\" [\"Texto\"]\n");
        return 2;
    }
    XConn c;
    xp_verboso = 0;
    if (xp_conecta(&c, getenv("DISPLAY")) < 0) {
        fprintf(stderr, "toca-notifica: não consegui falar com o X\n");
        return 1;
    }
    XId a = xp_atomo(&c, "_TOCA_NOTIFY");
    XId utf8 = xp_atomo(&c, "UTF8_STRING");
    char buf[400];
    snprintf(buf, sizeof buf, "%s\n%s", argv[1], argc > 2 ? argv[2] : "");
    xp_prop(&c, c.raiz, a, utf8, 8, buf, (int)strlen(buf));
    xp_sync(&c);
    xp_fecha(&c);
    return 0;
}
