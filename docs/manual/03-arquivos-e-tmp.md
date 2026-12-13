# Arquivos e o /tmp

O TipOS roda inteiro da memória (initramfs). Por isso:

- **Só o /tmp aceita gravação.** Lá ficam as suas notas, os desenhos e
  as extrações.
- **O /tmp tem até 16 arquivos, de no máximo 64 KB cada.** Os apps
  avisam quando algo não cabe.
- **O /tmp some no próximo boot.** O kernel ainda não tem driver de
  disco.
- **Pastas fora do /tmp são somente leitura:** /bin, /etc, /share,
  /home/user e outras.

## Dicas
- Um desenho de 400×300 no Paint vira um PNG compactado de poucos KB.
- O Archive extrai as fontes .pcf.gz de /share/fonts/X11/misc. Algumas
  passam de 64 KB, e o app conta quais não couberam.
