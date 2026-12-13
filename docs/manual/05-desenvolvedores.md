# Para desenvolvedores

## Compilar
- **Toca:** `make`, que precisa de zig e python3 com Pillow.
- **Testes do host:** `make testes`.
- **Copiar para o TipOS:** `make tipos TIPOS=../TipOS-staging`; depois,
  no TipOS, `make all`.
- **Rodar:** ./rodar-tipos.sh.

## Testar no TipOS real
- `python3 tests/qemu_interacao.py TipOS.iso /tmp/saida` testa o
  desktop.
- `python3 tests/qemu_apps.py TipOS.iso /tmp/saida` testa os apps.
- **Sonda:** a toca-sonda mede o kernel. Rode pelo Toca Logs, na aba
  Diagnóstico.

## Onde fica cada coisa
- **src/:** núcleo (janelas, painel, menu e a biblioteca Pincel).
- **src/apps/:** um arquivo por app.
- **docs/:** arquitetura, Pincel e relatórios. O manual vem de
  docs/manual.
