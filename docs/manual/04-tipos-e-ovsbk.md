# O TipOS e o kernel OvsbK

O TipOS usa o kernel OvsbK, escrito em Rust. Ele roda programas Linux
estáticos (musl) por uma camada de compatibilidade. Por isso o uname
mostra "Linux": é a ABI, não o kernel.

## Como os programas rodam
- **Memória:** há um único espaço de endereços (sem CR3 por processo).
  Cada programa vive num endereço fixo.
- **Uma cópia por programa:** dois st ao mesmo tempo se sobrescreveriam.
  O Toca avisa em vez de deixar.
- **fork:** funciona como um vfork. O filho divide a memória com o pai
  até o execve.
- **Relógio:** sem RTC, o relógio conta desde o boot.
- **Áudio, disco e rede:** ainda não há drivers.
