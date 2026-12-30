# Standard builds and the optional USB test build share the same game objects.
SRC_DIR := src
MODULE_DIR := $(SRC_DIR)/modules
SYSTEM_DIR := $(MODULE_DIR)/system
BUILD_DIR := tmp
RELEASE_DIR := release
APP_NAME := psplayer
TARGET := $(BUILD_DIR)/$(APP_NAME)
BUILD_PRX := 1
PSP_FW_VERSION := 500
PSP_LARGE_MEMORY := 0
PSP_EBOOT := $(RELEASE_DIR)/EBOOT.PBP
PSP_EBOOT_SFO := $(BUILD_DIR)/PARAM.SFO
# The PSP menu reads this title from PARAM.SFO. Keep APP_NAME stable
# because PSPLink and the debugger look for psplayer.prx and psplayer.elf.
PSP_EBOOT_TITLE := Yet Another PSP Media Player v0.3
# Show the release in the menu so two installations are easy to tell
# apart. The PSP's Information view uses two decimal places for v0.3.
SFOFLAGS += -s DISC_VERSION=0.30
EXTRA_TARGETS := $(PSP_EBOOT)

# A module has its own entry point and lifetime. Skip that whole tree
# when collecting the player's objects, including any future C++ modules.
PLAYER_SOURCES := $(shell find $(SRC_DIR) \( -path $(SRC_DIR)/third_party -o -path $(MODULE_DIR) \) -prune -o \
    -type f \( -name '*.c' -o -name '*.cpp' \) -print | sort)
C_SRCS := $(filter %.c,$(PLAYER_SOURCES))
CPP_SRCS := $(filter %.cpp,$(PLAYER_SOURCES))
OBJS := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(C_SRCS))
OBJS += $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(CPP_SRCS))
USB_OBJS := $(BUILD_DIR)/tests/usb_input.o $(BUILD_DIR)/tests/usb_host.o
DEPS := $(OBJS:.o=.d) $(USB_OBJS:.o=.d) $(BUILD_DIR)/tests/hold_probe.d

CFLAGS := -g -O0 -Wall -I$(SRC_DIR)
CXXFLAGS := -std=c++14 -fno-rtti
LIBS := -lpspgu -lpspaudio -lpsphprm -lpsppower -lpsputility -lm

# Keep dependency flags on the compile commands only. The SDK also uses
# CFLAGS while linking, where generating a dependency file would be wrong.
PSPSDK := $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
EXTRA_CLEAN += $(BUILD_DIR)/state/english.inc $(BUILD_DIR)/state/spanish.inc
EXTRA_CLEAN += $(DEPS) $(USB_OBJS) $(BUILD_DIR)/psplayer-usb.elf $(BUILD_DIR)/psplayer-usb.prx
EXTRA_CLEAN += $(BUILD_DIR)/tests/hold_probe.o $(BUILD_DIR)/psplayer-hold.elf $(BUILD_DIR)/psplayer-hold.prx
-include $(DEPS)

# The loader resolves codecs relative to the executable. Keep identical
# copies beside the PSPLink player and the Memory Stick release.
CODEC_DIR := $(BUILD_DIR)/codecs
# Keep the names the PSP already loads. For example, artwork.o comes
# from graphics/ but the file worker still opens codecs/artwork.prx.
# Only the modules requested by the link rules below get compiled.
$(CODEC_DIR):
	mkdir -p $@
