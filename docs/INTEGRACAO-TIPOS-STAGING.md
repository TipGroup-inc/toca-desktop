# Integração no TipOS-staging (2026-12-15)

Este documento registra como o Toca foi integrado na árvore
`TipOS-staging` do TipGroup-inc. O material de `integracao/` foi escrito
contra o commit `c85b528` do upstream; a árvore atual já divergiu bastante
(futex, arena anônima, ABI nativa do HotSpot, replanejamento de memória),
então a integração foi feita à mão.

## O que já está na árvore

- `userland-tipos/build/toca.elf`, `toca-notifica.elf`, `toca-sonda.elf`
  gerados por `make` aqui e copiados com `make tipos`.
- `OvsbK/build.rs` e `OvsbK/src/kernel/initramfs.rs` embutem
  `/bin/toca`, `/bin/toca-notifica` e `/bin/toca-sonda`.
- `tocastart` em `userland-tipos/shell/main.c` (mesma sessão
  intermediária do `xstart`) e a tela de boot em
  `userland-tipos/shell/splash.h`, gerada por `tools/gerar_splash.py`.
- O `xstart` continua sendo o desktop padrão; o Toca sobe quando o
  `/etc/init` chama `tocastart`.

## Ambiente de build

- `zig` (o `Makefile` usa `zig cc`).
- Pillow **com FreeType** (`_imagingft`): o Pillow do sistema pode não ter;
  um wheel em `pip install --user` resolve.
- Noto Sans (`NotoSans-Regular.ttf`, `NotoSans-Bold.ttf`), passada por
  `FONTES_NOTO=/caminho`.
- O `Makefile` chama `python3 -I`, que **ignora** o site-packages do
  usuário; se o Pillow com FreeType estiver só no `--user`, rode
  `python3 tools/gerar_assets.py $FONTES_NOTO build/assets.c` na mão.

## Endereços

`toca` 0x28000000, `toca-notifica` 0x2A000000, `toca-sonda` 0x2B000000.
A região de frames do kernel do TipOS começa em 0x2C000000 para não
sobrepor esses binários; se a base mudar, atualize
`frames::add_region` em `OvsbK/src/kernel/main.rs`.

## Patches de kernel aplicados no TipOS-staging

- `kernel-fpu-sse-por-processo`
- `kernel-mlfq-envelhecimento-20ms`
- `kernel-munmap-parcial`
- `kernel-reboot`

Ainda pendentes: `kernel-socket-32k` (desempenho; precisa do
`Endpoint::reset()` junto) e `kernel-tmpfs-diretorios` (app Arquivos,
gravação em subdiretórios, `rename`/`rmdir`).
