#!/bin/sh
# Roda o TipOS com o Toca no QEMU numa janela que cabe em telas pequenas.
#   ./rodar-tipos.sh             janela redimensionável (a imagem se ajusta)
#   ./rodar-tipos.sh --tela-cheia
# zoom-to-fit: o QEMU escala os 1024x768 do TipOS para o tamanho da janela,
# então o painel do Toca não fica escondido embaixo em telas de 768 linhas.
ISO="${ISO:-$HOME/tipos/TipOS-staging/TipOS.iso}"
EXTRA=""
[ "$1" = "--tela-cheia" ] && EXTRA="-full-screen"
exec qemu-system-x86_64 -boot order=d -cdrom "$ISO" -m 1024M -vga std \
    -display gtk,zoom-to-fit=on $EXTRA -serial stdio
