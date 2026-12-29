CXX      ?= g++
CXXFLAGS ?= -O2 -g -Wall -Wextra
override CXXFLAGS += -std=c++17 -fPIC -fvisibility=hidden -fno-exceptions -fno-rtti -fvisibility-inlines-hidden
# VST3-Schnittstellen von Steinberg (MIT), Submodul: git submodule update --init
VST3     := third_party/vst3_pluginterfaces
VST3INC   = -I$(BUILD)/include
# Linker-Einstellungen aller Bibliotheken; die im Schema bringen ihre Exportliste mit (MAP_<N>).
SOFLAGS  := -pthread -shared -Wl,-z,defs -static-libstdc++ -static-libgcc -Wl,--exclude-libs,ALL
LDLIBS   += -ldl

BUILD ?= build

VST3SRC  := src/vst3.cpp src/vst3_dispatch.cpp src/vst3_host.cpp src/vst3_iids.cpp src/vst3_module.cpp src/vst3_params.cpp
NRAWSRC  := src/nraw_decode.cpp src/nraw_entropy.cpp src/nraw_color.cpp src/nraw_pool.cpp src/nraw_gpu.cpp
SOURCES := src/resolve_linux_vst.cpp src/log.cpp src/plugin_conf.cpp src/scale.cpp src/editor_size.cpp src/editor_frame.cpp src/scanner.cpp src/wine_dpi.cpp src/wine_reg.cpp src/process.cpp $(VST3SRC) src/aac.cpp src/aac_mov.cpp src/aac_render.cpp src/aac_encoder.cpp src/aac_export.cpp src/sound_mkv.cpp src/nev.cpp src/nraw.cpp src/nraw_probe.cpp src/nraw_watch.cpp src/x11.cpp src/drag.cpp src/ripple.cpp src/ripple_panel.cpp src/elf_file.cpp src/sites.cpp src/patch.cpp $(NRAWSRC) $(VST3)/base/funknown.cpp

# Programme ohne -fPIC (alles außer den Bibliotheken)
CXXFLAGS_BIN = $(filter-out -fPIC,$(CXXFLAGS))

# Ein Programm = eine Objektdatei je Quelle unter $(BUILD)/obj/<Name>/, jedes Programm mit
# eigenen Flags. Die Header-Abhängigkeiten schreibt der Compiler (-MMD -MP, .d neben dem .o).
# Je Programm <N>: SRC_<N> (Quellen), FLAGS_<N> (Compiler und Linker), LIBS_<N>, PIC_<N> (nicht
# leer: mit -fPIC, SOFLAGS und der Exportliste MAP_<N>), VST3_<N> (nicht leer: braucht build/include/pluginterfaces).
comma := ,

define PROGRAM
OBJ_$(1) := $$(patsubst %.cpp,$(BUILD)/obj/$(1)/%.o,$$(SRC_$(1)))
$$(OBJ_$(1)): $(BUILD)/obj/$(1)/%.o: %.cpp $$(if $$(VST3_$(1)),| $(BUILD)/include/pluginterfaces)
	@mkdir -p $$(dir $$@)
	$$(CXX) $$(if $$(PIC_$(1)),$$(CXXFLAGS),$$(CXXFLAGS_BIN)) $$(FLAGS_$(1)) -MMD -MP -c -o $$@ $$<
$(BUILD)/$(1): $$(OBJ_$(1)) $$(MAP_$(1))
	$$(CXX) $$(if $$(PIC_$(1)),$$(CXXFLAGS) $$(LDFLAGS) $$(SOFLAGS) -Wl$$(comma)--version-script=$$(MAP_$(1)),$$(CXXFLAGS_BIN)) $$(FLAGS_$(1)) -o $$@ $$(OBJ_$(1)) $$(LIBS_$(1))
-include $$(OBJ_$(1):.o=.d)
endef

