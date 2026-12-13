# Toca Desktop

O **Toca** é o ambiente gráfico nativo do **TipOS** (kernel OvsbK). Foi
escrito do zero para o sistema, com inspiração visual no KDE 3 e no
KDE 4. Não é um fork do Plasma, não é um tema e não usa bibliotecas
do KDE. O mascote é o **Pytin**, uma caixa de ferramentas com orelhas
de coelho, e "toca" é a casa do coelho.

![Toca Desktop no TipOS](docs/capturas/desktop.png)

## O que tem

| Componente | O que faz |
|---|---|
| **Gerenciador de janelas** | Molduras com cantos arredondados (SHAPE), barra de título em degradê com ícone e botões, foco por clique, mover pela barra ou com Alt+arrastar, redimensionar pelas bordas, maximizar com duplo clique, minimizar, menu da janela |
| **Painel** | Botão do Pytin, atalhos rápidos, barra de tarefas, paginador das áreas de trabalho com miniaturas, sino de notificações e relógio |
| **Menu de aplicativos** | Faixa lateral vertical (KDE 3) com cabeçalho e descrições (Kickoff, KDE 4); navegação por teclado |
| **Áreas de trabalho** | Até 4. Troca pelo paginador, por Ctrl+F1…F4, Ctrl+Alt+←/→ e pela rodinha; mover janelas pelo menu da janela |
| **Notificações** | Balões translúcidos que somem sozinhos e histórico no sino. Outros programas usam `toca-notifica "Título" "Texto"` |
| **Central de Configurações** | Cor de destaque, papel de parede, transparência, número de áreas, notificações, relógio e informações do sistema |
| **Apps nativos** | Arquivos, Notas, Calculadora, Relógio, Paint, Imagens, Hex, Archive, Logs, Dispositivos, Manual, Monitor do sistema, Sobre o TipOS |
| **Busca** | Alt+F2 (estilo KRunner): acha apps e arquivos e abre cada arquivo no app certo |
| **Energia** | Diálogo "Até logo!": desligar e reiniciar de verdade (via `reboot(2)` no OvsbK) ou recarregar o Toca |
| **Tela de boot** | Pytin, marca e barra de progresso desenhados pelo tipsh enquanto o X sobe |
| **Biblioteca visual (pincel)** | Antialias, degradês, sombras gaussianas, texto Noto Sans, ícones coloridos próprios |
| **Efeitos** | Pseudo-transparência (estilo KDE 3) em menus, painel e notificações; sombra suave na janela em foco; brilho no hover; esmaecimento das notificações |

| | |
|---|---|
| ![Menu do Pytin](docs/capturas/menu.png) | ![Central de Configurações](docs/capturas/central.png) |
| ![Executar comando](docs/capturas/executar.png) | ![Monitor do sistema](docs/capturas/monitor.png) |
| ![Tela de boot](docs/capturas/tela-de-boot.png) | ![Desligar](docs/capturas/desligar.png) |

### Apps (0.2.0)

| | |
|---|---|
| ![Arquivos](docs/capturas/apps/arquivos.png) | ![Paint](docs/capturas/apps/paint.png) |
| ![Busca de arquivos](docs/capturas/apps/busca.png) | ![Archive](docs/capturas/apps/archive.png) |
| ![Calculadora](docs/capturas/apps/calculadora.png) | ![Hex](docs/capturas/apps/hex.png) |
| ![Logs com diagnóstico](docs/capturas/apps/logs.png) | ![Dispositivos](docs/capturas/apps/dispositivos.png) |
| ![Manual](docs/capturas/apps/manual.png) | ![Vários apps abertos](docs/capturas/apps/todos-abertos.png) |

Todas as capturas são do TipOS real, rodando no QEMU (ver
`tests/qemu_interacao.py`, `tests/qemu_apps.py` e `tests/qemu_apps2.py`).

**Gravação:** no TipOS só o `/tmp` grava (em RAM, 16 arquivos de até
64 KB), e tudo some no próximo boot. Os apps avisam quando um arquivo não
cabe. Detalhes, bugs e testes estão em
[docs/RELATORIO-ETAPA-2.md](docs/RELATORIO-ETAPA-2.md). A API para criar
apps está em [docs/PINCEL.md](docs/PINCEL.md).

## Atalhos

| Tecla | Ação |
|---|---|
| Alt+F1, Ctrl+Esc, Super | Menu do Pytin |
| Alt+F2 | Executar comando |
| Alt+Tab | Próxima janela |
| Alt+F4 | Fechar janela |
| Ctrl+F1 … F4 | Ir para a área 1…4 |
| Ctrl+Alt+← / → | Área anterior / próxima |
| Ctrl+Alt+T | Terminal |
| Ctrl+Alt+Del | Desligar, reiniciar ou recarregar o Toca |

## Compilar e testar

Instruções completas em [docs/COMPILAR.md](docs/COMPILAR.md). Resumo:

```bash
make                 # build/toca (ELF64 ET_EXEC, musl estático, 0x28000000)
make testes          # testes automatizados no host
make tipos           # copia para ../TipOS-staging/userland-tipos/build/toca.elf
```

No TipOS, o comando `tocastart` do tipsh sobe o Xfbdev e o Toca. O
`/etc/init` do overlay já chama `tocastart`.

Para rodar no QEMU numa janela que cabe em telas de 768 linhas (sem
esconder o painel), use `./rodar-tipos.sh`. Para tela cheia, use
`./rodar-tipos.sh --tela-cheia`.

## Como funciona

- **Protocolo X11 próprio (`src/xp.c`):** o TipOS não tem libX11 para
  musl, então o Toca fala o protocolo direto pelo socket UNIX do Xfbdev.
- **Tudo num processo:** no OvsbK não há espaço de memória por processo
  e o `fork` divide o heap com o pai. Por isso o gerenciador de janelas,
  o painel, o menu, as notificações e os apps internos rodam juntos.
- **Uma cópia por binário:** dois `st` ao mesmo tempo se sobrescreveriam
  na memória. O lançador controla isso e avisa com uma notificação.

Detalhes em [docs/ARQUITETURA.md](docs/ARQUITETURA.md). A investigação
do TipOS, com as limitações e os bugs de kernel encontrados e
corrigidos, está em
[docs/RELATORIO-TECNICO.md](docs/RELATORIO-TECNICO.md).

## Mudanças no TipOS

O Toca precisou de correções no kernel OvsbK: salvar FPU/SSE na troca
de contexto, envelhecimento do escalonador, `munmap` parcial, buffers
de socket e `reboot(2)` para desligar e reiniciar. Também corrigi os
comentários do `grub.cfg`, que davam erro de sintaxe no boot. Elas estão em `integracao/` como patch para o
`TipOS-staging`. A especificação arquivo por arquivo (antes, depois,
por quê e como foi testado) está em
[docs/ESPECIFICACAO-MUDANCAS-TIPOS.md](docs/ESPECIFICACAO-MUDANCAS-TIPOS.md). Nada foi enviado ao
repositório original.

## Licenças

- Código do Toca: MIT (ver `LICENSE`).
- Noto Sans: SIL Open Font License 1.1 (`licencas/NotoSans-OFL.txt`),
  rasterizada no build.
- Ícones: desenhados pelo próprio `tools/gerar_assets.py`; fazem parte
  do projeto.
- Pytin: mascote do TipOS (TipGroup). O traço original está em
  `assets/pytin-traco.png`, e a versão colorida é gerada por
  `tools/colorir_pytin.py`.
