# Pincel: a biblioteca visual do Toca

A Pincel tem duas camadas:

- **Desenho** (`src/pincel.h`): superfícies ARGB pré-multiplicadas,
  formas com antialias, degradês, sombras, ícones e texto.
- **Interface** (`src/ui.h`): kit de widgets em **modo imediato**, além de
  diálogos, área de transferência, arrastar e soltar e menus de contexto.

Os apps do Toca rodam dentro do processo do Toca. Cada um é um arquivo
em `src/apps/` com uma função `quadro`, que desenha a janela inteira a
cada evento.

## Modo imediato em 1 minuto

```c
static void quadro(Interno *in, Ui *ui)
{
    ui_fundo(ui);
    ui_rotulo(ui, 20, 30, "Nome:", NULL, 0);
    if (ui_campo(ui, 80, 12, 200, nome, sizeof nome) == 1)   /* Enter */
        cumprimenta();
    if (ui_botao(ui, 20, 60, 120, 30, "Olá", &ic_pytin_16))
        notif_envia("Oi!", nome, &ic_pytin_32);
}
```

- **Não há objetos de widget**: o estado do app fica na sua própria
  struct, e o widget lê e escreve esse estado (por exemplo `int *valor`).
- **A função `quadro` roda a cada evento** (clique, tecla, movimento) e
  a cada tick quando `ui->precisa_tick = 1`.
- **O Toca compara o quadro novo com o anterior** e manda ao servidor X
  só o retângulo que mudou.
- **Os ids dos widgets seguem a ordem das chamadas.** Desenhe sempre na
  mesma ordem. Listas reservam um id por item.

## Desenho (`pincel.h`)

| Função | O que faz |
|---|---|
| `sup_nova(w, h)` / `sup_libera(s)` | cria e libera uma superfície |
| `pc_pre(0xAARRGGBB)` | cor comum para pré-multiplicada |
| `pc_retangulo`, `pc_degrade` | retângulo sólido ou em degradê vertical |
| `pc_arredondado(s, x, y, w, h, raio, c1, c2)` | retângulo arredondado com degradê e antialias |
| `pc_contorno_arred` | só o contorno |
| `pc_circulo`, `pc_brilho` | círculo com antialias e brilho radial suave |
| `pc_sombra(s, x, y, w, h, raio, desloc, alfa)` | sombra gaussiana de um retângulo |
| `pc_icone`, `pc_icone_cinza` | desenha um `Icone` (gerado por `tools/gerar_assets.py`) |
| `pc_texto`, `pc_texto_corte`, `pc_largura` | texto UTF-8 (Latin-1) em Noto Sans, com reticências |
| `pc_recorte`, `pc_sem_recorte` | limita o desenho a um retângulo |

**Fontes:** `fonte_ui`, `fonte_ui_negrito`, `fonte_pequena`,
`fonte_titulo` e `fonte_grande`.

**Ícones:** `ic_<nome>_<16|22|32|48>`, por exemplo `ic_notas_32`.

## Widgets (`ui.h`)

Todos devolvem 1 quando o usuário age.

| Widget | Assinatura |
|---|---|
| Botão | `ui_botao(ui, x, y, w, h, "texto", icone_ou_NULL)` |
| Botão de destaque | `ui_botao_forte(ui, x, y, w, h, "texto")` |
| Botão de ferramenta | `ui_botao_icone(ui, x, y, w, h, icone, ligado)` |
| Caixa de seleção | `ui_caixa(ui, x, y, "texto", &valor)` |
| Opção (rádio) | `ui_radio(ui, x, y, "texto", &valor, este_valor)` |
| Chave liga/desliga | `ui_chave(ui, x, y, "texto", &valor)` |
| Abas | `ui_abas(ui, x, y, w, rotulos, n, &sel)` |
| Deslizador | `ui_deslizador(ui, x, y, w, &valor, min, max)` |
| Campo de texto | `ui_campo(ui, x, y, w, buf, max)`: 1 = Enter, 2 = mudou |
| Editor de texto | `ui_texto(ui, x, y, w, h, buf, max, &rolagem)` |
| Barra de rolagem | `ui_rolagem(ui, x, y, h, total, visivel, &pos)` |
| Lista | `ui_lista(ui, x, y, w, h, n, altura, &sel, &rol, desenha_item, dados)`: devolve o item ativado |
| Seletor de cores | `ui_cores(ui, x, y, &cor)` |

Detalhes que valem para vários widgets:

- **Lista:** depois de `ui_lista`, `ui_lista_menu` diz em qual item
  houve clique com o botão direito, e `ui_lista_arrasto` diz qual item
  foi arrastado para fora da lista.
- **Atalhos de teclado:** use `ui_atalho(ui, 4, 's')` para Ctrl+S. Se
  `ui->foco_texto` for verdadeiro, um campo de texto está com o foco;
  nesse caso, não trate atalhos de letra.

## Diálogos

São modais dentro da janela do app. A resposta chega num callback:

```c
static void resp(Interno *in, int ok, const char *texto) { if (ok) salva_em(texto); }
...
dlg_arquivo(in, 1 /* salvar */, "/tmp", "nota.txt", "txt,md", resp);
dlg_confirma(in, "Excluir", "Excluir \"x\"?", "Excluir", resp);
dlg_texto(in, "Renomear", "Novo nome:", nome_atual, resp);
dlg_mensagem(in, "Pronto", "Arquivo salvo.");
```

## Área de transferência, arrastar e soltar, menus

A área de transferência é compartilhada por todos os apps do Toca:

- `clip_texto` / `clip_pega_texto`: texto;
- `clip_arquivos(lista, cortar)` / `clip_pega_arquivos`: arquivos, um
  caminho por linha;
- `clip_imagem` / `clip_pega_imagem`: imagem.

Para arrastar e soltar entre apps, chame
`dnd_comeca(in, DND_ARQUIVOS, caminho)` na janela de origem. Ao soltar
sobre outra janela do Toca, o callback `in->soltar` dela é chamado.

Para o menu de contexto, chame `ui_menu(ui, itens, n)` com um vetor de
`ItemPopup { rotulo, icone, acao, arg, separador }`.

**Associação de extensões:** `assoc_abre(caminho)` abre o arquivo no app
certo. A tabela fica em `src/assoc.c`.

## Arquivos (`fs.h`)

Funções: `fs_lista`, `fs_le`, `fs_grava`, `fs_copia`, `fs_move`,
`fs_apaga`, `fs_mkdir`, `fs_gravavel`, `fs_erro`. Elas devolvem 0 ou
`-errno`, e `fs_erro()` traduz o erro para o português.

Lembre os limites do TipOS:

- só o `/tmp` grava;
- até 16 arquivos, de até 64 KB cada;
- o `/tmp` some no próximo boot.

## Outras peças reutilizáveis

- **`zip.h`:** DEFLATE, zlib e gzip, compactar e descompactar.
- **`img.h`:** ler PNG, PPM e BMP; gravar PNG.
