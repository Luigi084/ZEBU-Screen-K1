# ZEBU Screen K1
#
#   make deps    télécharge LVGL et cJSON (versions figées)
#   make k1      binaire pour la Creality K1 (chaîne mips-gcc720-glibc229 de ballaswag dans le PATH)
#   make sim     version de test sur PC (fenêtre SDL2 si présente, sinon captures seulement)
#   make dist    archive d'installation pour une version publiée

LVGL_TAG  := v9.2.2
CJSON_TAG := v1.7.18
VERSION   := $(shell cat VERSION)
DEPS      := deps
LVGL      := $(DEPS)/lvgl
CJSON     := $(DEPS)/cJSON

APP_SRC   := $(wildcard src/*.c)
LVGL_SRC  := $(shell find $(LVGL)/src -name '*.c' 2>/dev/null)
ALL_SRC   := $(APP_SRC) $(LVGL_SRC) $(CJSON)/cJSON.c

COMMON    := -Isrc -I$(LVGL) -I$(CJSON) -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE \
             -DLV_INV_BUF_SIZE=128 -DAPP_VERSION=\"$(VERSION)\" -std=gnu11 \
             -Wall -Wno-unused-parameter -Wno-missing-field-initializers -Wno-unused-function \
             -MMD -MP

# ---- K1 : Ingenic X2000E, MIPS32r2, NaN 2008, glibc 2.29 ; binaire statique, rien à installer
CROSS     ?= mips-linux-gnu-
K1_CFLAGS := $(COMMON) -DZEBU_K1 -DZEBU_TARGET=1 -D_FILE_OFFSET_BITS=64 -EL -march=mips32r2 -mnan=2008 -O2 \
             -ffunction-sections -fdata-sections -fno-strict-aliasing
K1_LDFLAGS:= -EL -static -Wl,--gc-sections -lm -lpthread
K1_OBJ    := $(patsubst %.c,build/k1/%.o,$(ALL_SRC))

# ---- PC
SDL       := $(shell pkg-config --exists sdl2 2>/dev/null && echo 1 || echo 0)
SIM_CFLAGS:= $(COMMON) -O2 -g -DZEBU_SDL=$(SDL) $(if $(filter 1,$(SDL)),$(shell pkg-config --cflags sdl2))
SIM_LDFLAGS:= -lm -lpthread $(if $(filter 1,$(SDL)),$(shell pkg-config --libs sdl2))
SIM_OBJ   := $(patsubst %.c,build/sim/%.o,$(ALL_SRC))

.PHONY: all k1 sim dist deps clean

all: sim

deps: $(LVGL)/lvgl.h $(CJSON)/cJSON.c

$(LVGL)/lvgl.h:
	git clone --depth 1 -b $(LVGL_TAG) https://github.com/lvgl/lvgl.git $(LVGL)

$(CJSON)/cJSON.c:
	git clone --depth 1 -b $(CJSON_TAG) https://github.com/DaveGamble/cJSON.git $(CJSON)

k1: build/zebu-screen

build/zebu-screen: $(K1_OBJ)
	$(CROSS)gcc -o $@ $^ $(K1_LDFLAGS)
	$(CROSS)strip $@
	@ls -l $@

build/k1/%.o: %.c src/lv_conf.h VERSION
	@mkdir -p $(dir $@)
	@$(CROSS)gcc $(K1_CFLAGS) -c $< -o $@

sim: build/zebu-screen-sim

build/zebu-screen-sim: $(SIM_OBJ)
	gcc -o $@ $^ $(SIM_LDFLAGS)

build/sim/%.o: %.c src/lv_conf.h VERSION
	@mkdir -p $(dir $@)
	@gcc $(SIM_CFLAGS) -c $< -o $@

# archive d'installation : programme, polices, thèmes, langues, scripts
dist: build/zebu-screen
	rm -rf build/dist && mkdir -p build/dist/zebu-screen
	cp build/zebu-screen VERSION LICENSE build/dist/zebu-screen/
	cp -r assets themes lang scripts install.sh build/dist/zebu-screen/
	tar -C build/dist -czf build/zebu-screen-k1.tar.gz zebu-screen
	cd build && sha256sum zebu-screen-k1.tar.gz > zebu-screen-k1.tar.gz.sha256
	@ls -l build/zebu-screen-k1.tar.gz

clean:
	rm -rf build

# un en-tête modifié refait tous les fichiers qui l'incluent
-include $(K1_OBJ:.o=.d) $(SIM_OBJ:.o=.d)
