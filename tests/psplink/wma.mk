# The isolated comparison and the regular WMA codec share firmware imports.
# Build from the project root with ./pspdev.sh make -f tests/psplink/wma.mk wma-test
include makefile
WMA := $(BUILD_DIR)/wma
.PHONY: wma-test
wma-test: runtime_theme_assets $(BUILD_DIR)/volume-reader.prx $(WMA)/helper.prx $(WMA)/probe.prx
	mkdir -p $(WMA)/themes/classic
	cp $(BUILD_DIR)/themes/classic/* $(WMA)/themes/classic/
# The shared renderer reads the player's button assignments and labels.
# Link their storage too, even though the probe only draws one screen.
WMA_SCREEN := $(addprefix $(BUILD_DIR)/,lib/graphics/framebuffer.o input/controls.o state/app_state.o state/language.o lib/store.o)
$(WMA)/probe.elf: $(WMA)/wma_probe.o $(WMA_SCREEN) $(BUILD_DIR)/audio/audio_output.o $(WMA)/wma_asf.o $(WMA)/import.o $(VOLUME_DIR)/import.o $(EXPORT_OBJ)
	$(LINK.c) $^ -lpspaudiocodec -lpspaudio -lpspdebug -lpspgu -lpspge -lpspdisplay -lpspctrl -lpsputility -o $@
	$(FIXUP) $@