# Die Tests von `make test`, in dieser Reihenfolge. Neuer Test: hier eintragen und
# tests/<Name>.cpp anlegen; weitere Quellen in EXTRA_<Name>, Sonderflags in FLAGS_<Name>.
TESTS := process-test sites-test patch-test wine-base-test editor-size-test plugin-conf-test vst3-params-test wine-restore-test wine-hold-test nraw-guard-test nraw-curves-test nraw-decision-test nraw-red-call-test nev-test aac-test aac-export-test sound-rule-test drag-pos-test vst3-state-test scale-test utf8-test vram-rule-test ripple-test
# Mit privaten Prüfdaten oder Resolves Bibliotheken, nicht in `make test`.
LOCAL_TESTS := nraw-test aac-encoder-test

EXTRA_process-test := src/process.cpp
# Ohne weggelassene Kopien, damit ein Zeiger in eine Kopie auffällt.
FLAGS_process-test := -fno-elide-constructors
EXTRA_scale-test := src/scale.cpp src/process.cpp src/log.cpp
LIBS_scale-test := -ldl
EXTRA_ripple-test := src/ripple_panel.cpp src/log.cpp
FLAGS_ripple-test := -pthread
EXTRA_sites-test := src/elf_file.cpp src/sites.cpp
EXTRA_patch-test := src/patch.cpp src/log.cpp src/elf_file.cpp src/sites.cpp
LIBS_sound-rule-test := -ldl
LIBS_patch-test := -ldl
EXTRA_aac-export-test := src/patch.cpp src/log.cpp src/elf_file.cpp src/sites.cpp
LIBS_aac-export-test := -ldl
EXTRA_aac-encoder-test := src/aac_encoder.cpp src/aac.cpp src/log.cpp src/process.cpp
LIBS_aac-encoder-test := -ldl
EXTRA_plugin-conf-test := src/plugin_conf.cpp
EXTRA_wine-hold-test := src/wine_dpi.cpp src/wine_reg.cpp src/plugin_conf.cpp src/scale.cpp src/process.cpp src/log.cpp
LIBS_wine-hold-test := -ldl
# Baut die VST3-Quellen wie vst3-classes.
EXTRA_vst3-params-test := $(VST3SRC) src/log.cpp $(VST3)/base/funknown.cpp
FLAGS_vst3-params-test := $(VST3INC)
LIBS_vst3-params-test := $(LDLIBS)
VST3_vst3-params-test := 1
EXTRA_nraw-guard-test := $(NRAWSRC) src/log.cpp src/process.cpp
FLAGS_nraw-guard-test := -pthread
LIBS_nraw-guard-test := $(LDLIBS)
FLAGS_nraw-curves-test := -Isrc
FLAGS_nraw-decision-test := -Isrc
FLAGS_nraw-red-call-test := -Isrc
EXTRA_nraw-test := $(NRAWSRC) src/log.cpp src/process.cpp
FLAGS_nraw-test := -pthread
LIBS_nraw-test := $(LDLIBS)

$(foreach t,$(TESTS) $(LOCAL_TESTS),$(eval SRC_$(t) := tests/$(t).cpp $(EXTRA_$(t))))

# N-RAW auf der GPU: eigene Bibliothek, nur mit nvcc zur Bauzeit (Kernel als PTX, compute_75 als
# Untergrenze: der Treiber übersetzt für die jeweilige Karte). Ohne nvcc entfällt sie, die
# Hauptbibliothek hängt nicht von CUDA ab.
NVCC      ?= /opt/cuda/bin/nvcc
CUDA_INC  ?= $(abspath $(dir $(NVCC))/../include)
CUDA_LIB  := $(BUILD)/libresolve-linux-vst-nraw-cuda.so
VRAM_LIB  := $(BUILD)/libresolve-linux-vst-vram.so
ifneq ($(wildcard $(NVCC)),)
CUDA_TARGET := $(CUDA_LIB)
else
CUDA_TARGET :=
$(info nvcc nicht gefunden ($(NVCC)): ohne N-RAW-GPU-Bibliothek)
endif

all: $(BUILD)/libresolve-linux-vst.so $(VRAM_LIB) $(BUILD)/vst3-classes $(BUILD)/resolve-check $(BUILD)/wine-dpi-restore $(CUDA_TARGET)

