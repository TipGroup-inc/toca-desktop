# Pedido de merge para o TipOS-staging (texto pronto)

Quem tiver acesso ao GitHub do TipGroup pode abrir este PR. Os patches
estão em `integracao/tipos-toca-experimental.patch` (aplicam limpo no commit
`c85b528`). Branch sugerido: `core-memoria/<número-do-card>-toca-desktop`.
O card no board ainda precisa ser criado pelo time.

Antes de abrir, volte o `/etc/init` do patch para `xstart`: o binário do
Toca (`*.elf`) é ignorado pelo git, e sem ele o `tocastart` não tem o que
rodar. Assim o boot padrão continua igual.

---

## Título

feat: Toca Desktop + correções no OvsbK (FPU/SSE, escalonador, munmap, socket, reboot) ~~ desktop novo, kyun

## Descrição

Integra o **Toca Desktop** (https://gitlab.com/teoviscasillas/toca-desktop),
ambiente gráfico nativo do TipOS, e corrige bugs do OvsbK que apareceram
durante o desenvolvimento. O boot padrão continua no `xstart` (fvwm + st):
o Toca sobe com o comando `tocastart` do tipsh.

### Correções no kernel (squad core-memória)
1. **FPU/SSE por processo** (`process.rs`). Nada salvava XMM0–15 e
   MXCSR na troca de contexto. Agora o PCB guarda a área FXSAVE, com
   `fxsave64` e `fxrstor64` no escalonador.
2. **Envelhecimento do MLFQ: 1000 → 20 ms** (`process.rs`). Quem só
   espera E/S subia ao nível 0, e o X ficava até 1 s parado. Enviar uma
   imagem de 3 MB pelo socket caiu de **23,3 s para 0,19 s**.
3. **`munmap` parcial** (`anon.rs`, `syscall.rs`). O bloco da arena era
   liberado inteiro mesmo com `len` menor que ele, e memória em uso era
   reentregue a outra alocação. Agora o bloco guarda o tamanho pedido e
   só é liberado se o `munmap` cobrir tudo.
4. **Socket de 32 KB** (`socket.rs`, `syscall.rs`). O buffer por
   endpoint e a E/S por chamada passam de 4 para 32 KB. O `Endpoint`
   ganhou `reset()` para nunca montar uma cópia grande na pilha de
   kernel de 8 KB.
5. **`reboot(2)`** (`compat/linux/syscalls.rs`). Antes era ignorado.
   Agora faz ACPI soft-off (portas 0x604, 0xB004 e 0x4004) e reset pelo
   8042.

### Outros
- `grub.cfg`: comentários `/* */` viraram `#`. Eles davam
  "syntax error" a cada boot.
- tipsh: comando `tocastart` com tela de boot (Pytin + barra de
  progresso, `shell/splash.h`). `/bin/toca` e `/bin/toca-notifica` vão
  para o initramfs quando o overlay tem os ELFs (`make tipos` no repo do
  Toca). Sem eles, o build cai no stub, como os outros arquivos do
  overlay.

### Como foi testado
- `make kernel` e `make all` geram a ISO. 11 arquivos mudados.
- QEMU (`-m 1024M -vga std`), boot padrão (`xstart`): fvwm + st sobem,
  sem `EXC vec` nem panic no serial.
- Com o Toca: o teste de interação `tests/qemu_interacao.py` do repo do
  Toca passa em 19+ passos, incluindo desligar a VM pelo menu. Detalhes
  em `docs/RELATORIO-TECNICO.md` do Toca.

### Checklist
- [ ] Card no board (ainda não existe; criar e linkar)
- [x] Commits `feat:`/`fix:`
- [x] Compila e testado no QEMU
- [x] Menos de 20 arquivos
- [x] Nenhum arquivo deletado
- [ ] 2 approvals