$(CODEC_DIR)/%.o: $(MODULE_DIR)/codecs/%.c makefile | $(CODEC_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
$(CODEC_DIR)/%.o: $(MODULE_DIR)/graphics/%.c makefile | $(CODEC_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
$(CODEC_DIR)/%.o: $(SYSTEM_DIR)/%.c makefile | $(CODEC_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
include $(MODULE_DIR)/codecs/ffmpeg.mk
ART_PRX := $(CODEC_DIR)/artwork.prx
WMA_PRX := $(CODEC_DIR)/wma.prx
AT1_PRX := $(CODEC_DIR)/at1.prx
AT3_PRX := $(CODEC_DIR)/at3.prx
AAC_PRX := $(CODEC_DIR)/aac.prx
# Only the selected decoder owns an audio heap. Both Opus containers
# share this one module and its copy of the Matroska packet reader.
OPUS_PRX := $(CODEC_DIR)/opus.prx
EXTRA_CLEAN += $(CODEC_DIR)/opus.o $(CODEC_DIR)/opus.d $(CODEC_DIR)/opus.elf $(OPUS_PRX) \
    $(RELEASE_DIR)/codecs/opus.prx $(RELEASE_DIR)/licenses/libopus.txt $(RELEASE_DIR)/licenses/libopusfile.txt
-include $(CODEC_DIR)/opus.d
$(CODEC_DIR)/opus.o: CFLAGS += -G0 -I$(PSPSDK)/../include/opus
$(CODEC_DIR)/opus.elf: $(CODEC_DIR)/opus.o $(BUILD_DIR)/audio/matroska.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles -Wl,-u,sceKernelExitGame,--defsym=_exit=sceKernelExitGame $^ -lopusfile -lopus -logg -lm -lpspmodinfo -o $@
	$(FIXUP) $@
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/opus.prx $(RELEASE_DIR)/licenses/libopus.txt $(RELEASE_DIR)/licenses/libopusfile.txt
# libvorbisfile and its private heap live only in the on-demand Vorbis module.
OGG_PRX := $(CODEC_DIR)/ogg.prx
EXTRA_CLEAN += $(CODEC_DIR)/ogg.o $(CODEC_DIR)/ogg.d $(CODEC_DIR)/ogg.elf $(OGG_PRX) \
    $(RELEASE_DIR)/codecs/ogg.prx $(RELEASE_DIR)/licenses/libvorbis.txt $(RELEASE_DIR)/licenses/libogg.txt
-include $(CODEC_DIR)/ogg.d
# Both workers need the same container checks. The PRX has a separate
# global pointer, so avoid small-data references in the shared object.
$(CODEC_DIR)/ogg.o $(BUILD_DIR)/audio/matroska.o: CFLAGS += -G0
$(CODEC_DIR)/ogg.elf: $(CODEC_DIR)/ogg.o $(BUILD_DIR)/audio/matroska.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles -Wl,-u,sceKernelExitGame,--defsym=_exit=sceKernelExitGame $^ -lvorbisfile -lvorbis -logg -lm -lpspmodinfo -o $@
	$(FIXUP) $@
$(RELEASE_DIR)/licenses/%.txt: $(MODULE_DIR)/codecs/licenses/%.txt
	mkdir -p $(@D)
	cp $< $@
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/ogg.prx $(RELEASE_DIR)/licenses/libvorbis.txt $(RELEASE_DIR)/licenses/libogg.txt
FLAC_PRX := $(CODEC_DIR)/flac.prx
EXTRA_CLEAN += $(CODEC_DIR)/artwork.o $(CODEC_DIR)/artwork.d $(CODEC_DIR)/artwork.elf \
    $(ART_PRX) $(RELEASE_DIR)/codecs/artwork.prx
-include $(CODEC_DIR)/artwork.d
EXTRA_CLEAN += $(CODEC_DIR)/flac.o $(CODEC_DIR)/flac.d $(CODEC_DIR)/flac.elf $(CODEC_DIR)/exports.d \
	$(CODEC_DIR)/exports.c $(CODEC_DIR)/exports.o $(FLAC_PRX) $(RELEASE_DIR)/codecs/flac.prx
-include $(CODEC_DIR)/flac.d $(CODEC_DIR)/exports.d
# Only the optional module imports Sony's ASF reader. MP3 startup stays
# independent of the WMA firmware and its temporary PSPLink helper.
EXTRA_CLEAN += $(CODEC_DIR)/wma.o $(CODEC_DIR)/wma.d $(CODEC_DIR)/wma_asf.o $(CODEC_DIR)/wma_asf.d $(CODEC_DIR)/wma.elf $(WMA_PRX) $(RELEASE_DIR)/codecs/wma.prx
-include $(CODEC_DIR)/wma.d $(CODEC_DIR)/wma_asf.d
# MiniDisc synthesis runs on the CPU. Optimize just the decoder loops.
EXTRA_CLEAN += $(CODEC_DIR)/at1.o $(CODEC_DIR)/at1.d $(CODEC_DIR)/at1.elf $(AT1_PRX) $(RELEASE_DIR)/codecs/at1.prx
-include $(CODEC_DIR)/at1.d
$(CODEC_DIR)/at1.o: CFLAGS += -G0 -O2
$(CODEC_DIR)/at1.elf: $(CODEC_DIR)/at1.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles $^ -lm -lpspmodinfo -o $@
	$(FIXUP) $@
# Keep Sony's packet imports inside the on-demand ATRAC module.
EXTRA_CLEAN += $(CODEC_DIR)/at3.o $(CODEC_DIR)/at3.d $(CODEC_DIR)/at3_import.o $(CODEC_DIR)/at3_import.d $(CODEC_DIR)/at3.elf $(AT3_PRX) $(RELEASE_DIR)/codecs/at3.prx
-include $(CODEC_DIR)/at3.d $(CODEC_DIR)/at3_import.d
$(CODEC_DIR)/at3.o: CFLAGS += -G0
$(CODEC_DIR)/at3_import.o: $(MODULE_DIR)/codecs/at3_import.S | $(CODEC_DIR)
	$(CC) $(ASFLAGS) -MMD -MP -c $< -o $@
$(CODEC_DIR)/at3.elf: $(CODEC_DIR)/at3.o $(CODEC_DIR)/at3_import.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles $^ -lpspmodinfo -o $@
	$(FIXUP) $@
# Preserve the original source with the license. The archive is for
# recipients of the binary. Playback only reads the HE v2 module.
FDK_SRC := src/third_party/fdk-aac-2.0.3.tar.gz
FDK_DIR := .build/fdk-aac-2.0.3
FDK_MK := $(MODULE_DIR)/codecs/fdk.mk
FDK_COPY := licenses/fdk-aac-2.0.3.tar.gz
$(FDK_DIR)/decoder.a: $(FDK_SRC) $(FDK_MK)
	mkdir -p .build
	tar -xzf $(FDK_SRC) -C .build
	$(MAKE) -B -C $(FDK_DIR) -f $(abspath $(FDK_MK)) decoder.a
$(RELEASE_DIR)/$(FDK_COPY) $(BUILD_DIR)/$(FDK_COPY): $(FDK_SRC)
	mkdir -p $(@D)
	cp $< $@
$(CODEC_DIR)/he2.o: $(FDK_DIR)/decoder.a
$(CODEC_DIR)/he2.o: CFLAGS += -G0 -O2 -I$(FDK_DIR)/libAACdec/include -I$(FDK_DIR)/libSYS/include
# Only the two software AAC modules need the private packet thread.
$(CODEC_DIR)/aac_worker.o: CFLAGS += -G0 -O2
-include $(CODEC_DIR)/aac_worker.d
EXTRA_CLEAN += $(CODEC_DIR)/aac_worker.o $(CODEC_DIR)/aac_worker.d
$(CODEC_DIR)/he2.elf: $(CODEC_DIR)/he2.o $(CODEC_DIR)/aac_worker.o $(CODEC_DIR)/exports.o $(FDK_DIR)/decoder.a
	$(LINK.c) -nostartfiles -Wl,-u,sceKernelExitGame,--defsym=_exit=sceKernelExitGame $^ -lm -lpspmodinfo -o $@
	$(FIXUP) $@
-include $(CODEC_DIR)/he2.d
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/he2.prx $(RELEASE_DIR)/licenses/fdk-aac.txt $(RELEASE_DIR)/$(FDK_COPY)
$(BUILD_DIR)/psplayer.prx usb-input volume-test volume-preview: | $(CODEC_DIR)/he2.prx $(BUILD_DIR)/$(FDK_COPY)
EXTRA_CLEAN += $(addprefix $(CODEC_DIR)/he2.,o d elf prx) $(RELEASE_DIR)/codecs/he2.prx \
    $(RELEASE_DIR)/licenses/fdk-aac.txt $(RELEASE_DIR)/$(FDK_COPY) $(BUILD_DIR)/$(FDK_COPY)

# Main prediction is unavailable on the PSP's built-in AAC path.
# Build this decoder independently so no other codec links FAAD2.
FAAD_SRC := src/third_party/faad2-2.11.2.tar.gz
FAAD_DIR := .build/faad2-2.11.2
FAAD_MK := $(MODULE_DIR)/codecs/faad.mk
FAAD_COPY := licenses/faad2-2.11.2.tar.gz
$(FAAD_DIR)/decoder.a: $(FAAD_SRC) $(FAAD_MK)
	mkdir -p .build
	tar -xzf $(FAAD_SRC) -C .build
	$(MAKE) -B -C $(FAAD_DIR) -f $(abspath $(FAAD_MK)) decoder.a
$(RELEASE_DIR)/$(FAAD_COPY) $(BUILD_DIR)/$(FAAD_COPY): $(FAAD_SRC)
	mkdir -p $(@D)
	cp $< $@
$(CODEC_DIR)/aac_main.o: $(FAAD_DIR)/decoder.a
$(CODEC_DIR)/aac_main.o: CFLAGS += -G0 -O2 -I$(FAAD_DIR)/include
$(CODEC_DIR)/aac_main.elf: $(CODEC_DIR)/aac_main.o $(CODEC_DIR)/aac_worker.o $(CODEC_DIR)/exports.o $(FAAD_DIR)/decoder.a
	$(LINK.c) -nostartfiles -Wl,-u,sceKernelExitGame,--defsym=_exit=sceKernelExitGame $^ -lm -lpspmodinfo -o $@
	$(FIXUP) $@
-include $(CODEC_DIR)/aac_main.d
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/aac_main.prx $(RELEASE_DIR)/licenses/faad2.txt $(RELEASE_DIR)/licenses/faad2-GPLv2.txt $(RELEASE_DIR)/$(FAAD_COPY)
$(BUILD_DIR)/psplayer.prx usb-input volume-test volume-preview: | $(CODEC_DIR)/aac_main.prx $(BUILD_DIR)/$(FAAD_COPY)
EXTRA_CLEAN += $(addprefix $(CODEC_DIR)/aac_main.,o d elf prx) $(RELEASE_DIR)/codecs/aac_main.prx \
    $(RELEASE_DIR)/licenses/faad2.txt $(RELEASE_DIR)/licenses/faad2-GPLv2.txt $(RELEASE_DIR)/$(FAAD_COPY) $(BUILD_DIR)/$(FAAD_COPY)

# Build SSR from the same pinned archive in a different directory.
# This keeps its channel histories and patched parser out of Main and LTP.
SSR_DIR := .build/faad2-ssr
SSR_PATCH := $(MODULE_DIR)/codecs/ssr.patch
$(SSR_DIR)/decoder.a: $(FAAD_SRC) $(FAAD_MK) $(SSR_PATCH) $(MODULE_DIR)/codecs/ssr_synthesis.c
	mkdir -p $(SSR_DIR)
	tar -xzf $(FAAD_SRC) -C $(SSR_DIR) --strip-components=1
	git apply --no-index --directory=$(SSR_DIR) $(SSR_PATCH)
	cp $(MODULE_DIR)/codecs/ssr_synthesis.c $(SSR_DIR)/
	$(MAKE) -B -C $(SSR_DIR) -f $(abspath $(FAAD_MK)) YAPMP_SSR=1 decoder.a
$(CODEC_DIR)/ssr.o: $(MODULE_DIR)/codecs/aac_main.c $(SSR_DIR)/decoder.a makefile | $(CODEC_DIR)
	$(CC) $(CFLAGS) -G0 -O2 -DYAPMP_SSR -I$(SSR_DIR)/include -MMD -MP -c $< -o $@
$(CODEC_DIR)/ssr.elf: $(CODEC_DIR)/ssr.o $(CODEC_DIR)/aac_worker.o $(CODEC_DIR)/exports.o $(SSR_DIR)/decoder.a
	$(LINK.c) -nostartfiles -Wl,-u,sceKernelExitGame,--defsym=_exit=sceKernelExitGame $^ -lm -lpspmodinfo -o $@
	$(FIXUP) $@
-include $(CODEC_DIR)/ssr.d
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/ssr.prx
$(BUILD_DIR)/psplayer.prx usb-input volume-test volume-preview: | $(CODEC_DIR)/ssr.prx
EXTRA_CLEAN += $(addprefix $(CODEC_DIR)/ssr.,o d elf prx) $(RELEASE_DIR)/codecs/ssr.prx

# Keep Sony MP3 imports and both stream buffers inside the on-demand PRX.
EXTRA_CLEAN += $(addprefix $(CODEC_DIR)/mp3.,o d elf prx) $(RELEASE_DIR)/codecs/mp3.prx
-include $(CODEC_DIR)/mp3.d
$(CODEC_DIR)/mp3.o: CFLAGS += -G0
$(CODEC_DIR)/mp3.elf: $(CODEC_DIR)/mp3.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles $^ -lpspmp3 -lpspmodinfo -o $@
	$(FIXUP) $@
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/mp3.prx
$(BUILD_DIR)/psplayer.prx usb-input volume-test volume-preview: | $(CODEC_DIR)/mp3.prx

# Scalable and ER LC share the compressed packet translation tables.
$(CODEC_DIR)/aac_tables.inc: scripts/aac-tables.py src/third_party/ffmpeg-0.8.2/libavcodec/aactab.c | $(CODEC_DIR)
	python3 $< > $@.new && mv $@.new $@
$(CODEC_DIR)/scalable.o: $(CODEC_DIR)/aac_tables.inc
$(CODEC_DIR)/scalable.o: CFLAGS += -O2 -G0 -I$(CODEC_DIR)
$(CODEC_DIR)/scalable_adapter.o: $(MODULE_DIR)/codecs/aac.c makefile | $(CODEC_DIR)
	$(CC) $(CFLAGS) -G0 -O2 -DYAPMP_SCALABLE -MMD -MP -c $< -o $@
$(CODEC_DIR)/scalable.elf: $(CODEC_DIR)/scalable_adapter.o $(CODEC_DIR)/scalable.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles $^ -lpspaudiocodec -lpspmodinfo -o $@
	$(FIXUP) $@
-include $(CODEC_DIR)/scalable.d $(CODEC_DIR)/scalable_adapter.d
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/scalable.prx
$(BUILD_DIR)/psplayer.prx usb-input volume-test volume-preview: | $(CODEC_DIR)/scalable.prx
EXTRA_CLEAN += $(addprefix $(CODEC_DIR)/scalable.,o d elf prx) $(RELEASE_DIR)/codecs/scalable.prx \
    $(CODEC_DIR)/scalable_adapter.o $(CODEC_DIR)/scalable_adapter.d $(CODEC_DIR)/aac_tables.inc

# Compile the ER entry point separately so ordinary AAC pays no extra RAM.
$(CODEC_DIR)/er_lc.o: $(MODULE_DIR)/codecs/scalable.c $(CODEC_DIR)/aac_tables.inc makefile | $(CODEC_DIR)
	$(CC) $(CFLAGS) -G0 -O2 -DYAPMP_ER_LC -I$(CODEC_DIR) -MMD -MP -c $< -o $@
$(CODEC_DIR)/er_lc_adapter.o: $(MODULE_DIR)/codecs/aac.c makefile | $(CODEC_DIR)
	$(CC) $(CFLAGS) -G0 -O2 -DYAPMP_ER_LC -MMD -MP -c $< -o $@
$(CODEC_DIR)/er_lc.elf: $(CODEC_DIR)/er_lc_adapter.o $(CODEC_DIR)/er_lc.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles $^ -lpspaudiocodec -lpspmodinfo -o $@
	$(FIXUP) $@
-include $(CODEC_DIR)/er_lc.d $(CODEC_DIR)/er_lc_adapter.d
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/er_lc.prx
$(BUILD_DIR)/psplayer.prx usb-input volume-test volume-preview: | $(CODEC_DIR)/er_lc.prx
EXTRA_CLEAN += $(addprefix $(CODEC_DIR)/er_lc.,o d elf prx) $(RELEASE_DIR)/codecs/er_lc.prx \
    $(CODEC_DIR)/er_lc_adapter.o $(CODEC_DIR)/er_lc_adapter.d

# AAC-LC and HE v1 use the PSP audio codec library.
EXTRA_CLEAN += $(CODEC_DIR)/aac.o $(CODEC_DIR)/aac.d $(CODEC_DIR)/aac.elf $(AAC_PRX) $(RELEASE_DIR)/codecs/aac.prx
-include $(CODEC_DIR)/aac.d
$(CODEC_DIR)/aac.o: CFLAGS += -G0
$(CODEC_DIR)/aac.elf: $(CODEC_DIR)/aac.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles $^ -lpspaudiocodec -lpspmodinfo -o $@
	$(FIXUP) $@
$(CODEC_DIR)/wma.o: CFLAGS += -G0
$(CODEC_DIR)/wma_asf.o: $(MODULE_DIR)/codecs/wma_asf.S | $(CODEC_DIR)
	$(CC) $(ASFLAGS) -MMD -MP -c $< -o $@
$(CODEC_DIR)/wma.elf: $(CODEC_DIR)/wma.o $(CODEC_DIR)/wma_asf.o $(CODEC_DIR)/exports.o $(BUILD_DIR)/wma/import.o
	$(LINK.c) -nostartfiles $^ -lpspaudiocodec -lpspmodinfo -o $@
	$(FIXUP) $@
$(CODEC_DIR)/artwork.o $(CODEC_DIR)/flac.o $(BUILD_DIR)/audio/flac_format.o: CFLAGS += -G0
$(CODEC_DIR)/exports.c: $(MODULE_DIR)/exports.exp
	mkdir -p $(@D)
	psp-build-exports -b $< > $@
$(CODEC_DIR)/exports.o: $(CODEC_DIR)/exports.c makefile
	$(CC) $(CFLAGS) -G0 -MMD -MP -c $< -o $@
# module_start owns startup. Linking the ordinary main stub here would
# create a second application instead of a callable user module.
# The omitted stub normally provides _exit for libc's fatal abort path.
# Use the SDK's exit target there. Ordinary decoder errors return to Browse.
$(CODEC_DIR)/flac.elf: $(CODEC_DIR)/flac.o $(BUILD_DIR)/audio/flac_format.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles -Wl,-u,sceKernelExitGame,--defsym=_exit=sceKernelExitGame $^ -lFLAC -logg -lm -lpspmodinfo -o $@
	$(FIXUP) $@
$(CODEC_DIR)/artwork.elf: $(CODEC_DIR)/artwork.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles -Wl,-u,sceKernelExitGame,--defsym=_exit=sceKernelExitGame $^ -ljpeg -lpng -lz -lm -lpspmodinfo -o $@
	$(FIXUP) $@
$(RELEASE_DIR)/codecs/%.prx: $(CODEC_DIR)/%.prx
	mkdir -p $(@D)
	cp $< $@
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/wml.prx $(RELEASE_DIR)/codecs/wmb.prx $(RELEASE_DIR)/codecs/at1.prx $(RELEASE_DIR)/codecs/at3.prx $(RELEASE_DIR)/codecs/aac.prx $(RELEASE_DIR)/codecs/wma.prx $(RELEASE_DIR)/codecs/flac.prx $(RELEASE_DIR)/codecs/artwork.prx
$(BUILD_DIR)/psplayer.prx usb-input volume-test volume-preview: | $(OPUS_PRX) $(OGG_PRX) $(FLAC_PRX) $(ART_PRX) $(WMA_PRX) $(AAC_PRX) $(AT3_PRX) $(AT1_PRX)

$(BUILD_DIR) $(RELEASE_DIR):
	mkdir -p $@
$(PSP_EBOOT_SFO): makefile | $(BUILD_DIR)
$(PSP_EBOOT): | $(RELEASE_DIR)
$(OBJS) $(USB_OBJS): makefile

# Keep both original dictionaries available when the user installs only
# EBOOT.PBP. The external INIs remain editable without another build.
$(BUILD_DIR)/state/language.o: CFLAGS += -I$(BUILD_DIR)/state
$(BUILD_DIR)/state/language.o: $(BUILD_DIR)/state/english.inc $(BUILD_DIR)/state/spanish.inc
$(BUILD_DIR)/state/english.inc: src/languages/en.ini
	mkdir -p $(@D)
	bin2c $< $@ english_ini
$(BUILD_DIR)/state/spanish.inc: src/languages/es.ini
	mkdir -p $(@D)
	bin2c $< $@ spanish_ini

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp
	mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

# Seed settings outside the SDK clean list. Native SDK builds run the same
# asset step that pspdev.sh performs on the host before starting Docker.
.PHONY: runtime_theme_assets usb-input
all: runtime_theme_assets
runtime_theme_assets:
ifneq ($(PSPLAYER_ASSETS_READY),1)
	./scripts/prepare-theme-assets.sh "$(BUILD_DIR)" "$(RELEASE_DIR)"
endif

usb-input: $(BUILD_DIR)/psplayer-usb.prx runtime_theme_assets
$(BUILD_DIR)/tests/%.o: tests/psplink/%.c
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
$(BUILD_DIR)/tests/%.o: tests/psplink/%.S
	mkdir -p $(@D)
	$(CC) $(ASFLAGS) -MMD -MP -c $< -o $@
$(BUILD_DIR)/psplayer-usb.elf: $(OBJS) $(USB_OBJS) $(EXPORT_OBJ)
	$(LINK.c) -Wl,--wrap=sceCtrlReadBufferPositive,--wrap=sceKernelExitGame $^ $(LIBS) -o $@
	$(FIXUP) $@

# Replay a loose switch only in the explicit test executable. Run the
# result from a private folder because its last input is a normal exit.
$(BUILD_DIR)/psplayer-hold.elf: $(OBJS) $(BUILD_DIR)/tests/hold_probe.o $(EXPORT_OBJ)
	$(LINK.c) -Wl,--wrap=sceCtrlReadBufferPositive $^ $(LIBS) -o $@
	$(FIXUP) $@

# The EBOOT and PSPLink share one reader. The card starts it at runtime,
# then loads the user import from volume.prx. PSPLink starts the reader
# first so the listening PRX can link the same import directly.
VOLUME_DIR := $(BUILD_DIR)/volume
VOLUME_OBJS := $(VOLUME_DIR)/psp_status.o $(VOLUME_DIR)/volume_reader.o $(VOLUME_DIR)/status_preview.o
VOLUME_BINS := $(addprefix $(BUILD_DIR)/,psplayer-volume volume-reader psplayer-preview)
EXTRA_CLEAN += $(addsuffix .elf,$(VOLUME_BINS)) $(addsuffix .prx,$(VOLUME_BINS)) \
	$(VOLUME_OBJS) $(VOLUME_OBJS:.o=.d) $(VOLUME_DIR)/PSPlayerVolume.S \
	$(VOLUME_DIR)/import.o $(VOLUME_DIR)/exports.c $(VOLUME_DIR)/exports.o
EXTRA_CLEAN += $(VOLUME_DIR)/exports.d $(VOLUME_DIR)/import.d
-include $(VOLUME_OBJS:.o=.d) $(VOLUME_DIR)/exports.d $(VOLUME_DIR)/import.d

# Ship the reader and its user call with every installable package.
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/volume-reader.prx $(RELEASE_DIR)/codecs/volume.prx
$(RELEASE_DIR)/codecs/volume.prx: $(CODEC_DIR)/volume.prx
$(RELEASE_DIR)/codecs/volume-reader.prx: $(BUILD_DIR)/volume-reader.prx
	mkdir -p $(@D)
	cp $< $@
$(CODEC_DIR)/volume.o: CFLAGS += -G0
$(CODEC_DIR)/volume.elf: $(CODEC_DIR)/volume.o $(CODEC_DIR)/exports.o $(VOLUME_DIR)/import.o
	$(LINK.c) -nostartfiles $^ -lpspmodinfo -o $@
	$(FIXUP) $@
EXTRA_CLEAN += $(CODEC_DIR)/volume.o $(CODEC_DIR)/volume.d $(CODEC_DIR)/volume.elf \
	$(CODEC_DIR)/volume.prx $(RELEASE_DIR)/codecs/volume.prx $(RELEASE_DIR)/codecs/volume-reader.prx
-include $(CODEC_DIR)/volume.d

.PHONY: volume-test volume-preview
volume-test: runtime_theme_assets $(BUILD_DIR)/volume-reader.prx $(BUILD_DIR)/power-guard.prx $(BUILD_DIR)/psplayer-volume.prx
volume-preview: runtime_theme_assets $(BUILD_DIR)/psplayer-preview.prx

$(VOLUME_DIR):
	mkdir -p $@
# A kernel entry can be called from the player with a different global
# pointer. Use the helper's own addresses for any small static variables.
$(VOLUME_DIR)/volume_reader.o: $(SYSTEM_DIR)/volume_reader.c makefile | $(VOLUME_DIR)
	$(CC) $(CFLAGS) -G0 -MMD -MP -c $< -o $@
$(VOLUME_DIR)/status_preview.o: tests/psplink/status_preview.c makefile | $(VOLUME_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
$(VOLUME_DIR)/psp_status.o: src/lib/psp_status.c makefile | $(VOLUME_DIR)
	$(CC) $(CFLAGS) -DPSPLAYER_VOLUME_READER -MMD -MP -c $< -o $@

# The SDK can turn name.exp into name.c. Give export lists their own
# names so that rule cannot overwrite a hand-written file like volume.c.
# Generate both sides from the same export list so their function IDs agree.
$(VOLUME_DIR)/exports.c: $(SYSTEM_DIR)/volume_exports.exp | $(VOLUME_DIR)
	psp-build-exports -b $< > $@
$(VOLUME_DIR)/exports.o: $(VOLUME_DIR)/exports.c makefile
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
$(VOLUME_DIR)/PSPlayerVolume.S: $(SYSTEM_DIR)/volume_exports.exp | $(VOLUME_DIR)
	cd $(VOLUME_DIR) && psp-build-exports -k $(abspath $<)
$(VOLUME_DIR)/import.o: $(VOLUME_DIR)/PSPlayerVolume.S makefile
	$(CC) $(ASFLAGS) -MMD -MP -DF_PSPlayerVolume_0000 -DF_PSPlayerVolume_0001 -c $< -o $@
$(BUILD_DIR)/volume-reader.elf: $(VOLUME_DIR)/volume_reader.o $(VOLUME_DIR)/exports.o
	$(CC) -nostartfiles -nostdlib -Wl,-q,-T$(PSPSDK)/lib/linkfile.prx,-zmax-page-size=128 \
		$^ -L$(PSPSDK)/lib -lpspmodinfo -lpspkernel -o $@
	$(FIXUP) $@
$(BUILD_DIR)/psplayer-volume.elf: $(filter-out $(BUILD_DIR)/lib/psp_status.o,$(OBJS)) \
		$(VOLUME_DIR)/psp_status.o $(VOLUME_DIR)/import.o $(VOLUME_DIR)/guard_import.o $(EXPORT_OBJ)
	$(LINK.c) $^ $(LIBS) -o $@
	$(FIXUP) $@
$(BUILD_DIR)/psplayer-preview.elf: $(OBJS) $(VOLUME_DIR)/status_preview.o $(EXPORT_OBJ)
	$(LINK.c) -Wl,--wrap=psp_status_read $^ $(LIBS) -o $@
	$(FIXUP) $@

# The regular PSPLink player imports the switch guard directly. A card
# launch starts the same guard, then links the call through guard.prx.
GUARD_OBJS := $(addprefix $(VOLUME_DIR)/,hold_power.o guard_exports.o guard_import.o)
EXTRA_CLEAN += $(GUARD_OBJS) $(GUARD_OBJS:.o=.d) $(VOLUME_DIR)/guard_exports.c \
	$(VOLUME_DIR)/PSPlayerGuard.S $(BUILD_DIR)/power-guard.elf $(BUILD_DIR)/power-guard.prx \
	$(CODEC_DIR)/guard.o $(CODEC_DIR)/guard.d $(CODEC_DIR)/guard.elf $(CODEC_DIR)/guard.prx \
	$(RELEASE_DIR)/codecs/guard.prx $(RELEASE_DIR)/codecs/power-guard.prx
-include $(GUARD_OBJS:.o=.d) $(CODEC_DIR)/guard.d
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/power-guard.prx $(RELEASE_DIR)/codecs/guard.prx
$(RELEASE_DIR)/codecs/power-guard.prx: $(BUILD_DIR)/power-guard.prx
	mkdir -p $(@D)
	cp $< $@
$(RELEASE_DIR)/codecs/guard.prx: $(CODEC_DIR)/guard.prx
$(CODEC_DIR)/guard.o: CFLAGS += -G0
$(CODEC_DIR)/guard.elf: $(CODEC_DIR)/guard.o $(CODEC_DIR)/exports.o $(VOLUME_DIR)/guard_import.o
	$(LINK.c) -nostartfiles $^ -lpspmodinfo -o $@
	$(FIXUP) $@
# The system calls the handler with a different global pointer. Disable
# small-data addressing so its ticket always belongs to this module.
$(VOLUME_DIR)/hold_power.o: $(SYSTEM_DIR)/power_guard.c makefile | $(VOLUME_DIR)
	$(CC) $(CFLAGS) -G0 -MMD -MP -c $< -o $@
$(VOLUME_DIR)/guard_exports.c: $(SYSTEM_DIR)/guard_exports.exp | $(VOLUME_DIR)
	psp-build-exports -b $< > $@
$(VOLUME_DIR)/guard_exports.o: $(VOLUME_DIR)/guard_exports.c makefile
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
$(VOLUME_DIR)/PSPlayerGuard.S: $(SYSTEM_DIR)/guard_exports.exp | $(VOLUME_DIR)
	cd $(VOLUME_DIR) && psp-build-exports -k $(abspath $<)
$(VOLUME_DIR)/guard_import.o: $(VOLUME_DIR)/PSPlayerGuard.S makefile
	$(CC) $(ASFLAGS) -MMD -MP -DF_PSPlayerGuard_0000 -DF_PSPlayerGuard_0001 -DF_PSPlayerGuard_0002 -c $< -o $@
$(BUILD_DIR)/power-guard.elf: $(VOLUME_DIR)/hold_power.o $(VOLUME_DIR)/guard_exports.o
	$(CC) -nostartfiles -nostdlib -Wl,-q,-T$(PSPSDK)/lib/linkfile.prx,-zmax-page-size=128 \
		$^ -L$(PSPSDK)/lib -lpspmodinfo -lpspkernel -o $@
	$(FIXUP) $@
# Shared WMA firmware imports for the player and the isolated comparison.
WMA := $(BUILD_DIR)/wma
EXTRA_CLEAN += $(WMA)/import.o $(WMA)/import.d $(WMA)/PSPlayerWmaBoot.S
$(WMA):
	mkdir -p $@
# Only the comparison screen lives in tests. The release uses the
# same firmware helper and packet reader as the standalone WMA probe.
$(WMA)/wma_helper.o: $(SYSTEM_DIR)/wma_helper.c $(SYSTEM_DIR)/wma_helper.h makefile | $(WMA)
	$(CC) $(CFLAGS) -G0 -MMD -MP -c $< -o $@
$(WMA)/wma_probe.o: tests/psplink/wma_probe.c $(SYSTEM_DIR)/wma_helper.h tests/psplink/wma.mk makefile | $(WMA)
	$(CC) $(CFLAGS) -G0 -MMD -MP -c $< -o $@
-include $(WMA)/wma_helper.d $(WMA)/wma_probe.d $(WMA)/import.d $(WMA)/wma_driver.d $(WMA)/exports.d $(WMA)/wma_asf.d
$(WMA)/wma_driver.o: $(SYSTEM_DIR)/wma_driver.S | $(WMA)
	$(CC) $(ASFLAGS) -MMD -MP -c $< -o $@
$(WMA)/wma_asf.o: $(MODULE_DIR)/codecs/wma_asf.S | $(WMA)
	$(CC) $(ASFLAGS) -MMD -MP -c $< -o $@
$(WMA)/exports.c: $(SYSTEM_DIR)/wma_exports.exp | $(WMA)
	psp-build-exports -b $< > $@
$(WMA)/exports.o: $(WMA)/exports.c
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
$(WMA)/PSPlayerWmaBoot.S: $(SYSTEM_DIR)/wma_exports.exp | $(WMA)
	cd $(WMA) && psp-build-exports -k $(abspath $<)
$(WMA)/import.o: $(WMA)/PSPlayerWmaBoot.S
	$(CC) $(ASFLAGS) -MMD -MP -DF_PSPlayerWmaBoot_0000 -DF_PSPlayerWmaBoot_0001 -c $< -o $@
$(WMA)/helper.elf: $(WMA)/wma_helper.o $(WMA)/wma_driver.o $(WMA)/exports.o
	$(CC) -nostartfiles -nostdlib -Wl,-q,-T$(PSPSDK)/lib/linkfile.prx,-zmax-page-size=128 \
		$^ -L$(PSPSDK)/lib -lpspmodinfo -lpspkernel -o $@
	$(FIXUP) $@
# Only this user module needs the optional custom firmware loader.
EXTRA_CLEAN += $(CODEC_DIR)/wml.o $(CODEC_DIR)/wml.d $(CODEC_DIR)/wml.elf \
    $(CODEC_DIR)/wml.prx $(RELEASE_DIR)/codecs/wml.prx
-include $(CODEC_DIR)/wml.d
$(RELEASE_DIR)/codecs/wml.prx: $(CODEC_DIR)/wml.prx
$(CODEC_DIR)/wml.o: CFLAGS += -G0
$(CODEC_DIR)/wml.elf: $(CODEC_DIR)/wml.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles $^ -lpspkubridge -lpspmodinfo -o $@
	$(FIXUP) $@
# The standalone player starts the same fixed mode request as PSPLink.
# Keep the filename short enough for the shared codecs/flac.prx path.
EXTRA_CLEAN += $(WMA)/helper.prx $(WMA)/helper.elf $(WMA)/wma_helper.o $(WMA)/wma_helper.d \
    $(WMA)/wma_driver.o $(WMA)/wma_driver.d $(WMA)/exports.o $(WMA)/exports.c \
    $(RELEASE_DIR)/codecs/wmb.prx
$(RELEASE_DIR)/codecs/wmb.prx: $(WMA)/helper.prx
	mkdir -p $(@D)
	cp $< $@
volume-test: $(WMA)/helper.prx

# The PNG converter has its own small heap. It is never resident alongside
# the full JPEG reader. Both PSP launch paths use the same PRX.
THEME_PRX := $(CODEC_DIR)/theme.prx
EXTRA_CLEAN += $(CODEC_DIR)/theme.o $(CODEC_DIR)/theme.d $(CODEC_DIR)/theme.elf \
    $(THEME_PRX) $(RELEASE_DIR)/codecs/theme.prx
-include $(CODEC_DIR)/theme.d
$(BUILD_DIR)/lib/graphics/theme_cache.o: CFLAGS += -O2
$(CODEC_DIR)/theme.o: CFLAGS += -G0 -O2
$(CODEC_DIR)/theme.elf: $(CODEC_DIR)/theme.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles -Wl,-u,sceKernelExitGame,--defsym=_exit=sceKernelExitGame $^ -lpng -lz -lm -lpspmodinfo -o $@
	$(FIXUP) $@
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/theme.prx
$(BUILD_DIR)/psplayer.prx usb-input volume-test volume-preview: | $(THEME_PRX)

# The PSP compares its installed files with the exact build that produced
# the player. Copy the three PSPLink helpers into their card locations too,
# so the same relative names work on host0: and the Memory Stick.
$(CODEC_DIR)/power-guard.prx: $(BUILD_DIR)/power-guard.prx
$(CODEC_DIR)/volume-reader.prx: $(BUILD_DIR)/volume-reader.prx
$(CODEC_DIR)/wmb.prx: $(WMA)/helper.prx
$(CODEC_DIR)/power-guard.prx $(CODEC_DIR)/volume-reader.prx $(CODEC_DIR)/wmb.prx: | $(CODEC_DIR)
	cp $< $@
$(BUILD_DIR)/licenses/%.txt: $(MODULE_DIR)/codecs/licenses/%.txt
	mkdir -p $(@D)
	cp $< $@
$(BUILD_DIR)/licenses/ffmpeg-LGPLv2.1.txt: $(FFSRC)/COPYING.LGPLv2.1
	mkdir -p $(@D)
	cp $< $@

# List only distributed files. Stale test PRXs in tmp must never become
# requirements. The editable PNGs, dictionaries and INIs have format readers.
package_modules := mp3 aac he2 aac_main ssr scalable er_lc artwork at1 at3 ffmpeg flac guard ogg opus power-guard theme volume-reader volume wma wmb wml
package_notices := faad2 faad2-GPLv2 fdk-aac ffmpeg-LGPLv2.1 ffmpeg libogg libopus libopusfile libvorbis
package_pages := $(addprefix themes/classic/,buttons.rgba4444 symbols.rgba4444 formats.rgba4444 colors.rgba8888 \
    browse_a.rgb565 now_playing_a.rgb565 now_playing_b.rgb565 menu_a.rgb565)
package_files := $(addprefix codecs/,$(addsuffix .prx,$(package_modules))) \
    $(addprefix licenses/,$(addsuffix .txt,$(package_notices))) $(package_pages)
$(addprefix $(BUILD_DIR)/,$(package_pages)): | runtime_theme_assets
$(BUILD_DIR)/lib/package.o: private CFLAGS += -O2 -I$(BUILD_DIR)/lib
$(BUILD_DIR)/lib/package.o: $(BUILD_DIR)/lib/package.inc
# POSIX cksum emits checksum, byte count and name. Finish all reads before
# publishing the C rows so a missing file cannot silently shorten the list.
$(BUILD_DIR)/lib/package.inc: makefile $(addprefix $(BUILD_DIR)/,$(package_files))
	mkdir -p $(@D)
	cd $(BUILD_DIR) && cksum $(package_files) > lib/package.sums
	awk '{printf "    {\"%s\", %su, %su},\n", $$3, $$2, $$1}' $(@D)/package.sums > $@.new
	mv $@.new $@
EXTRA_CLEAN += $(BUILD_DIR)/lib/package.inc $(BUILD_DIR)/lib/package.sums \
    $(addprefix $(CODEC_DIR)/,power-guard.prx volume-reader.prx wmb.prx) \
    $(addprefix $(BUILD_DIR)/licenses/,$(addsuffix .txt,$(package_notices)))

# Check both launch folders after installing assets. A build can otherwise
# succeed with a newer, incomplete copy of a PRX left in release/. Compare
# all module names from the same list used for the player's embedded checks.
# Editable files can differ, but a missing or empty default is unusable.
.PHONY: required_player_files
$(PSP_EBOOT): | required_player_files
required_player_files: runtime_theme_assets $(BUILD_DIR)/lib/package.inc \
    $(addprefix $(RELEASE_DIR)/codecs/,$(addsuffix .prx,$(package_modules)))
	@set -e; for root in "$(BUILD_DIR)" "$(RELEASE_DIR)"; do \
		for file in language/dictionary/en.ini themes/classic/theme.ini; do \
			test -f "$$root/$$file" && test -s "$$root/$$file" || \
			    { echo "Missing or empty $$root/$$file" >&2; exit 1; }; \
		done; \
	done; \
	for name in $(package_modules); do \
		file=codecs/$$name.prx; \
		test -s "$(BUILD_DIR)/$$file" && cmp "$(BUILD_DIR)/$$file" "$(RELEASE_DIR)/$$file" || \
		    { echo "Check $$file in both player folders" >&2; exit 1; }; \
	done