$(BUILD)/nraw_cuda.ptx: src/nraw_cuda.cu src/nraw_cuda_entropy.cuh src/nraw_gpu.h
	@mkdir -p $(BUILD)
	$(NVCC) -ptx -arch=compute_75 -std=c++17 -o $@ $<

$(CUDA_LIB): src/nraw_cuda.cpp $(BUILD)/nraw_cuda.ptx
	$(CXX) $(CXXFLAGS) -MMD -MP -I$(CUDA_INC) -DNRAW_PTX_PATH='"$(abspath $(BUILD)/nraw_cuda.ptx)"' $(SOFLAGS) -o $@ src/nraw_cuda.cpp -ldl

# Die Header binden sich als "pluginterfaces/..." ein: Verweis unter build/include.
$(BUILD)/include/pluginterfaces:
	@test -f $(VST3)/base/funknown.h || { echo "VST3-Schnittstellen fehlen: git submodule update --init" >&2; exit 1; }
	@mkdir -p $(BUILD)/include
	ln -sfn $(abspath $(VST3)) $@

# Die Hauptbibliothek: mit -fPIC, versteckten Symbolen und Exportliste.
SRC_libresolve-linux-vst.so := $(SOURCES)
FLAGS_libresolve-linux-vst.so := $(VST3INC) -pthread
LIBS_libresolve-linux-vst.so := $(LDLIBS)
PIC_libresolve-linux-vst.so := 1
VST3_libresolve-linux-vst.so := 1
MAP_libresolve-linux-vst.so := src/exports.map

# Die VRAM-Reserve: eigene Bibliothek mit eigener Exportliste (Grund in src/vram_reserve.cpp).
SRC_libresolve-linux-vst-vram.so := src/vram_reserve.cpp src/vram_encoder.cpp src/vram_ballast.cpp src/key_service.cpp src/patch.cpp src/elf_file.cpp src/sites.cpp src/log.cpp src/process.cpp
FLAGS_libresolve-linux-vst-vram.so := -pthread
LIBS_libresolve-linux-vst-vram.so := -ldl
PIC_libresolve-linux-vst-vram.so := 1
MAP_libresolve-linux-vst-vram.so := src/vram.map

SRC_vst3-classes := tools/vst3-classes.cpp $(VST3SRC) src/log.cpp $(VST3)/base/funknown.cpp
FLAGS_vst3-classes := $(VST3INC)
LIBS_vst3-classes := $(LDLIBS)
VST3_vst3-classes := 1

# Setzt die Wine-DPI nach Resolve zurück (vom Starter aufgerufen). Derselbe Wine-Aufruf wie die
# Bibliothek (src/wine_reg.cpp), ohne die Entscheidung in Resolve (src/wine_dpi.cpp).
SRC_wine-dpi-restore := tools/wine-dpi-restore.cpp src/wine_reg.cpp src/log.cpp
LIBS_wine-dpi-restore := $(LDLIBS)

# Prüft ohne Resolve, ob die Stellen für den Lader noch passen (resolve-linux-vst check).
SRC_resolve-check := tools/resolve-check.cpp src/elf_file.cpp src/sites.cpp

$(foreach p,libresolve-linux-vst.so libresolve-linux-vst-vram.so vst3-classes wine-dpi-restore resolve-check $(TESTS) $(LOCAL_TESTS),$(eval $(call PROGRAM,$(p))))

# Test des N-RAW-Decoders mit künstlichen Puffern (ohne Prüfdaten): nraw-curves-test,
# nraw-decision-test, nraw-guard-test. nraw-test: bitgenau gegen fastticolib-Mitschnitte
# (private Prüfdaten, nicht in `make test`).
$(BUILD)/nraw-test: $(CUDA_TARGET)

nraw-test: $(BUILD)/nraw-test
	$(BUILD)/nraw-test

# AAC-Encoder ohne Resolve, aber mit dessen libavutil (Ordner RESOLVE_LIBS).
RESOLVE_LIBS ?= /opt/resolve/libs
aac-encoder-test: $(BUILD)/aac-encoder-test aac
	LD_LIBRARY_PATH=$(RESOLVE_LIBS) RESOLVE_LINUX_VST_LOG=- RESOLVE_LINUX_VST_AAC=$(abspath $(AAC_LIB)) $(BUILD)/aac-encoder-test

