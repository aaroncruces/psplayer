# ====================== Folder structure ======================
SRC_DIR     := src
BUILD_DIR   := tmp
RELEASE_DIR := release

APP_NAME = psplayer
TARGET = $(BUILD_DIR)/$(APP_NAME)
BUILD_PRX = 1
PSP_FW_VERSION = 500

PSP_EBOOT = $(RELEASE_DIR)/EBOOT.PBP
PSP_EBOOT_SFO = $(BUILD_DIR)/PARAM.SFO
EXTRA_TARGETS = $(PSP_EBOOT)
PSP_EBOOT_TITLE = $(APP_NAME)
#PSP_EBOOT_ICON = ICON0.PNG

SRCS := $(wildcard $(SRC_DIR)/*.c $(SRC_DIR)/*.cpp)
OBJS := $(patsubst $(SRC_DIR)/%,$(BUILD_DIR)/%,$(SRCS:.c=.o))
OBJS := $(OBJS:.cpp=.o)

# ====================== Compiler flags ======================
CFLAGS   =
CFLAGS  += -g -O0
CXXFLAGS = $(CFLAGS) -std=c++14 -fno-rtti
ASFLAGS  = $(CFLAGS)

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

# ====================== Custom rules for clean structure ======================
$(BUILD_DIR) $(RELEASE_DIR):
	mkdir -p $@

$(OBJS) $(TARGET).elf $(FINAL_TARGET) $(PSP_EBOOT_SFO): | $(BUILD_DIR)
$(PSP_EBOOT): | $(RELEASE_DIR)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@
