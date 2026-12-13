/* stubs.c — o que o ui.c usa do resto do Toca, para os testes no host. */
#include "../src/toca.h"
Cliente *interno_cliente(Interno *in) { (void)in; return NULL; }
void interno_redesenha(Interno *in) { (void)in; }
void popup_abre(int x, int y, const ItemPopup *it, int n) { (void)x; (void)y; (void)it; (void)n; }
void notif_envia(const char *a, const char *b, const Icone *c) { (void)a; (void)b; (void)c; }
Cliente *wm_por_janela(XId w) { (void)w; return NULL; }
void wm_foca(Cliente *c) { (void)c; }
void tela_suja(Tela *t, int x, int y, int w, int h) { (void)t; (void)x; (void)y; (void)w; (void)h; }
void tela_suja_tudo(Tela *t) { (void)t; }
void tela_envia(Tela *t) { (void)t; }
void tela_expose(Tela *t, int x, int y, int w, int h) { (void)t; (void)x; (void)y; (void)w; (void)h; }
long agora_ms(void) { return 0; }
void toca_log(const char *fmt, ...) { (void)fmt; }
