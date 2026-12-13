# Especificação das mudanças no TipOS

Base: `TipGroup-inc/TipOS-staging`, commit `c85b528` (v0.7.6.0, kernel
OvsbK). O diff completo está em `integracao/tipos-toca-experimental.patch` (aplica
limpo com `git apply`).

**Resumo:** 10 arquivos alterados e 1 novo (`userland-tipos/shell/splash.h`,
gerado), +286 / −17 linhas, sem contar o `splash.h`. Nenhum arquivo foi apagado e nenhuma
interface existente foi removida. O `xstart` (fvwm + st) continua
funcionando e foi testado depois das mudanças.

| # | Arquivo | Linhas | O que muda |
|---|---|---|---|
| K1 | `OvsbK/src/kernel/process.rs` | +45 −1 | Estado FPU/SSE por processo; envelhecimento do MLFQ |
| K2 | `OvsbK/src/kernel/anon.rs` | +47 | `munmap` só libera o bloco se cobrir o tamanho pedido |
| K3 | `OvsbK/src/kernel/syscall.rs` | +15 −3 | `munmap` usa K2; leitura/escrita de socket até 32 KB |
| K4 | `OvsbK/src/kernel/socket.rs` | +29 −7 | Buffer de socket 4 → 32 KB; `Endpoint::reset()` |
| K5 | `OvsbK/src/compat/linux/syscalls.rs` | +43 −1 | `reboot(2)` implementado (desligar/reiniciar) |
| B1 | `OvsbK/iso/boot/grub/grub.cfg` | +3 −2 | Comentários `/* */` → `#` |
| B2 | `OvsbK/build.rs` | +8 −1 | Procura `toca.elf` e `toca-notifica.elf` no overlay |
| B3 | `OvsbK/src/kernel/initramfs.rs` | +15 | `/bin/toca` e `/bin/toca-notifica` no initramfs |
| U1 | `userland-tipos/shell/main.c` | +80 −1 | Comando `tocastart` e tela de boot |
| U2 | `userland-tipos/shell/splash.h` | novo (+4161, gerado) | Imagens da tela de boot (gerado) |
| U3 | `userland-tipos/etc-init` | +1 −1 | `xstart` → `tocastart` (**só local; o PR proposto não muda isto**) |

---

## K1 — `process.rs`: FPU/SSE por processo + envelhecimento

### K1.a Estado FPU/SSE
**Antes:** a troca de contexto (`scheduler()` → `context_switch`) salvava
só os registradores inteiros. Não havia `fxsave`/`fxrstor` no kernel
inteiro. Os XMM0–15, o MXCSR e o x87 eram **compartilhados entre todos os
processos**. Como o escalonador é preemptivo (PIT), um processo podia
perder os XMM no meio de um `memcpy` do musl.

**Depois:**
- `struct PCB` ganha dois campos:
  - `fpu: [u8; 528]`: área FXSAVE de 512 bytes, alinhada em 16 em runtime
    (por isso 528);
  - `fpu_ok: bool`.
- Funções novas:
  - `fpu_area(pcb)` devolve o endereço alinhado em 16;
  - `fpu_save(pcb)` executa `fxsave64 [área]` e marca `fpu_ok = true`;
  - `fpu_restore(pcb)` executa `fxrstor64 [área]` se `fpu_ok`. Senão,
    usa o estado padrão: `fninit` + `ldmxcsr 0x1F80` (FCW 0x037F, todas
    as exceções SSE mascaradas).
- Em `scheduler()`, logo após o `save_linux_frame` / `restore_linux_frame`
  que já existia:
  ```rust
  fpu_save(cur_pcb);
  fpu_restore(next);
  ```
- O PCB é criado com `alloc_zeroed`, então processo novo e filho de
  `fork` começam com `fpu_ok = false`, ou seja, com o estado padrão.
  Isso é seguro: pela ABI SysV, todos os XMM são caller-saved.
- O kernel (`x86_64-unknown-none`) não usa SSE, então o estado restaurado
  chega intacto ao ring 3.

**Custo:** 528 bytes por PCB e um `fxsave` + `fxrstor` por troca.

### K1.b Envelhecimento do MLFQ
**Antes:** `const SCHED_AGING_MS: u64 = 1000;`
**Depois:** `const SCHED_AGING_MS: u64 = 20;`

**Por quê:**
- Processos que só esperam E/S (giram em `read`/`poll` chamando
  `scheduler()`) rodam menos de ¼ do quantum e **sobem** ao nível 0.
- O X, ao processar um PutImage grande, gasta o quantum e **desce**.
- Com os que esperam sempre no nível 0, o X só voltava a rodar pelo
  envelhecimento, ou seja, até 1 s parado.

**Medição** (envio de 3 MB do cliente ao Xfbdev pelo socket UNIX):

| Configuração | Tempo |
|---|---|
| Antes | 23 268 ms |
| Com 20 ms | 482 ms |
| Com 20 ms + K4 | 188 ms |

