# Como compilar o Toca e testar no TipOS

## Dependências do host

| Ferramenta | Para quê |
|---|---|
| `zig` 0.13+ (`zig cc`) | compilar o Toca como ELF musl estático |
| `python3` + Pillow | gerar fontes, ícones e o Pytin colorido (`tools/`) |
| Noto Sans (`NotoSans-Regular.ttf`, `NotoSans-Bold.ttf`) | atlas de fontes; caminho em `FONTES_NOTO` |
| Rust (rustup, alvo `x86_64-unknown-none`), `nasm`, `grub-mkrescue`, `xorriso` | compilar o TipOS |
| `qemu-system-x86_64` | rodar e testar |

## Toca

```bash
make                                   # build/toca e build/toca-notifica
make FONTES_NOTO=/caminho/das/fontes   # se a Noto não estiver em /usr/share/fonts/noto
make testes                            # testes do host (pincel, protocolo, config, alocador)
```

O `build/toca` sai como ELF64 **ET_EXEC** em `0x28000000` e o
`build/toca-notifica` em `0x2A000000`. No OvsbK cada binário precisa de
um endereço fixo livre (ver `docs/RELATORIO-TECNICO.md`).

## TipOS com o Toca

```bash
mkdir -p ~/tipos && cd ~/tipos         # caminho SEM espaços (o Makefile do TipOS quebra)
git clone https://github.com/TipGroup-inc/TipOS-staging.git
git clone https://github.com/Bugs-Appettit-inc/OvsbOs.git      # userland, X11, fontes, XKB
git clone <este repositório> toca-desktop
cd TipOS-staging && git apply ../toca-desktop/integracao/tipos-toca-experimental.patch
cd ../toca-desktop && make tipos
cd ../TipOS-staging && make all
qemu-system-x86_64 -boot order=d -cdrom TipOS.iso -m 1024M -vga std -serial stdio
```

O `/etc/init` do overlay chama `tocastart`, então o TipOS boota direto
no Toca. No serial aparece `[toca] desktop no ar`.

Em telas de 768 linhas, a janela do QEMU não cabe e o painel do Toca
fica escondido. Use `./rodar-tipos.sh`, que liga o `zoom-to-fit`, ou
`./rodar-tipos.sh --tela-cheia`. No QEMU, Ctrl+Alt+G solta o mouse e
Ctrl+Alt+F alterna a tela cheia.

A tela de boot do tipsh vem de `tools/gerar_splash.py`:

```bash
python3 tools/gerar_splash.py /usr/share/fonts/noto ../TipOS-staging/userland-tipos/shell/splash.h
```

## Teste de interação (TipOS real)

```bash
python3 tests/qemu_interacao.py ../TipOS-staging/TipOS.iso /tmp/toca-teste
python3 tests/qemu_apps.py      ../TipOS-staging/TipOS.iso /tmp/toca-apps    # Arquivos, Notas, Calculadora, Relógio
python3 tests/qemu_apps2.py     ../TipOS-staging/TipOS.iso /tmp/toca-apps2   # Paint, Imagens, Archive, Hex, Logs, Dispositivos, Manual
```

O `make` também gera `build/manual.c` a partir de `docs/manual/*.md` e
`docs/PINCEL.md` (precisa de `python3`). O `make tipos` copia
`toca.elf`, `toca-notifica.elf` e `toca-sonda.elf`. Depois de copiar,
rode `touch OvsbK/build.rs` no TipOS, para o kernel reembutir os
binários.

O script boota a ISO, usa mouse e teclado pelo monitor do QEMU, salva
uma captura por passo e falha se o serial mostrar exceção de CPU,
panic ou se algum passo não acontecer. Leva uns 4 minutos no QEMU sem
KVM.
