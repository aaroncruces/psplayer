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

C_SRCS := $(shell find $(SRC_DIR) -type f -name '*.c' | sort)
CPP_SRCS := $(shell find $(SRC_DIR) -type f -name '*.cpp' | sort)
OBJS := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(C_SRCS))
OBJS += $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(CPP_SRCS))
USB_OBJS := $(BUILD_DIR)/tests/usb_input.o $(BUILD_DIR)/tests/usb_host.o
DEPS := $(OBJS:.o=.d) $(USB_OBJS:.o=.d)

CFLAGS := -g -O0 -Wall -I$(SRC_DIR)
CXXFLAGS := -std=c++14 -fno-rtti
LIBS := -lpspgu -lpspaudio -lpspmp3 -lpsphprm -lpsppower -ljpeg -lpng -lz -lFLAC -logg -lm

# Keep dependency flags on the compile commands only. The SDK also uses
# CFLAGS while linking, where generating a dependency file would be wrong.
PSPSDK := $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
EXTRA_CLEAN += $(DEPS) $(USB_OBJS) $(BUILD_DIR)/psplayer-usb.elf $(BUILD_DIR)/psplayer-usb.prx
-include $(DEPS)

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
