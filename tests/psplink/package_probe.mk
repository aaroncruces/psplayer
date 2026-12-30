# Link the player's real checker to a counter instead of a decoder.
# Build with ./pspdev.sh make -f tests/psplink/package_probe.mk tmp/reuse/probe.prx
include makefile
$(BUILD_DIR)/reuse/probe.elf: $(BUILD_DIR)/reuse/probe.o $(BUILD_DIR)/lib/package.o $(EXPORT_OBJ)
	$(LINK.c) -Wl,--wrap=fopen $^ -o $@
	$(FIXUP) $@
$(BUILD_DIR)/reuse/probe.o: tests/psplink/package_probe.c src/lib/package.h tests/psplink/package_probe.mk
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@