# Ein Aufruf je Test; process-test und scale-test laufen zusätzlich unter den Namen, nach denen Resolve fragt.
define NEWLINE


endef
RUN_NAMES := resolve VstScanner editor-test
run_test = $(BUILD)/$(1)$(NEWLINE)$(if $(filter process-test scale-test,$(1)),@mkdir -p $(BUILD)/process-names$(NEWLINE)for name in $(RUN_NAMES); do cp $(BUILD)/$(1) $(BUILD)/process-names/$$name && $(BUILD)/process-names/$$name || exit 1; done$(NEWLINE))

test: $(addprefix $(BUILD)/,$(TESTS)) $(VRAM_LIB)
	$(foreach t,$(TESTS),$(call run_test,$(t)))tests/launcher-test.sh
	tests/vram-hook-test.sh
	tests/foreign-qt-test.sh
	tests/link-test.sh
	tests/categories-test.sh
	tests/scripts-test.sh

# Plugin-Test mit Waves über yabridge (nur lokal, sonst übersprungen).
plugin-test: all editor-test
	tests/wine-dpi.sh

# Ziehen zwischen zwei Bildschirmen mit Resolves Qt (nur lokal, sonst übersprungen). Das
# Testprogramm heißt resolve, sonst greift die Korrektur nicht (isResolveMain).
drag-test: $(BUILD)/libresolve-linux-vst.so
	tests/drag-screens.sh

$(BUILD)/drag-app/resolve: tests/drag-app.cpp
	@mkdir -p $(BUILD)/drag-app
	$(CXX) -O2 -Wall -Wextra -fPIC -o $@ $< $$(pkg-config --cflags --libs Qt5Widgets)

$(BUILD)/drag-app/drag-app.so: tests/drag-app.cpp
	@mkdir -p $(BUILD)/drag-app
	$(CXX) -O2 -Wall -Wextra -fPIC -shared -o $@ $< $$(pkg-config --cflags --libs Qt5Widgets)

$(BUILD)/drag-app/drag-host: tests/drag-host.cpp
	@mkdir -p $(BUILD)/drag-app
	$(CXX) -O2 -Wall -Wextra -o $@ $< -ldl

.PHONY: drag-test

# clean lässt den AAC-Decoder (FFmpeg-Build dauert) stehen, distclean nimmt alles.
clean:
	rm -f $(addprefix $(BUILD)/,libresolve-linux-vst.so vst3-classes resolve-check wine-dpi-restore nraw_cuda.ptx editor-test editor-test.d libresolve-linux-vst-nraw-cuda.d $(TESTS) $(LOCAL_TESTS)) $(CUDA_LIB) $(VRAM_LIB)
	rm -rf $(BUILD)/obj
	rm -rf $(BUILD)/drag-app
	rm -rf $(BUILD)/dist $(BUILD)/process-names

distclean:
	rm -rf $(BUILD)

.PHONY: all test nraw-test aac-encoder-test plugin-test clean distclean

PREFIX ?= $(HOME)/.local