**Tentativa descartada:** marcar quem espera E/S como prioridade mínima
deixou os threads de kernel (`init_thread`, `child_thread`, em laço)
passarem na frente de todos, e o boot travou. Por isso ficou só a
constante.

---

## K2 — `anon.rs`: `munmap` parcial

**Antes:** `do_munmap(addr, _len)` chamava `anon::free(addr)`, que
liberava o bloco da tabela **que começa em `addr`, ignorando `len`**.

**Bug:** um `munmap` parcial da frente de um mapeamento liberava o bloco
inteiro. Alocadores que mapeiam a mais e devolvem pedaços para alinhar
fazem isso; o `SmpAllocator`/`PageAllocator` do Zig é um exemplo. A
parte ainda em uso voltava para a arena e era entregue a outro `mmap`:
duas alocações sobrepostas. O bug foi achado com watchpoint de hardware
(gdb + QEMU): a escrita de uma tabela de floats caía em cima de uma
struct viva.

**Depois:**
- `struct Block` ganha `req: usize`, o tamanho pedido no último alloc
  (um bloco reusado pode ser maior que o pedido). Ele é preenchido nos
  dois caminhos de `alloc_inner` (reuso e bump) e zerado no
  inicializador estático.
- Funções novas:
  - `free_range(addr, len)`: só libera, decrementando `refs`, se
    `align_up(len, 4096) >= req`. Senão devolve `false` e não toca no
    bloco;
  - `block_covered(addr, len)`: `true` se `len` cobre o bloco usado em
    `addr`, ou se não há bloco usado ali.
- `anon::free(addr)` continua igual para os outros usos.

**Efeito colateral aceito:** um `munmap` parcial agora vaza aquele bloco
até o `exit`, quando o bitset do PCB devolve tudo. Isso é melhor que
corromper memória de outro processo.

---

## K3 — `syscall.rs`

1. **`do_munmap(addr, len)`** (antes `_len`, ignorado):
   ```rust
   if crate::anon::index_of(addr).is_some() && !crate::anon::block_covered(addr, len) {
       return 0;                       // parcial: ignorado (ver K2)
   }
   unsafe { process::mem_untrack(process::current_pcb_pub(), addr) };
   let _ = crate::anon::free_range(addr, len);
   ```
   O `mem_untrack` só acontece quando o bloco é realmente liberado.
2. **`do_write`, caminho de socket/pty:**
   `min(count, 4096)` → `min(count, crate::socket::SOCK_IO_MAX)`.
3. **`do_read`, caminho de socket/pty:** recalcula
   `max = min(count, SOCK_IO_MAX)` e valida o intervalo com
   `user_range_ok(buf_addr, max)` antes do laço. Antes o limite era o
   `max` de 4096 do início da função. `read_from_raw` copia direto para o
   buffer do usuário, sem cópia na pilha de kernel.

---

## K4 — `socket.rs`: buffer de 32 KB

- `const BUF_SIZE: usize = 4096;` → `32768`.
- `pub const SOCK_IO_MAX: usize = BUF_SIZE - 1;`, usado em K3.
- `struct Endpoint` **deixa de ser `#[derive(Clone, Copy)]`**. Com
  `buf: [u8; 32768]`, uma cópia por valor (`*ep = Endpoint::empty()`)
  podia montar um temporário de 32 KB na pilha de kernel de 8 KB.
- Novo `Endpoint::reset(&mut self)`: zera os campos (used, refs,
  listener, path, path_len, peer, head, tail, pending, pending_count) sem
  tocar em `buf`, porque com head == tail o conteúdo não importa.
  Substitui as 4 atribuições `= Endpoint::empty()` (em `create`,
  `destroy` e duas em `connect`).
- O estático passa a ser
  `Mutex::new([const { Endpoint::empty() }; MAX_ENDPOINTS])`.

**Custo:** 64 × 28 KB ≈ 1,8 MB a mais de `.bss`. A ISO continua bootando
com `-m 1024M`.

---

## K5 — `compat/linux/syscalls.rs`: `reboot(2)`

**Antes:** `169 => 0, // reboot (ignorado — sem permissao)`.
**Depois:** `169 => linux_reboot(a1, a2, a3)`.

| Verificação / comando | Ação |
|---|---|
| `magic1 == 0xfee1dead` e `magic2` ∈ {672274793, 85072278, 369367448, 537993216} | senão `-EINVAL` |
| `POWER_OFF (0x4321FEDC)` ou `HALT (0xCDEF0123)` | `outw 0x604, 0x2000` (QEMU), `outw 0xB004, 0x2000` (Bochs), `outw 0x4004, 0x3400` (VirtualBox), depois `cli; hlt` em laço |
| `RESTART (0x01234567)` | `outb 0x64, 0xFE` (reset do 8042); se não reiniciar, `lidt` com IDT vazia + `int3` (triple fault) |
| outro comando | `-EINVAL` |

Não há checagem de `CAP_SYS_BOOT`: o TipOS é monousuário. Testado no
QEMU, onde `POWER_OFF` encerra a VM.

