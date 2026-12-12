# Roadmap do Toca Desktop

## 0.1 — primeira versão (feito)
- [x] Cliente X11 próprio, gerenciador de janelas, painel, menu do Pytin
- [x] Áreas de trabalho (até 4) com paginador e atalhos
- [x] Notificações (balões, histórico, `toca-notifica`)
- [x] Central de Configurações, Monitor do sistema, Executar, Sobre
- [x] Pseudo-transparência e sombra da janela em foco
- [x] Correções no OvsbK: FPU/SSE, escalonador, `munmap` parcial, socket
- [x] Testes no host e teste de interação no TipOS real (QEMU)

## 0.2 — depende só do Toca
- [ ] Gerenciador de arquivos simples do initramfs e do `/tmp` (somente leitura fora do `/tmp`)
- [ ] Alternador visual no Alt+Tab, com miniaturas
- [ ] Redimensionar pelas bordas com prévia (contorno) em vez de ao vivo
- [ ] Teclado: layout ABNT2 e diálogo de mapa de teclas
- [ ] Mais temas de papel de parede e opção de imagem PNG
- [ ] Bandeja do sistema (XEmbed) para clientes X de terceiros

## 0.3 — depende do TipOS
- [ ] **Espaço de memória por processo (CR3):** permitiria várias cópias do
      st e terminal com abas. Hoje é a maior limitação para o desktop.
- [ ] **Driver de disco:** preferências persistentes (hoje ficam no `/tmp`)
- [ ] **RTC:** relógio com hora real (hoje conta desde o boot)
- [ ] **Compositor:** transparência e sombras reais via Composite + RENDER
      (o Xfbdev já anuncia as extensões)
- [ ] Desligar e reiniciar pelo menu (precisa de uma syscall de energia)

## Ideias
- Painel na vertical (KDE 3 "Kicker" lateral)
- Widgets na mesa (relógio grande, monitor de memória), como os plasmoids do KDE 4
- Integração com a JVM (HotSpot) que está sendo portada para o TipOS
