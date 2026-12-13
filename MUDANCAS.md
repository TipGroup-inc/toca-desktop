# Histórico de mudanças

## 0.2.0 — 13/12/2026

### Novo
- **11 apps nativos:** Arquivos, Notas (com notas fixadas na área de
  trabalho), Calculadora (básica, científica e programador), Relógio
  (cronômetro e temporizador), Paint, Imagens, Hex, Archive (tar/gzip),
  Logs, Dispositivos e Manual (documentação offline).
- **Busca:** o Executar (Alt+F2) também acha arquivos e abre cada um no app
  associado.
- **Pincel:**
  - kit de widgets (`ui.c`), diálogos e abrir/salvar;
  - área de transferência, arrastar e soltar, associação de extensões;
  - `fs.c`, `zip.c` (DEFLATE/gzip) e `img.c` (PNG/PNM/BMP).
- Menu do Pytin com abas Favoritos e Aplicativos (por categoria).
- `/bin/toca-sonda`: diagnóstico reproduzível do TipOS, também usado pelo
  app Logs.
- Kernel (branch `kernel/tmpfs-diretorios`):
  - `getdents` de `/etc` e `/tmp`;
  - subpastas no `/tmp`;
  - `rename`, `renameat2`, `rmdir`, `unlinkat(AT_REMOVEDIR)`.
- 12 ícones novos.

### Corrigido
- Diálogo aberto por outro diálogo não aparecia na tela.
- Renomear perdia a primeira tecla (agora o texto vem selecionado).
- `toca notifica` virou o binário `toca-notifica`. Com o `fork`
  compartilhado do OvsbK, o modo antigo sobrescrevia o desktop.

### Testes
- `tests/qemu_apps.py` e `tests/qemu_apps2.py` rodam os apps no TipOS real.
- 61 verificações no host (antes eram 41).

## 0.1.1 — 12/12/2026

### Corrigido
- **Crash do Toca ao abrir o menu do Pytin** (GPF em `0x3a08bafa`, reportado
  rodando o TipOS). O recorte SHAPE do menu gerava 11 retângulos num vetor
  de 9 e estourava a pilha. O Toca agora compila com
  `-fstack-protector-strong`.
- GRUB: os comentários `/* */` do `grub.cfg` davam "syntax error" no boot.

### Novo
- Diálogo **"Até logo!"** (menu do Pytin → Desligar…, ou Ctrl+Alt+Del):
  desligar, reiniciar ou recarregar o Toca.
- Kernel: `reboot(2)` implementado no OvsbK (ACPI soft-off e reset pelo
  8042), que antes era ignorado.
- **Tela de boot** com o Pytin e barra de progresso, desenhada pelo tipsh
  enquanto o X sobe; o Toca a mantém até o papel de parede entrar.
- `rodar-tipos.sh`: QEMU com `zoom-to-fit`, para o painel não ficar
  escondido em telas de 1366×768.
- Ícone "reiniciar".

## 0.1.0 — 12/12/2026

Primeira versão, testada no TipOS (kernel OvsbK) no QEMU.

### Toca
- Cliente do protocolo X11 escrito do zero (`src/xp.c`), sem libX11.
- Biblioteca visual "pincel": ARGB pré-multiplicado, antialias,
  degradês, sombra gaussiana e texto Noto Sans.
- Gerenciador de janelas com:
  - molduras arredondadas (SHAPE) e barra de título com ícone e botões;
  - foco por clique;
  - mover, redimensionar, maximizar e minimizar;
  - menu da janela e áreas de trabalho.
- Painel: botão do Pytin, atalhos, barra de tarefas, paginador, sino e
  relógio.
- Menu do Pytin: faixa lateral (KDE 3) e cabeçalho com descrições
  (Kickoff, KDE 4).
- Notificações em balão, com histórico e o comando `toca-notifica`.
- Apps internos: Central de Configurações, Monitor do sistema,
  Executar (Alt+F2) e Sobre.
- Papel de parede procedural (Aurora, Entardecer na Toca, Grade de
  código) e ícones na mesa.
- Pseudo-transparência (estilo KDE 3) e sombra da janela em foco.
- Lançador que respeita os limites do OvsbK: `fork` do tipo vfork e uma
  cópia por binário ET_EXEC.
- Alocador de memória próprio (`src/aloca.c`).
- Ícones coloridos próprios e o Pytin colorido a partir do traço
  original.

### Correções durante o desenvolvimento
- O GPF em `memcpy` vinha do malloc do Zig (munmap parcial) combinado
  com o `munmap` do OvsbK, que liberava o bloco inteiro: o Toca ganhou
  um alocador próprio e o kernel foi corrigido.
- Sombras e menus ARGB saíam opacos (sem compositor): troca para
  pseudo-transparência.
- O modo `toca notifica` dentro do `/bin/toca` derrubava o desktop (a
  segunda cópia sobrescrevia a primeira): virou o binário
  `toca-notifica`, e o lançador se recusa a abrir `/bin/toca` de novo.
- O duplo clique agora usa o carimbo de tempo do evento X.
- Janela interna fechada era destruída duas vezes: o `Interno` passou a
  ser liberado num lugar só.

### TipOS (patches em `integracao/`)
- OvsbK: estado FPU/SSE por processo; envelhecimento do MLFQ de 20 ms;
  `munmap` parcial ignorado; buffers de socket de 32 KB.
- tipsh: comando `tocastart`; `/etc/init` sobe o Toca.