---

## K6 — `tmpfs.rs` e `syscalls.rs`: diretórios no `/tmp` (etapa 2)

Branch `kernel/tmpfs-diretorios`, em 2 commits (+244 linhas). Patch:
`integracao/por-branch/kernel-tmpfs-diretorios.patch`.

**Problemas.** Achados pela `toca-sonda`:

- `getdents64` de `/etc` e `/tmp` voltava vazio;
- `rename` e `rmdir` não existiam;
- `opendir` numa subpasta do `/tmp` dava `ENOTDIR`.

**Mudanças em `tmpfs.rs`:**

- subpastas do `/tmp` viram `Dir(64 + i)`;
- funções novas:
  - `tmp_dir_index` e `tmp_dir_name`;
  - `tmp_entradas`, que lista arquivos e pastas sob um prefixo;
  - `tmp_rename`, que leva junto o conteúdo de uma pasta;
  - `tmp_rmdir`, que recusa pasta não vazia com `ENOTEMPTY`.

**Mudanças em `syscalls.rs`:**

- `getdents64` de `/etc` e do `/tmp`, com subpastas;
- `openat` devolve `FD_DIR` para pastas do `/tmp`;
- syscalls novas:
  - `rename` (82);
  - `renameat` e `renameat2` (264/316, `dirfd = AT_FDCWD`);
  - `rmdir` (84);
  - `unlinkat` com `AT_REMOVEDIR`.
- Erros:
  - rename entre o `/tmp` e o resto dá `EXDEV`;
  - fora do `/tmp` dá `EROFS`.

**Limites que não mudaram.** No tmpfs, 16 entradas de até 64 KB cada.

**Verificação.** A sonda passa em todos os casos de arquivo, inclusive
`rmdir_nao_vazio_recusa`, `rename_pasta_leva_conteudo` e
`rename_para_fora_recusa`. O app Arquivos cria, renomeia e move dentro
do `/tmp` (`tests/qemu_apps.py`).

## B1 — `grub.cfg`
O GRUB só aceita `#` como comentário. As duas linhas `/* ... */` viraram
comentários `#`. Antes apareciam 4 linhas de `error: syntax error` a cada
boot.

## B2/B3 — `build.rs` e `initramfs.rs`
- **`build.rs`:** `pick_file` procura `userland-tipos/build/toca.elf` e
  `toca-notifica.elf`. Se não existirem, gera um stub vazio, como já faz
  com os outros arquivos do overlay. Exporta `TIPOS_TOCA` e
  `TIPOS_TOCA_NOTIFICA` e adiciona `rerun-if-changed`.
- **`initramfs.rs`:** três entradas `InitFile`:
  - `/bin/toca` (`include_bytes!(env!("TIPOS_TOCA"))`);
  - `/bin/toca-notifica`;
  - `/bin/toca-sonda` (etapa 2).

  Os binários são ET_EXEC estáticos musl em `0x28000000`, `0x2A000000` e
  `0x2B000000`, faixas livres no mapa atual. A faixa `0x2B`–`0x2F` fica
  reservada ao Toca. O port do fvwm3 usa `0x21000000`–`0x27FFFFFF`.

## U1/U2 — tipsh
- **Comando novo `tocastart`:** mesma sessão órfã do `xstart`. Sobe o
  Xfbdev (sem `-retro`), espera, e sobe `/bin/toca` com `x_envp`.
  Durante a espera desenha a tela de boot.
- **Funções novas:**
  - `splash_blit(px, w, h, x, y)`;
  - `splash_desenha()`: fundo `0x101a33`, Pytin 176 px, "TipOS",
    "iniciando o Toca Desktop…";
  - `splash_progresso(passo, total)`: barra de 240×6 px.
- O `sleep_yield(5000)` virou 20 × `sleep_yield(250)`, avançando a barra
  e redesenhando a tela nos passos 3, 7, 12, 17 e 20, porque o Xfbdev
  limpa o fb ao subir.
- **`help`** agora lista `tocastart` e `xstart`.
- **`splash.h`** (≈ 460 KB de fonte, ≈ 125 KB no binário) é gerado por
  `toca-desktop/tools/gerar_splash.py`: pixels já compostos sobre o
  fundo, sem alfa.

---

## Como foi verificado

| Teste | Resultado |
|---|---|
| `make all` (kernel + ISO) com e sem os ELFs do Toca no overlay | compila; sem os ELFs, `/bin/toca` vira stub |
| Boot padrão `xstart` com K1–K5 | fvwm + FvwmPager + st sobem; sem `EXC vec` nem panic |
| `tests/qemu_interacao.py` (repo do Toca), mouse e teclado pelo monitor do QEMU | 13 verificações OK em 19 passos de interação, incluindo desligar a VM por `reboot(2)` |
| Testes do host do Toca (`make testes`) | 49/49 |
| `git apply --check` num clone limpo de `c85b528` | aplica sem conflito |
