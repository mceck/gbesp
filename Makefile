
$(shell mkdir -p build)
# make run DEFINES=-DFAST_FORWARD_SPEED=8
CFLAGS=-Wall -Wextra -O2 $(DEFINES) $(shell pkg-config --cflags raylib)
LIBS=$(shell pkg-config --libs raylib)


build/bintoh: tools/bintoh.c
	$(CC) $(CFLAGS) -o $@ $^ $(LIBS)

rom: build/bintoh
	./build/bintoh dmg-acid2.gb rom1.h

build/gbesp: src/main.c $(wildcard src/platform/raylib/*.c)
	$(CC) $(CFLAGS) -o $@ $^ $(LIBS)

run: build/gbesp
	touch src/main.c && ./build/gbesp

# Web: make run-wasm
RAYLIB_WEB = build/raylib-6.0_webassembly
WEB_LDFLAGS = -sUSE_GLFW=3 -sINITIAL_MEMORY=64MB -sASYNCIFY -sASYNCIFY_IGNORE_INDIRECT \
	-sFORCE_FILESYSTEM -lidbfs.js --shell-file src/platform/raylib/shell.html

$(RAYLIB_WEB):
	curl -fL https://github.com/raysan5/raylib/releases/download/6.0/$(@F).zip -o $@.zip
	unzip -q $@.zip -d build && rm $@.zip

build/web/index.html: src/main.c $(wildcard src/*.h src/platform/raylib/*) src/platform/raylib/shell.html | $(RAYLIB_WEB)
	mkdir -p $(@D)
	emcc -Wall -Wextra -O3 -DSCALE=2 $(DEFINES) -I$(RAYLIB_WEB)/include -o $@ $(filter %.c,$^) \
		$(RAYLIB_WEB)/lib/libraylib.web.a $(WEB_LDFLAGS)

.PHONY: wasm run-wasm
wasm: build/web/index.html
run-wasm: wasm
	npx serve build/web

# ESP32: make esp32-flash-monitor ROM="roms/gioco.gb"
ROM ?= roms/dmg-acid2.gb
IDF = . ~/esp/v5.5.*/esp-idf/export.sh && idf.py -C src/platform/esp32 -B build/esp32 \
	-D SDKCONFIG="$(CURDIR)/build/esp32/sdkconfig" -D ROM="$(CURDIR)/$(ROM)"

.PHONY: esp32-build esp32-flash esp32-monitor esp32-flash-monitor
esp32-build:
	$(IDF) build
esp32-flash:
	$(IDF) flash
esp32-monitor:
	$(IDF) monitor
esp32-flash-monitor:
	$(IDF) flash monitor