install: all
	install -Dm755 $(BUILD)/libresolve-linux-vst.so $(PREFIX)/lib/resolve-linux-vst/libresolve-linux-vst.so
	install -Dm755 $(BUILD)/vst3-classes $(PREFIX)/lib/resolve-linux-vst/vst3-classes
	install -Dm755 $(BUILD)/resolve-check $(PREFIX)/lib/resolve-linux-vst/resolve-check
	install -Dm755 $(BUILD)/wine-dpi-restore $(PREFIX)/lib/resolve-linux-vst/wine-dpi-restore
	install -Dm755 $(VRAM_LIB) $(PREFIX)/lib/resolve-linux-vst/libresolve-linux-vst-vram.so
	install -Dm644 udev/70-tangent-ripple.rules $(PREFIX)/lib/resolve-linux-vst/70-tangent-ripple.rules
	if [ -f $(CUDA_LIB) ]; then install -Dm755 $(CUDA_LIB) $(PREFIX)/lib/resolve-linux-vst/libresolve-linux-vst-nraw-cuda.so; fi
	if [ -f $(AAC_LIB) ]; then install -Dm755 $(AAC_LIB) $(PREFIX)/lib/resolve-linux-vst/ffmpeg-aac/libavcodec.so.60; fi
	install -Dm755 resolve-linux-vst $(PREFIX)/bin/resolve-linux-vst
	install -Dm644 resolve-linux-vst.desktop $(PREFIX)/share/applications/resolve-linux-vst.desktop
	sed -i 's|^Exec=.*|Exec=$(PREFIX)/bin/resolve-linux-vst %u|' $(PREFIX)/share/applications/resolve-linux-vst.desktop
	install -Dm644 -t $(PREFIX)/share/doc/resolve-linux-vst README.md LICENSE THIRD-PARTY.md

uninstall:
	rm -rf $(PREFIX)/lib/resolve-linux-vst $(PREFIX)/share/doc/resolve-linux-vst
	rm -f $(PREFIX)/bin/resolve-linux-vst $(PREFIX)/share/applications/resolve-linux-vst.desktop

.PHONY: install uninstall

# Testprogramm: Editor eines Plugins wie in Resolve öffnen und aufnehmen (braucht X11, ffmpeg).
editor-test: $(BUILD)/editor-test

$(BUILD)/editor-test: tools/editor-test.cpp $(BUILD)/libresolve-linux-vst.so
	$(CXX) -O2 -Wall -Wextra -MMD -MP -o $@ $< -lX11 $$(pkg-config --cflags --libs glib-2.0) $(abspath $(BUILD)/libresolve-linux-vst.so) -Wl,-rpath,$(abspath $(BUILD))

.PHONY: editor-test

-include $(BUILD)/editor-test.d $(BUILD)/libresolve-linux-vst-nraw-cuda.d

# AAC- und Opus-Decoder (src/aac.cpp) und AAC-Encoder (src/aac_encoder.cpp): FFmpeg 6.0 wie in
# Resolve, nur libavcodec mit diesen dreien. Opus braucht libswresample, die Resolve nicht mitbringt: Sie kommt fest in dieselbe
# Datei (die geteilte wird vor dem zweiten Linken gelöscht, sonst nähme der Linker sie). Lädt die
# Quellen von ffmpeg.org, sonst vom BLFS-Spiegel (dieselbe Datei; ffmpeg.org ist von GitHub
# Actions aus oft nicht erreichbar). Der Patch ist Upstream-Commit effadce6 (neue binutils).
FFMPEG_VERSION := 6.0
FFMPEG_SHA256  := 57be87c22d9b49c112b6d24bc67d42508660e6b718b3db89c44e47e289137082
FFMPEG_TAR     := $(BUILD)/ffmpeg-$(FFMPEG_VERSION).tar.xz
FFMPEG_SRC     := $(BUILD)/ffmpeg-$(FFMPEG_VERSION)
FFMPEG_URLS    := https://ffmpeg.org/releases/ffmpeg-$(FFMPEG_VERSION).tar.xz \
                  https://ftp.osuosl.org/pub/blfs/conglomeration/ffmpeg/ffmpeg-$(FFMPEG_VERSION).tar.xz
AAC_LIB        := $(BUILD)/ffmpeg-aac/libavcodec.so.60

aac: $(AAC_LIB)

FFMPEG_OPTIONS := \
	--enable-shared --enable-static --enable-pic --enable-runtime-cpudetect \
	--disable-programs --disable-doc --disable-everything \
	--disable-avdevice --disable-avformat --disable-swscale --disable-postproc \
	--disable-avfilter --disable-iconv --disable-lzma \
	--disable-xlib --disable-zlib --disable-bzlib --disable-vaapi --disable-vdpau \
	--disable-cuda --disable-cuvid --disable-nvdec --disable-nvenc --disable-ffnvcodec \
	--enable-decoder=aac,aac_fixed,aac_latm,opus --enable-encoder=aac --enable-parser=aac,aac_latm,ac3
