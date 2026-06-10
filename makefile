# ====================== Folder structure ======================
# Source files live under src/. Object files and PSP intermediate files go to
# tmp/. The final EBOOT.PBP that can run in PPSSPP or on a PSP goes to release/.
SRC_DIR     := src
BUILD_DIR   := tmp
RELEASE_DIR := release

# APP_NAME is reused for all generated artifact names:
#   tmp/psplayer.elf
#   tmp/psplayer.prx
#   release/EBOOT.PBP
APP_NAME = psplayer
TARGET = $(BUILD_DIR)/$(APP_NAME)

# Tell the pspdev SDK make rules to build a PRX and target PSP firmware 5.00.
BUILD_PRX = 1
PSP_FW_VERSION = 500

# Variables consumed by $(PSPSDK)/lib/build.mak when it packages the app.
PSP_EBOOT = $(RELEASE_DIR)/EBOOT.PBP
PSP_EBOOT_SFO = $(BUILD_DIR)/PARAM.SFO
PSP_EBOOT_TITLE = $(APP_NAME)
#PSP_EBOOT_ICON = ICON0.PNG

# Theme files are source assets during development, but PPSSPP runs the EBOOT
# from release/. Copy the default theme beside the EBOOT so runtime file loading
# can use paths like themes/default/images/backgrounds/home_512x512.rgba8888.
THEME_SRC_DIR := $(SRC_DIR)/themes/default
THEME_RELEASE_DIR := $(RELEASE_DIR)/themes/default
THEME_FILES := $(shell find $(THEME_SRC_DIR) -type f ! -name '.gitkeep' 2>/dev/null | sort)
THEME_RELEASE_FILES := $(patsubst $(THEME_SRC_DIR)/%,$(THEME_RELEASE_DIR)/%,$(THEME_FILES))

# Store files are plain text settings copied beside the EBOOT. The first file is
# store/settings.ini, which currently selects the active theme.
STORE_SRC_DIR := $(SRC_DIR)/store
STORE_RELEASE_DIR := $(RELEASE_DIR)/store
STORE_FILES := $(shell find $(STORE_SRC_DIR) -type f ! -name '.gitkeep' 2>/dev/null | sort)
STORE_RELEASE_FILES := $(patsubst $(STORE_SRC_DIR)/%,$(STORE_RELEASE_DIR)/%,$(STORE_FILES))

EXTRA_TARGETS = $(PSP_EBOOT) $(THEME_RELEASE_FILES) $(STORE_RELEASE_FILES)

# Find all C/C++ files recursively so nested src folders are compiled
# automatically, including src/lib/ and src/screens/.
C_SRCS := $(shell find $(SRC_DIR) -type f -name '*.c' | sort)
CPP_SRCS := $(shell find $(SRC_DIR) -type f -name '*.cpp' | sort)
SRCS := $(C_SRCS) $(CPP_SRCS)

# Mirror the src/ tree inside tmp/ for object files:
#   src/main.c                  -> tmp/main.o
#   src/screens/hello_world.c   -> tmp/screens/hello_world.o
OBJS := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(C_SRCS))
OBJS += $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(CPP_SRCS))

# ====================== Compiler flags ======================
# Keep debug symbols and disable optimization while the project is still small
# and being debugged through PPSSPP/PSPLink.
CFLAGS   =
CFLAGS  += -g -O0

# Let source files include project headers from the src/ root, for example:
#   #include "screens/hello_world.h"
#   #include "lib/init_subsystems/psp_callbacks.h"
CFLAGS  += -I$(SRC_DIR)

# C++ support is available if .cpp files are added later.
CXXFLAGS = $(CFLAGS) -std=c++14 -fno-rtti
ASFLAGS  = $(CFLAGS)

# Ask the active pspdev toolchain where the SDK is installed, then import the
# standard PSP build rules that know how to link ELF, generate PRX, and pack PBP.
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

# ====================== Custom rules for clean structure ======================
# Create top-level output directories on demand.
$(BUILD_DIR) $(RELEASE_DIR):
	mkdir -p $@

# Order-only prerequisites: these targets need the directory to exist, but the
# directory timestamp should not force a rebuild by itself.
$(OBJS) $(TARGET).elf $(FINAL_TARGET) $(PSP_EBOOT_SFO): | $(BUILD_DIR)
$(PSP_EBOOT): | $(RELEASE_DIR)
$(THEME_RELEASE_FILES): | $(RELEASE_DIR)
$(STORE_RELEASE_FILES): | $(RELEASE_DIR)

# Compile C files from src/ into matching object paths under tmp/.
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# Compile C++ files the same way if the project grows C++ sources later.
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp
	mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Copy theme files into release/ with the same relative layout they have under
# src/themes/default/.
$(THEME_RELEASE_DIR)/%: $(THEME_SRC_DIR)/%
	mkdir -p $(dir $@)
	cp $< $@

# Copy store files into release/ so PPSSPP can read persistent text settings
# next to the built EBOOT.
$(STORE_RELEASE_DIR)/%: $(STORE_SRC_DIR)/%
	mkdir -p $(dir $@)
	cp $< $@
