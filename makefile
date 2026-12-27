# Standard builds and the optional USB test build share the same game objects.
SRC_DIR := src
BUILD_DIR := tmp
RELEASE_DIR := release
APP_NAME := psplayer
TARGET := $(BUILD_DIR)/$(APP_NAME)
BUILD_PRX := 1
PSP_FW_VERSION := 500
PSP_LARGE_MEMORY := 0
PSP_EBOOT := $(RELEASE_DIR)/EBOOT.PBP
PSP_EBOOT_SFO := $(BUILD_DIR)/PARAM.SFO
PSP_EBOOT_TITLE := $(APP_NAME)
EXTRA_TARGETS := $(PSP_EBOOT)

C_SRCS := $(filter-out $(SRC_DIR)/codecs/%,$(shell find $(SRC_DIR) -type f -name '*.c' | sort))
CPP_SRCS := $(shell find $(SRC_DIR) -type f -name '*.cpp' | sort)
OBJS := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(C_SRCS))
OBJS += $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(CPP_SRCS))
USB_OBJS := $(BUILD_DIR)/tests/usb_input.o $(BUILD_DIR)/tests/usb_host.o
DEPS := $(OBJS:.o=.d) $(USB_OBJS:.o=.d)

CFLAGS := -g -O0 -Wall -I$(SRC_DIR)
CXXFLAGS := -std=c++14 -fno-rtti
LIBS := -lpspgu -lpspaudio -lpspmp3 -lpsphprm -lpsppower -lm

# Keep dependency flags on the compile commands only. The SDK also uses
# CFLAGS while linking, where generating a dependency file would be wrong.
PSPSDK := $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
EXTRA_CLEAN += $(DEPS) $(USB_OBJS) $(BUILD_DIR)/psplayer-usb.elf $(BUILD_DIR)/psplayer-usb.prx
-include $(DEPS)

# The loader resolves codecs relative to the executable. Keep identical
# copies beside the PSPLink player and the Memory Stick release.
CODEC_DIR := $(BUILD_DIR)/codecs
ART_PRX := $(CODEC_DIR)/artwork.prx
WMA_PRX := $(CODEC_DIR)/wma.prx
AT1_PRX := $(CODEC_DIR)/at1.prx
AT3_PRX := $(CODEC_DIR)/at3.prx
AAC_PRX := $(CODEC_DIR)/aac.prx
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
$(CODEC_DIR)/at3_import.o: $(SRC_DIR)/codecs/at3_import.S | $(CODEC_DIR)
	$(CC) $(ASFLAGS) -MMD -MP -c $< -o $@
$(CODEC_DIR)/at3.elf: $(CODEC_DIR)/at3.o $(CODEC_DIR)/at3_import.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles $^ -lpspmodinfo -o $@
	$(FIXUP) $@
# Only selecting AAC loads this user module and the PSP audio codec library.
EXTRA_CLEAN += $(CODEC_DIR)/aac.o $(CODEC_DIR)/aac.d $(CODEC_DIR)/aac.elf $(AAC_PRX) $(RELEASE_DIR)/codecs/aac.prx
-include $(CODEC_DIR)/aac.d
$(CODEC_DIR)/aac.o: CFLAGS += -G0
$(CODEC_DIR)/aac.elf: $(CODEC_DIR)/aac.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles $^ -lpspaudiocodec -lpspmodinfo -o $@
	$(FIXUP) $@
$(CODEC_DIR)/wma.o: CFLAGS += -G0 -Itests/psplink
$(CODEC_DIR)/wma_asf.o: tests/psplink/wma_asf.S | $(CODEC_DIR)
	$(CC) $(ASFLAGS) -MMD -MP -c $< -o $@
$(CODEC_DIR)/wma.elf: $(CODEC_DIR)/wma.o $(CODEC_DIR)/wma_asf.o $(CODEC_DIR)/exports.o $(BUILD_DIR)/wma/import.o
	$(LINK.c) -nostartfiles $^ -lpspaudiocodec -lpspmodinfo -o $@
	$(FIXUP) $@
$(CODEC_DIR)/artwork.o $(CODEC_DIR)/flac.o: CFLAGS += -G0
$(CODEC_DIR)/exports.c: $(SRC_DIR)/codecs/exports.exp
	mkdir -p $(@D)
	psp-build-exports -b $< > $@
$(CODEC_DIR)/exports.o: $(CODEC_DIR)/exports.c makefile
	$(CC) $(CFLAGS) -G0 -MMD -MP -c $< -o $@
# module_start owns startup. Linking the ordinary main stub here would
# create a second application instead of a callable user module.
# The omitted stub normally provides _exit for libc's fatal abort path.
# Use the SDK's exit target there. Ordinary decoder errors return to Browse.
$(CODEC_DIR)/flac.elf: $(CODEC_DIR)/flac.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles -Wl,-u,sceKernelExitGame,--defsym=_exit=sceKernelExitGame $^ -lFLAC -logg -lm -lpspmodinfo -o $@
	$(FIXUP) $@
