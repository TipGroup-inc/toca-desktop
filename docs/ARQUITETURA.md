# Arquitetura do Toca Desktop

```
                Xfbdev (servidor X do TipOS)
                         ▲  socket UNIX /tmp/.X11-unix/X0
                         │  protocolo X11 (little-endian)
┌────────────────────────┴───────────────────────────────────┐
│ toca (um processo, ET_EXEC em 0x28000000)                    │
│                                                              │
│  main.c   laço de eventos (poll), atalhos, despacho          │
│  xp.c     cliente X11: conexão, pedidos, respostas, eventos  │
│  wm.c     molduras, foco, mover/redimensionar, áreas,        │
│           sombra da janela em foco                           │
│  painel.c painel inferior (tarefas, paginador, relógio)      │
│  menu.c   menu do Pytin e menus pop-up                       │
│  notif.c  balões de notificação + _TOCA_NOTIFY               │
│  apps.c   catálogo, lançador, Central, Monitor, Sobre,       │
│           Executar                                           │
│  fundo.c  papel de parede procedural e ícones da mesa        │
│  tela.c   janela desenhada = superfície + pixmap + captura   │
│  pincel.c biblioteca visual (ARGB pré-multiplicado)          │
│  conf.c   preferências (/tmp/toca.conf)                      │
│  aloca.c  malloc/free próprios (brk + mmap inteiro)          │
│  build/assets.c  fontes, ícones e Pytin gerados no build     │
└──────────────────────────────────────────────────────────────┘
        │ fork (vfork) + execve por syscalls cruas
        ▼
   /bin/st, /bin/vi (num st), /bin/xinfo (num st) …
```

## Fluxo de desenho

1. Cada janela do Toca é uma `Tela`, com três partes:
   - uma superfície local (`Sup`, ARGB pré-multiplicado);
   - um pixmap no servidor;
   - opcionalmente, a **captura** do que estava embaixo.
2. O código desenha na superfície e marca a região alterada
   (`tela_suja`).
3. `tela_envia` mistura a região sobre o fundo (captura, papel ou cor),
   faz `PutImage` no pixmap e depois `CopyArea` para a janela.
4. Num `Expose`, o Toca só copia do pixmap, sem tráfego de imagem.

O papel de parede é calculado em faixas de 32 linhas. A parte suave
(exponenciais e senos) é calculada numa grade 4×4 e interpolada; os
detalhes (estrelas, linhas e ruído) vêm por pixel. O resultado vira o
fundo da janela raiz, e o próprio X repinta quando algo se move.

## Gerenciador de janelas

- **Moldura:** janela de 24 bits com `SubstructureRedirect`. O cliente é
  reparentado em `(BORDA, ALT_TITULO)` = (4, 26).
- **Barra de título:** desenhada num pixmap `largura × 26`. Os cantos
  de cima são arredondados com `ShapeRectangles`.
- **Foco por clique:** janela sem foco tem agarre síncrono de botão. O
  clique dá foco e é repassado com `AllowEvents(ReplayPointer)`.
- **ICCCM e EWMH mínimos:** `WM_STATE`, `WM_DELETE_WINDOW`,
  `_NET_WM_NAME`, `_NET_ACTIVE_WINDOW` e `_NET_SUPPORTING_WM_CHECK`.
- **Sombra:** só a janela em foco tem sombra. É uma janela em forma de
  moldura cujas bordas mostram o que estava embaixo (GetImage),
  escurecido por uma gaussiana separável. O Xfbdev não mistura janelas
  ARGB sem compositor.

## Lançador e limites do OvsbK

- O `fork` do OvsbK copia só a pilha. Por isso o filho executa apenas
  `execve` e `exit` por `syscall` direta, e os vetores `argv`/`envp`
  ficam em memória estática (4 posições em rodízio).
- Binários ET_EXEC carregam no mesmo endereço, então só uma cópia de
  cada um roda por vez. O lançador verifica processos vivos (`wait4`
  com WNOHANG) e janelas abertas, avisa e traz a janela existente para
  a frente.
- O título de janelas sem `WM_NAME` (caso do st) vem do app lançado,
  pelo `_NET_WM_PID`.

## Notificações de outros programas

`toca-notifica "Título" "Texto"` (binário à parte, base `0x2A000000`) conecta ao X e grava `_TOCA_NOTIFY`
(UTF-8, `título\ntexto`) na janela raiz. O Toca recebe o
`PropertyNotify`, mostra o balão e apaga a propriedade.

É um binário separado de propósito. Um modo `toca notifica` dentro do
próprio `/bin/toca` foi testado e derrubou o desktop: a segunda cópia
carregou no mesmo endereço fixo e sobrescreveu a memória do Toca em
execução. O lançador também se recusa a abrir `/bin/toca` de novo.

## Apps nativos e kit de UI (0.2)

Os apps ficam em `src/apps/` e rodam dentro do processo do Toca, como
janelas "internas" (`Interno`, em `apps.c`).

**Por que no mesmo processo.** No OvsbK:

- todo binário tem endereço fixo;
- o `fork` compartilha a memória;
- só uma cópia de cada programa roda por vez.

Por isso, um processo por app gastaria um slot de endereço e uma conexão
X por app, sem ganhar isolamento.

**Como cada janela funciona:**

1. Cada app define `quadro(in, ui)`.
2. `ui_executa` roda o quadro a cada evento, com widgets em modo imediato
   (`ui.c`).
3. Se houver diálogo, ele vem por cima e bloqueia o app.
4. O quadro novo é comparado com o anterior, e só o retângulo que mudou
   vai para o X (`envia_diferenca`).

**Peças compartilhadas:**

- `fs.c`: arquivos, com os limites do TipOS;
- `assoc.c`: extensão → app;
- `zip.c`: DEFLATE e gzip;
- `img.c`: PNG, PNM e BMP;
- área de transferência e arrastar e soltar, em `ui.c`.

**Busca.** O Executar (Alt+F2) indexa o initramfs uma vez, cerca de 290
itens. O `/tmp` é relido a cada abertura.

O Manual embute `docs/manual/*.md` e `docs/PINCEL.md`, gerados em
`build/manual.c` por `tools/gerar_manual.py`.

## Memória

- `aloca.c` substitui o malloc da libc: blocos pequenos e médios vêm do
  heap do `brk`, com first-fit e fusão de vizinhos.
- Blocos de 256 KB ou mais usam `mmap` próprio, sempre devolvido
  inteiro.
- Isso evita o bug de `munmap` parcial do kernel (ver o relatório
  técnico) e deixa de consumir a arena compartilhada de 36 MB.
