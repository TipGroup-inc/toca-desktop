# Integração com o TipOS

Estes patches valem para o `TipGroup-inc/TipOS-staging` no commit
`b0688b0`. Nada foi enviado ao repositório original: aplicar é decisão
do time do TipOS. O fluxo do `CONTRIBUTING.md` exige PR com 2
aprovações e alinhamento em PRs com muitos arquivos.

| Arquivo | Conteúdo |
|---|---|
| `kernel-correcoes.patch` | Cinco correções no OvsbK, descritas abaixo |
| `overlay-toca.patch` | `/bin/toca` e `/bin/toca-notifica` no initramfs, comando `tocastart` com tela de boot no tipsh, `/etc/init` chamando `tocastart`, `grub.cfg` corrigido |
| `tipos-toca.patch` | Os dois juntos |
| `PEDIDO-DE-MERGE.md` | Texto pronto do PR para quem tem acesso ao GitHub do TipGroup |

## Correções no kernel OvsbK

1. **FPU/SSE por processo** (`process.rs`).
   - Problema: nada salvava XMM0–15 e MXCSR na troca de contexto.
   - Mudança: área FXSAVE no PCB, com `fxsave64` e `fxrstor64` no
     escalonador. Processo novo recebe FCW `0x037F` e MXCSR `0x1F80`.
2. **Envelhecimento do MLFQ: 1000 ms → 20 ms** (`process.rs`).
   - Problema: processos que só esperam E/S subiam ao nível 0, e o X,
     que gasta CPU, ficava até 1 s parado. O socket rendia ~130 KB/s.
   - Resultado: enviar o papel de parede (3 MB) caiu de 23,3 s para
     0,19 s.
3. **`munmap` parcial** (`anon.rs`, `syscall.rs`).
   - Problema: o bloco da arena era liberado inteiro mesmo quando o
     `munmap` cobria só a parte da frente, e memória em uso voltava
     para outra alocação.
   - Mudança: o bloco guarda o tamanho pedido e só é liberado se o
     `munmap` cobrir esse tamanho. Um unmap parcial é ignorado e
     devolvido no `exit`.
4. **Socket de 32 KB** (`socket.rs`, `syscall.rs`).
   - Mudança: buffer por endpoint e E/S por chamada passam de 4 KB para
     32 KB.
   - O `Endpoint` deixou de ser `Copy` e ganhou `reset()`, para nunca
     montar uma cópia de 32 KB na pilha de kernel de 8 KB.
   - Custo: ~1,8 MB a mais de `.bss`.

5. **`reboot(2)`** (`compat/linux/syscalls.rs`).
   - Antes: a syscall era ignorada.
   - Agora: aceita os números mágicos do Linux. `POWER_OFF` faz ACPI
     soft-off nas portas 0x604 (QEMU), 0xB004 (Bochs) e 0x4004
     (VirtualBox). `RESTART` faz reset pelo 8042 e, se ele falhar,
     triple fault.

Fora do kernel:
- `grub.cfg` passa a usar comentários com `#` (os `/* */` davam erro de
  sintaxe no boot).
- O tipsh ganha a tela de boot (`shell/splash.h`, gerado por
  `tools/gerar_splash.py`).

As cinco foram testadas juntas com o Xfbdev, o st, o Toca e o teste
`tests/qemu_interacao.py`: nenhuma exceção de CPU nem panic no serial.
O desktop antigo (`xstart`: fvwm + st) continua disponível no tipsh.

## Como aplicar e testar

```bash
cd TipOS-staging
git checkout -b desktop/toca
git apply ../toca-desktop/integracao/tipos-toca.patch
cd ../toca-desktop && make tipos      # copia toca.elf e toca-notifica.elf para o overlay
cd ../TipOS-staging && make all       # kernel + ISO
python3 ../toca-desktop/tests/qemu_interacao.py TipOS.iso /tmp/toca-teste
```

O Makefile do TipOS não aceita espaços no caminho. Por isso, clone os
dois repositórios num diretório sem espaços (ex.: `~/tipos/`).