$(CODEC_DIR)/artwork.elf: $(CODEC_DIR)/artwork.o $(CODEC_DIR)/exports.o
	$(LINK.c) -nostartfiles -Wl,-u,sceKernelExitGame,--defsym=_exit=sceKernelExitGame $^ -ljpeg -lpng -lz -lm -lpspmodinfo -o $@
	$(FIXUP) $@
$(RELEASE_DIR)/codecs/%.prx: $(CODEC_DIR)/%.prx
	mkdir -p $(@D)
	cp $< $@
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/wml.prx $(RELEASE_DIR)/codecs/wmb.prx $(RELEASE_DIR)/codecs/at1.prx $(RELEASE_DIR)/codecs/at3.prx $(RELEASE_DIR)/codecs/aac.prx $(RELEASE_DIR)/codecs/wma.prx $(RELEASE_DIR)/codecs/flac.prx $(RELEASE_DIR)/codecs/artwork.prx
$(BUILD_DIR)/psplayer.prx usb-input volume-test volume-preview guard-test: | $(FLAC_PRX) $(ART_PRX) $(WMA_PRX) $(AAC_PRX) $(AT3_PRX) $(AT1_PRX)

$(BUILD_DIR) $(RELEASE_DIR):
	mkdir -p $@
$(PSP_EBOOT_SFO): makefile | $(BUILD_DIR)
$(PSP_EBOOT): | $(RELEASE_DIR)
$(OBJS) $(USB_OBJS): makefile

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

# Optional volume builds never replace the regular PRX or EBOOT. The preview
# substitutes known readings in PPSSPP. Only the hardware test imports the
# getter, and only the small reader links the PSP kernel library.
VOLUME_DIR := $(BUILD_DIR)/volume
VOLUME_OBJS := $(VOLUME_DIR)/psp_status.o $(VOLUME_DIR)/volume_reader.o $(VOLUME_DIR)/status_preview.o
VOLUME_BINS := $(addprefix $(BUILD_DIR)/,psplayer-volume volume-reader psplayer-preview)
EXTRA_CLEAN += $(addsuffix .elf,$(VOLUME_BINS)) $(addsuffix .prx,$(VOLUME_BINS)) \
	$(VOLUME_OBJS) $(VOLUME_OBJS:.o=.d) $(VOLUME_DIR)/PSPlayerVolume.S \
	$(VOLUME_DIR)/import.o $(VOLUME_DIR)/exports.c $(VOLUME_DIR)/exports.o
-include $(VOLUME_OBJS:.o=.d)

.PHONY: volume-test volume-preview
volume-test: runtime_theme_assets $(BUILD_DIR)/volume-reader.prx $(BUILD_DIR)/psplayer-volume.prx
volume-preview: runtime_theme_assets $(BUILD_DIR)/psplayer-preview.prx

$(VOLUME_DIR):
	mkdir -p $@
