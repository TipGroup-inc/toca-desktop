# Criando um app

1. Crie src/apps/meuapp.c com uma função quadro e uma de abrir:

```
static Interno *M_in;
static int cliques;

static void quadro(Interno *in, Ui *ui)
{
    ui_fundo(ui);
    char t[64]; snprintf(t, sizeof t, "Cliques: %d", cliques);
    ui_rotulo(ui, 20, 40, t, &fonte_titulo, 0);
    if (ui_botao(ui, 20, 60, 120, 32, "Clique", NULL)) cliques++;
}

void meuapp_abre(void)
{
    Interno *in = interno_novo(app_por_id("meuapp"), 400, 300);
    if (!in) return;
    M_in = in;
    in->quadro = quadro;
    interno_mostra(in);
}
```

2. Declare meuapp_abre em src/apps.c e acrescente uma linha na tabela
   apps[], com id, nome, descrição, ícones e categoria.
3. Se quiser, crie um ícone em tools/gerar_assets.py.
4. Rode make. O app aparece no menu, na aba Aplicativos, e no Alt+F2.

Regra de ouro: guarde o estado do app numa struct sua e desenhe sempre
na mesma ordem.
