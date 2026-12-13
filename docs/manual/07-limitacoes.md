# Limitações conhecidas

- **/tmp:** 16 arquivos de 64 KB; some no boot.
- **Instâncias:** uma cópia por programa ET_EXEC (sem CR3 por processo).
- **Relógio:** sem RTC, conta desde o boot.
- **Logs do kernel:** só na porta serial. Não há klogctl nem /dev/kmsg.
- **Hardware:** sem áudio, disco, rede ou USB.
- **Transparência:** é pseudo-transparência; o Xfbdev não compõe
  janelas ARGB.
- **Processo único:** os apps do Toca rodam no processo do Toca. Um
  travamento num app derruba o desktop.
- **PNG:** sem PNG entrelaçado e sem 16 bits por canal.
- **Archive:** só tar e gzip; zip e xz ficam para depois.