# Andere Optionen als beim letzten Bau: neu bauen, sonst fehlt einer vorhandenen Bibliothek das Neue.
AAC_OPTIONS := $(BUILD)/ffmpeg-aac.options
$(shell mkdir -p $(BUILD); echo '$(FFMPEG_OPTIONS)' | cmp -s - $(AAC_OPTIONS) || echo '$(FFMPEG_OPTIONS)' > $(AAC_OPTIONS))

$(FFMPEG_TAR):
	@mkdir -p $(BUILD)
	for url in $(FFMPEG_URLS); do \
		curl -fL --proto =https --connect-timeout 20 --retry 2 -o $@.part $$url \
			&& echo "$(FFMPEG_SHA256)  $@.part" | sha256sum -c --quiet && mv $@.part $@ && exit 0; \
		echo "$$url: failed, trying the next source" >&2; \
	done; rm -f $@.part; exit 1

$(AAC_LIB): $(FFMPEG_TAR) tools/ffmpeg-binutils.patch $(AAC_OPTIONS)
	rm -rf $(FFMPEG_SRC) $(BUILD)/ffmpeg-aac-build
	tar -C $(BUILD) -xf $(FFMPEG_TAR)
	patch -d $(FFMPEG_SRC) -p1 < tools/ffmpeg-binutils.patch
	mkdir -p $(BUILD)/ffmpeg-aac-build
	cd $(BUILD)/ffmpeg-aac-build && $(abspath $(FFMPEG_SRC))/configure $(FFMPEG_OPTIONS) >/dev/null
	$(MAKE) -C $(BUILD)/ffmpeg-aac-build
	cd $(BUILD)/ffmpeg-aac-build && rm -f libswresample/libswresample.so* libavcodec/libavcodec.so*
	$(MAKE) -C $(BUILD)/ffmpeg-aac-build -o libswresample/libswresample.so libavcodec/libavcodec.so
	! readelf -d $(BUILD)/ffmpeg-aac-build/libavcodec/libavcodec.so.60 | grep -q 'NEEDED.*swresample'
	mkdir -p $(dir $@)
	strip --strip-unneeded -o $@ $(BUILD)/ffmpeg-aac-build/libavcodec/libavcodec.so.60

.PHONY: aac

# Release-Archiv (GitHub Actions, .github/workflows/ci.yml): derselbe Baum wie unter PREFIX,
# install.sh kopiert ihn nach ~/.local. Mit AAC-Decoder und den Lizenztexten, die den Binaries
# beiliegen müssen (LGPL für FFmpeg, MIT für Steinberg). Die FFmpeg-Quellen landen daneben in
# build/dist, die CI hängt sie ans Release (LGPL-2.1 §6: Quellen von derselben Stelle).
VERSION ?= $(shell git describe --tags --always 2>/dev/null | sed 's/^v//')
DIST    := resolve-linux-vst-$(VERSION)-x86_64

dist: all aac
	rm -rf $(BUILD)/dist
	$(MAKE) --no-print-directory install PREFIX=$(abspath $(BUILD)/dist/$(DIST))
	install -Dm644 tools/ffmpeg-binutils.patch $(BUILD)/dist/$(DIST)/share/doc/resolve-linux-vst/ffmpeg-binutils.patch
	tar -xOf $(FFMPEG_TAR) ffmpeg-$(FFMPEG_VERSION)/COPYING.LGPLv2.1 > $(BUILD)/dist/$(DIST)/share/doc/resolve-linux-vst/COPYING.LGPLv2.1
	install -Dm644 $(VST3)/LICENSE.txt $(BUILD)/dist/$(DIST)/share/doc/resolve-linux-vst/LICENSE.vst3_pluginterfaces
	tar -C $(BUILD)/dist -czf $(BUILD)/dist/$(DIST).tar.gz $(DIST)
	cp $(FFMPEG_TAR) $(BUILD)/dist/
	@echo $(BUILD)/dist/$(DIST).tar.gz

.PHONY: dist
