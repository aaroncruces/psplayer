# Silent firmware comparison only. No test assets go into the player.
# Prepare tmp/he first with python3 tests/psplink/he_aac.py
include makefile
$(BUILD_DIR)/he/probe.elf: $(BUILD_DIR)/he/he_aac.o $(EXPORT_OBJ)
	$(LINK.c) $^ -lpspaudiocodec -lpsputility -o $@
	$(FIXUP) $@
$(BUILD_DIR)/he/he_aac.o: tests/psplink/he_aac.c tests/psplink/he_aac.mk
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@
