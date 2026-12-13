# Toca Desktop — ambiente gráfico do TipOS
#
#   make            gera build/toca (ELF64 ET_EXEC, musl estático, base fixa)
#   make testes     compila e roda os testes automatizados no host
#   make tipos      copia o binário para o overlay do TipOS (TIPOS=...)
#   make limpa
#
# O OvsbK não tem CR3 por processo: cada binário vive num endereço fixo
# do espaço único. O Toca usa 0x28000000, livre no mapa do TipOS
# (desde 13/12/2026: os slots ET_DYN ocupam 0x36000000-0x3E000000)
# (st 0x20000000, fvwm 0x32000000, FvwmPager até ~0x354908e0).

CC      := zig cc
ALVO    := -target x86_64-linux-musl
BASE    := 0x28000000
CFLAGS  := -O2 -fstack-protector-strong -std=c11 -D_GNU_SOURCE -Wall -Wextra -Wno-unused-parameter -Isrc -Ibuild
LDFLAGS := -static -fno-pie -no-pie -Wl,--image-base=$(BASE) -Wl,--build-id=none -s
FONTES_NOTO ?= /usr/share/fonts/noto
TIPOS   ?= ../TipOS-staging

SRC := src/main.c src/xp.c src/pincel.c src/tela.c src/wm.c src/painel.c src/menu.c \
       src/notif.c src/apps.c src/fundo.c src/conf.c src/aloca.c src/ui.c src/fs.c src/assoc.c src/zip.c src/img.c \
       $(wildcard src/apps/*.c) build/assets.c build/manual.c

.PHONY: all testes tipos limpa

all: build/toca build/toca-notifica build/toca-sonda

build/assets.c: tools/gerar_assets.py assets/pytin.png
	python3 -I tools/gerar_assets.py $(FONTES_NOTO) build/assets.c

assets/pytin.png: assets/pytin-traco.png tools/colorir_pytin.py
	python3 -I tools/colorir_pytin.py assets/pytin-traco.png assets/pytin.png

build/manual.c: tools/gerar_manual.py docs/manual/*.md docs/PINCEL.md
	python3 -I tools/gerar_manual.py . build/manual.c

build/toca: $(SRC) src/*.h src/apps/*.c build/assets.c build/manual.c
	$(CC) $(ALVO) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC) -lm
	@readelf -h $@ | grep -q EXEC && echo "build/toca: ET_EXEC em $(BASE)"

# toca-notifica: binário à parte, com base própria (ver src/notifica.c)
build/toca-notifica: src/notifica.c src/xp.c src/aloca.c src/xp.h
	$(CC) $(ALVO) $(CFLAGS) -static -fno-pie -no-pie -Wl,--image-base=0x2A000000 -Wl,--build-id=none -s \
		-o $@ src/notifica.c src/xp.c src/aloca.c

# toca-sonda: mede o que o TipOS oferece (tests/sonda.c), base 0x2B000000
build/toca-sonda: tests/sonda.c
	$(CC) $(ALVO) $(CFLAGS) -static -fno-pie -no-pie -Wl,--image-base=0x2B000000 -Wl,--build-id=none -s \
		-o $@ tests/sonda.c

# Testes no host: pincel, codificação do protocolo, configuração.
build/testes: tests/testes.c tests/stubs.c src/pincel.c src/xp.c src/conf.c src/aloca.c src/ui.c src/fs.c src/zip.c build/assets.c src/*.h
	$(CC) $(ALVO) $(CFLAGS) -static -Itests -o $@ tests/testes.c tests/stubs.c src/pincel.c src/xp.c src/conf.c src/aloca.c src/ui.c src/fs.c src/zip.c build/assets.c -lm

testes: build/testes
	./build/testes

tipos: build/toca build/toca-notifica build/toca-sonda
	mkdir -p $(TIPOS)/userland-tipos/build
	cp build/toca $(TIPOS)/userland-tipos/build/toca.elf
	cp build/toca-notifica $(TIPOS)/userland-tipos/build/toca-notifica.elf
	cp build/toca-sonda $(TIPOS)/userland-tipos/build/toca-sonda.elf

limpa:
	rm -rf build
