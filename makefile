TARGET = Tutorial
BUILD_PRX = 1
PSP_FW_VERSION = 500
PSP_LARGE_MEMORY = 1

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Tutorial
#PSP_EBOOT_ICON = ICON0.PNG

# ====================== Folder structure ======================
SRC_DIR     := src
BUILD_DIR   := tmp
RELEASE_DIR := release

SRCS := $(wildcard $(SRC_DIR)/*.c $(SRC_DIR)/*.cpp)
OBJS := $(patsubst $(SRC_DIR)/%,$(BUILD_DIR)/%,$(SRCS:.c=.o))
OBJS := $(OBJS:.cpp=.o)

# ====================== Compiler flags ======================
CFLAGS   =
CXXFLAGS = $(CFLAGS) -std=c++14 -fno-rtti
ASFLAGS  = $(CFLAGS)

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

# ====================== Custom rules for clean structure ======================
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/$(TARGET).elf: $(OBJS)
	@mkdir -p $(BUILD_DIR) $(RELEASE_DIR)
	$(LINK.c) $^ $(LIBS) -o $@

$(RELEASE_DIR)/EBOOT.PBP: $(BUILD_DIR)/$(TARGET).elf
	@mkdir -p $(RELEASE_DIR)
	$(FIXUP_IMPORTS) $<
	$(PRXGEN) $< $(BUILD_DIR)/$(TARGET).prx
	$(MKSFOEX) -d MEMSIZE=1 "$(PSP_EBOOT_TITLE)" $(BUILD_DIR)/PARAM.SFO
	$(PACK_PBP) $@ $(BUILD_DIR)/PARAM.SFO NULL NULL NULL NULL NULL $(BUILD_DIR)/$(TARGET).prx NULL
	@echo ">>> Release ready: $(RELEASE_DIR)/EBOOT.PBP"