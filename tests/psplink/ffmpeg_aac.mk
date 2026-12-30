# Only this diagnostic builds the additional AAC readers. Every object,
# including the trial FFmpeg module, lives outside the player's folders.
override BUILD_DIR := tmp/ffaac/trial
FFMPEG_AAC_TRIAL := 1
include makefile
$(BUILD_DIR)/check.elf: $(BUILD_DIR)/check.o $(EXPORT_OBJ)
	$(LINK.c) $^ -o $@
	$(FIXUP) $@
$(BUILD_DIR)/check.o: tests/psplink/ffmpeg_aac.c tests/psplink/ffmpeg_aac.mk
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@