# A kernel entry can be called from the player with a different global
# pointer. Use the helper's own addresses for any small static variables.
$(VOLUME_DIR)/volume_reader.o: CFLAGS += -G0
$(VOLUME_DIR)/%.o: tests/psplink/%.c makefile | $(VOLUME_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
$(VOLUME_DIR)/psp_status.o: src/lib/psp_status.c makefile | $(VOLUME_DIR)
	$(CC) $(CFLAGS) -Itests/psplink -DPSPLAYER_VOLUME_READER -MMD -MP -c $< -o $@

# Generate both sides from the same export list so their function IDs agree.
$(VOLUME_DIR)/exports.c: tests/psplink/volume.exp | $(VOLUME_DIR)
	psp-build-exports -b $< > $@
$(VOLUME_DIR)/exports.o: $(VOLUME_DIR)/exports.c
	$(CC) $(CFLAGS) -c $< -o $@
$(VOLUME_DIR)/PSPlayerVolume.S: tests/psplink/volume.exp | $(VOLUME_DIR)
	cd $(VOLUME_DIR) && psp-build-exports -k $(abspath $<)
$(VOLUME_DIR)/import.o: $(VOLUME_DIR)/PSPlayerVolume.S
	$(CC) $(ASFLAGS) -DF_PSPlayerVolume_0000 -DF_PSPlayerVolume_0001 -c $< -o $@
$(BUILD_DIR)/volume-reader.elf: $(VOLUME_DIR)/volume_reader.o $(VOLUME_DIR)/exports.o
	$(CC) -nostartfiles -nostdlib -Wl,-q,-T$(PSPSDK)/lib/linkfile.prx,-zmax-page-size=128 \
		$^ -L$(PSPSDK)/lib -lpspmodinfo -lpspkernel -o $@
	$(FIXUP) $@
$(BUILD_DIR)/psplayer-volume.elf: $(filter-out $(BUILD_DIR)/lib/psp_status.o,$(OBJS)) \
		$(VOLUME_DIR)/psp_status.o $(VOLUME_DIR)/import.o $(EXPORT_OBJ)
	$(LINK.c) $^ $(LIBS) -o $@
	$(FIXUP) $@
$(BUILD_DIR)/psplayer-preview.elf: $(OBJS) $(VOLUME_DIR)/status_preview.o $(EXPORT_OBJ)
	$(LINK.c) -Wl,--wrap=psp_status_read $^ $(LIBS) -o $@
	$(FIXUP) $@

# Load the guard only in the explicit PSPLink experiment. The regular
# EBOOT and the read-only volume test keep their original callback object.
GUARD_OBJS := $(addprefix $(VOLUME_DIR)/,guard_callbacks.o power_guard.o guard_exports.o guard_import.o)
EXTRA_CLEAN += $(GUARD_OBJS) $(GUARD_OBJS:.o=.d) $(VOLUME_DIR)/guard_exports.c \
	$(VOLUME_DIR)/PSPlayerGuard.S $(BUILD_DIR)/power-guard.elf $(BUILD_DIR)/power-guard.prx \
	$(BUILD_DIR)/psplayer-guard.elf $(BUILD_DIR)/psplayer-guard.prx
-include $(GUARD_OBJS:.o=.d)
.PHONY: guard-test
guard-test: runtime_theme_assets $(BUILD_DIR)/volume-reader.prx $(BUILD_DIR)/power-guard.prx $(BUILD_DIR)/psplayer-guard.prx
$(VOLUME_DIR)/guard_callbacks.o: src/lib/init_subsystems/psp_callbacks.c makefile | $(VOLUME_DIR)
	$(CC) $(CFLAGS) -Itests/psplink -DPSPLAYER_POWER_GUARD -MMD -MP -c $< -o $@
# The system calls the handler with a different global pointer. Disable
# small-data addressing so its ticket always belongs to this module.
$(VOLUME_DIR)/power_guard.o: CFLAGS += -G0
$(VOLUME_DIR)/guard_exports.c: tests/psplink/guard.exp | $(VOLUME_DIR)
	psp-build-exports -b $< > $@
$(VOLUME_DIR)/guard_exports.o: $(VOLUME_DIR)/guard_exports.c
	$(CC) $(CFLAGS) -c $< -o $@
$(VOLUME_DIR)/PSPlayerGuard.S: tests/psplink/guard.exp | $(VOLUME_DIR)
	cd $(VOLUME_DIR) && psp-build-exports -k $(abspath $<)
$(VOLUME_DIR)/guard_import.o: $(VOLUME_DIR)/PSPlayerGuard.S
	$(CC) $(ASFLAGS) -DF_PSPlayerGuard_0000 -DF_PSPlayerGuard_0001 -c $< -o $@
$(BUILD_DIR)/power-guard.elf: $(VOLUME_DIR)/power_guard.o $(VOLUME_DIR)/guard_exports.o
	$(CC) -nostartfiles -nostdlib -Wl,-q,-T$(PSPSDK)/lib/linkfile.prx,-zmax-page-size=128 \
		$^ -L$(PSPSDK)/lib -lpspmodinfo -lpspkernel -o $@
	$(FIXUP) $@
$(BUILD_DIR)/psplayer-guard.elf: $(filter-out $(BUILD_DIR)/lib/psp_status.o $(BUILD_DIR)/lib/init_subsystems/psp_callbacks.o,$(OBJS)) \
		$(VOLUME_DIR)/guard_callbacks.o $(VOLUME_DIR)/guard_import.o $(VOLUME_DIR)/psp_status.o $(VOLUME_DIR)/import.o $(EXPORT_OBJ)
	$(LINK.c) $^ $(LIBS) -o $@
	$(FIXUP) $@

# Shared WMA firmware imports for the player and the isolated comparison.
WMA := $(BUILD_DIR)/wma
EXTRA_CLEAN += $(WMA)/import.o $(WMA)/import.d $(WMA)/PSPlayerWmaBoot.S
$(WMA):
	mkdir -p $@
$(WMA)/%.o: tests/psplink/%.c tests/psplink/wma_helper.h tests/psplink/wma.mk | $(WMA)
	$(CC) $(CFLAGS) -G0 -MMD -MP -c $< -o $@
-include $(WMA)/wma_helper.d $(WMA)/wma_probe.d $(WMA)/import.d $(WMA)/wma_driver.d $(WMA)/exports.d $(WMA)/wma_asf.d
$(WMA)/%.o: tests/psplink/%.S | $(WMA)
	$(CC) $(ASFLAGS) -MMD -MP -c $< -o $@
$(WMA)/exports.c: tests/psplink/wma.exp | $(WMA)
	psp-build-exports -b $< > $@
$(WMA)/exports.o: $(WMA)/exports.c
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
$(WMA)/PSPlayerWmaBoot.S: tests/psplink/wma.exp | $(WMA)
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
