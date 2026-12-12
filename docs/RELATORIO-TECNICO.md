# Relatório técnico — investigação do TipOS para o Toca Desktop

Data: 12/12/2026. Repositório analisado: `TipGroup-inc/TipOS-staging`,
commit `b0688b0` (merge do PR #86, "kernel-rust-ovsbk"), versão
`v0.7.6.0`. Tudo o que está aqui foi conferido compilando e rodando o
sistema no QEMU. Este relatório não se baseia só nos documentos.

## 1. Ambiente de verificação

| Item | Versão |
|---|---|
| Host | Manjaro Linux, kernel 6.18 |
| QEMU | 11.1.3 (`qemu-system-x86_64`, TCG, sem KVM) |
| Rust | 1.100.1, alvo `x86_64-unknown-none` (rustup, só na pasta pessoal) |
| Zig (`zig cc`) | 0.17.1, alvo `x86_64-linux-musl` |
| Repositório irmão | `Bugs-Appettit-inc/OvsbOs` (userland, X11, fontes, XKB) |

Comando de boot usado nos testes: `qemu-system-x86_64 -boot order=d
-cdrom TipOS.iso -m 1024M -vga std -serial file:… -display none`, com
o monitor do QEMU num socket para capturas de tela (`screendump`) e
para entrada de mouse e teclado (`mouse_move`, `mouse_button`,
`sendkey`).

## 2. O que o pedido descrevia e o que o repositório tem

- **Kernel:** o pedido fala em "kernel OvsbMk". O OvsbMk (C + ASM + Zig)
  foi **removido do repositório** no commit `b965107` ("remove o kernel
  legado OvsbMk"). O kernel atual é o **OvsbK, em Rust** (`no_std`). A
  pessoa que pediu confirmou que o trabalho deve usar o OvsbK.
- **Documentos:** `AGENTS.md` não existe na raiz. `docs/KERNEL.md` e
  `docs/XORG-XKB-CAÇADA.md` estão em `docs/processos/`. O `KERNEL.md`
  documenta o OvsbMk (histórico).
- **Repositórios irmãos:** `disp`, `term` e `disp-wm`, citados no
  `CONTRIBUTING.md`, não são públicos. O OvsbOs, necessário para o
  initramfs, está em outra organização (`Bugs-Appettit-inc`).
- **Build da Ohime (OpenDrive, "TipOS build"):** o `kernel.elf` dentro
  da `TipOS.iso` baixada tem **cabeçalhos de seção corrompidos**
  (`readelf` lê lixo) e o boot dá triple fault em `0x6801050`, logo
  depois de ligar a paginação. O erro aparece em qualquer combinação de
  RAM e vídeo. Esse `kernel.elf` é 360 bytes menor que o compilado do
  repositório. O `disk.img` (ext2) não é lido pelo OvsbK, que não tem
  driver de disco. Recomendação: pedir à Ohime o SHA-256 da ISO e
  confirmar se o arquivo não se corrompeu no upload.

## 3. Análise por componente

### 3.1 Kernel OvsbK (Rust)
- **Boot:** GRUB2 com Multiboot2. `boot.asm` entra em long mode com PML4
  de identidade (1 GiB, páginas de 2 MiB). O kernel fica em `0x06800000`
  e o initramfs vai embutido no ELF (`include_bytes!`, ~37 MB).
- **Espaço de endereçamento único:** não há CR3 por processo. Todo
  programa é ET_EXEC num endereço fixo (st `0x20000000`, fvwm
  `0x32000000`, tipsh `0x03000000`…). Vaddrs acima da RAM são mapeados
  sob demanda para frames baixos (`frames.rs`).
- **Memória:**
  - arena anônima de 36 MiB em `0x04400000` para `mmap` e memfd;
  - `brk` de até 4 MiB por processo;
  - pilhas de usuário em slots de 64 KiB (`0x04000000`) e pilhas de
    kernel de 8 KiB.
- **Processos:**
  - `fork` copia só a pilha: dados e heap são **compartilhados** com o
    pai, como num `vfork`;
  - `execve` troca a imagem;
  - `waitpid` com WNOHANG funciona;
  - o escalonador é MLFQ de 3 níveis (quanta de 10, 20 e 40 ms), com
    preempção pelo PIT.

### 3.2 Chamadas de sistema
- **Nativas:** `int 0x80`, convenção XNU (rax = número, rdi/rsi/rdx/r10/
  r8/r9). São 37 chamadas (tabela no `README.md` do TipOS).
- **Compatibilidade Linux:** instrução `syscall` (LSTAR) com tradução de
  números em `compat/linux/syscalls.rs`. O frame da syscall é global e
  salvo por processo na troca de contexto. `uname` responde
  `Linux 6.6.0-orra`: é a ABI de compatibilidade, não um kernel Linux.

### 3.3 Libc própria e musl
- `src/userland/libc`: libc freestanding da userland antiga (stdio,
  stdlib com `malloc` bump de 64 KB, string, TUI). Ela gera Mach-O pelo
  pipeline legado e só faz sentido com o OvsbMk.
- O desktop atual usa **musl estático**. ET_DYN/static-PIE tem slots com
  refcount, mas os binários do desktop são ET_EXEC.

### 3.4 ELF e Mach-O
- O OvsbK carrega ELF64 (`compat/linux/elf.rs`).
- O carregador **Mach-O** (`mach_o.c`, `dyld.c`) era do OvsbMk e saiu
  junto com ele. Não há suporte a Mach-O no kernel atual.

### 3.5 Xorg e XKB
- Servidor: **Xfbdev** (kdrive), X.Org release `11906000`, musl estático.
  As extensões anunciadas incluem SHAPE, Composite, RENDER, DAMAGE,
  XFIXES, RANDR, MIT-SHM e BIG-REQUESTS.
- `docs/processos/XORG-XKB-CAÇADA.md` registra como o teclado foi
  destravado: keymap XKB pré-compilado, patches binários no servidor,
  correções de `readv`, demand paging e fd tables.
- O `xkbcomp` roda via `popen` quando o X sobe.

### 3.6 Framebuffer e Virtio GPU
- VESA/Bochs DISPI 1024×768×32 via Multiboot2, exposto em `/dev/fb0`
  (o Xfbdev faz `mmap` dele).
- Há um driver virtio-gpu e um DRM mínimo. Com `-vga std`, o log mostra
  `[VG] no device`; o caminho testado é o VESA.

### 3.7 OWT, disp-wm e infraestrutura gráfica antiga
- O **OWT** (widget toolkit) e o **disp-wm** (compositor Mach-O com as
  syscalls 200–205) eram da era OvsbMk. O código deles **não está** no
  repositório público, e as syscalls `disp_*` não existem no OvsbK. Não
  dá para reaproveitá-los.
- O desktop que funcionava ao clonar era: Xfbdev → fvwm 2.6.9 (paleta
  NsCDE) → st 0.9.2, com FvwmIconMan, FvwmPager e xwallpaper.

### 3.8 Terminal e aplicativos existentes
- **st 0.9.2:** funciona com pty. Ele **não define `WM_NAME`** (o fvwm
  mostrava "Untitled").
- **BusyBox:** sh, vi, ls etc.
- **Outros:** emulador de Game Boy (`gb`, desenha direto no `/dev/fb0`),
  xinfo, xevtest, xfocus, xwallpaper e openbox (este crasha ao
  gerenciar o st, segundo o próprio tipsh).

## 4. Limitações encontradas (com evidência)

| # | Limitação | Evidência | Situação |
|---|---|---|---|
| 1 | **FPU/SSE não era salvo** na troca de contexto (nenhum `fxsave`) | código de `process.rs` | **corrigido** (patch 1) |
| 2 | **MLFQ deixava o X parado até 1 s** atrás de processos que só esperam E/S. O socket rendia ~130 KB/s | papel de parede: cálculo 0,86 s, **envio 23,3 s** | **corrigido** (patch 2): envio 0,19 s |
| 3 | **`munmap` parcial liberava o bloco inteiro** da arena; memória em uso era entregue de novo | GPF no Toca; watchpoint de hardware no gdb mostrou duas alocações sobrepostas | **corrigido** no kernel (patch 3) e evitado no Toca (alocador próprio) |
| 4 | Buffer de socket de 4 KB e E/S de socket limitada a 4 KB por chamada | medido junto com o item 2 | **ampliado** para 32 KB (patch 4) |
| 5 | Sem CR3 por processo: **só uma cópia de cada binário ET_EXEC** roda por vez (dois `st` se sobrescrevem) | `fork`/`execve` em `process.rs` e `elf.rs` | contornado: o Toca controla instâncias e avisa |
| 6 | `fork` compartilha dados e heap | `fork_current` | contornado: o filho só chama `execve`/`exit` por syscalls cruas |
| 7 | Sem driver de disco: só `/tmp` aceita escrita (16 arquivos de até 64 KB) e some no boot | `tmpfs.rs` | preferências do Toca em `/tmp/toca.conf` |
| 8 | Sem RTC: `time()` conta desde o boot | `syscalls.rs`, nº 201 | relógio mostra "desde o boot" |
| 9 | Janelas ARGB não são misturadas (não há compositor rodando) | sombra ARGB saiu como um bloco preto | pseudo-transparência (estilo KDE 3) |
| 10 | O st não define título | fvwm mostrava "Untitled" | título vem do app lançado (`_NET_WM_PID`) |
| 12 | `reboot(2)` era ignorado: não havia como desligar pelo desktop | `syscalls.rs`, nº 169 | **implementado** (patch 5) |
| 13 | `grub.cfg` com comentários `/* */` dava "syntax error" a cada boot | captura do boot | **corrigido** |
| 11 | Rodar de novo um binário que já está rodando destrói a cópia em execução | um modo `toca notifica` dentro do `/bin/toca` derrubou o desktop no teste | `toca-notifica` virou binário à parte (`0x3B800000`) e o lançador recusa `/bin/toca` |

### Detalhes dos bugs de kernel

**Bug 1 — FPU/SSE.** Nada salvava XMM0–15 e MXCSR entre processos.
Como o escalonador é preemptivo, qualquer programa que use SSE (o
`memcpy` do musl usa) pode ter registradores trocados no meio de uma
cópia. Correção: área FXSAVE de 512 bytes por PCB, com `fxsave64` e
`fxrstor64` no escalonador. Processo novo recebe FCW `0x037F` e MXCSR
`0x1F80`.

**Bug 2 — escalonador.** Um processo que gira esperando dado "roda
pouco" e **sobe** ao nível 0. O X, que processa imagens grandes, gasta
o quantum, **desce** de nível e só voltava pelo envelhecimento de 1 s.
Tentei antes marcar quem espera E/S como prioridade mínima, mas isso
deixou threads de kernel em laço passarem na frente de todos (o
desktop parava). A correção que ficou é mínima: envelhecimento de
**20 ms** em vez de 1000 ms.

**Bug 3 — `munmap` parcial.** `anon::free(addr)` liberava o bloco que
começa em `addr` qualquer que fosse o `len`. Alocadores que mapeiam a
mais e devolvem a parte da frente (o malloc do Zig, `SmpAllocator`/
`PageAllocator`) liberavam assim memória ainda em uso, que voltava para
a arena e era reentregue. No Toca isso apareceu como um `struct Sup`
sobrescrito pelos floats da sombra gaussiana; um watchpoint de hardware
no gdb pegou a escrita. Correção: o bloco guarda o tamanho pedido e o
`munmap` só libera se cobrir tudo. Um unmap parcial é ignorado e volta
no `exit`.

## 5. Decisões de arquitetura do Toca

- **Cliente X11 próprio (`src/xp.c`), sem libX11.** O TipOS não tem
  libX11 para musl e o protocolo usado pelo desktop é pequeno: cerca de
  50 pedidos.
- **Gerenciador de janelas no mesmo processo** que painel, menu,
  notificações e apps internos. Como só uma cópia de cada binário roda
  por vez e o `fork` é do tipo vfork, um único processo é mais seguro e
  gasta menos memória da arena.
- **Biblioteca visual própria (`src/pincel.c`):** ARGB pré-multiplicado,
  antialias, sombra gaussiana analítica (produto de `erf`) e texto com
  atlas rasterizado da Noto Sans.
- **Pseudo-transparência:** antes de mapear menus, notificações e
  sombras, o Toca captura (GetImage) o que está embaixo e mistura no
  cliente.
- **Alocador próprio (`src/aloca.c`):** heap via `brk`, que no OvsbK
  fica logo depois da imagem e fora da arena compartilhada. `mmap` só
  para blocos grandes, sempre devolvidos inteiros.
- **Endereço fixo `0x3A000000`:** ET_EXEC numa faixa livre do mapa do
  TipOS.

## 6. Verificações feitas

- **Build:** `make all` do TipOS-staging no host gera `TipOS.iso`. O
  overlay recebe `toca.elf` com `make tipos` no repositório do Toca.
- **Testes do host (`make testes`):** 49 verificações, 0 falhas. Cobrem
  cores, desenho, texto, codificação do protocolo, configuração e
  estresse do alocador (blocos vivos não se sobrepõem).
- **Teste de interação no TipOS real (`tests/qemu_interacao.py`):**
  1. boot até "desktop no ar" e terminal gerenciado;
  2. menu do Pytin;
  3. Executar (Alt+F2) com sugestões, abrindo o Monitor;
  4. duplo clique no ícone da mesa abrindo a Central;
  5. seções da Central;
  6. notificação de teste;
  7. troca da cor de destaque;
  8. maximizar e restaurar com duplo clique no título;
  9. arrastar a janela;
  10. fechar pelo botão;
  11. `toca-notifica` digitado no terminal;
  12. Ctrl+F2 e Ctrl+F1 (áreas de trabalho);
  13. menu de contexto da mesa;
  14. Sobre;
  15. Alt+Tab;
  16. tela de boot;
  17. Ctrl+Alt+Del e Desligar, que desliga a VM de verdade.

  O teste também confere o serial: nenhuma exceção de CPU nem panic.
  As capturas ficam em `docs/capturas/`.
- **Tempos medidos no QEMU (TCG):** o desktop fica pronto ~2,5 s depois
  de conectar ao X. O papel de parede leva ~1,1 s (cálculo ~0,9 s, envio
  ~0,2 s).
