# Keep the published source clean. The archive build has its own Makefile
# and target compiler flags. Only ffmpeg.prx links these three libraries.
FFSRC := src/third_party/ffmpeg-0.8.2
FFOUT := .build/ffmpeg-0.8.2
# Build a separate test reader before giving a new AAC profile to the
# fallback. Its config.h and libraries cannot replace the regular ones.
# Use a private BUILD_DIR too, so the experiment never replaces a PRX.
ifeq ($(FFMPEG_AAC_TRIAL),1)
ifneq ($(BUILD_DIR),tmp/ffaac/trial)
$(error Use tests/psplink/ffmpeg_aac.mk for an isolated AAC check)
endif
FFOUT := .build/ffmpeg-0.8.2-aac
FF_AAC_FLAGS := --enable-decoder=aac,aac_latm --enable-demuxer=aac --enable-parser=aac,aac_latm
endif
FFLIBS := $(FFOUT)/libavformat/libavformat.a $(FFOUT)/libavcodec/libavcodec.a $(FFOUT)/libavutil/libavutil.a
FFMODULE := $(CODEC_DIR)/ffmpeg

$(FFOUT)/config.h: src/modules/codecs/ffmpeg.mk $(FFSRC)/configure
	mkdir -p $(FFOUT)
	cd $(FFOUT) && $(abspath $(FFSRC))/configure --cross-prefix=psp- --enable-cross-compile --arch=mips --target-os=linux \
	  --disable-everything --disable-avfilter --enable-protocol=file \
	  --enable-decoder=ac3,eac3,dca,alac,tta,wavpack,mpc7,mpc8,ape,wmapro,wmavoice,wmav1,mp1,mp2,mlp,truehd,pcm_u8,pcm_f32le \
	  --enable-demuxer=ac3,eac3,dts,mov,tta,wv,mpc,mpc8,ape,asf,mp3,mlp,truehd,wav \
	  --enable-parser=ac3,dca,mpegaudio,mlp $(FF_AAC_FLAGS) \
	  --disable-ffmpeg --disable-ffprobe --disable-ffplay --disable-ffserver --disable-doc \
	  --disable-swscale --disable-avdevice --disable-network --disable-pthreads --disable-fastdiv \
	  --disable-debug --disable-hardcoded-tables --disable-zlib --disable-bzlib \
	  --extra-cflags="-I$(PSPSDK)/include -G0 -DO_BINARY=0 -ffunction-sections -fdata-sections -Wno-error=incompatible-pointer-types" \
	  --extra-ldflags="-L$(PSPSDK)/lib" --extra-libs="-lc -lpsputility -lpspuser -lpspkernel"
	grep -Fx '#define FFMPEG_LICENSE "LGPL version 2.1 or later"' $@

# Let upstream make track header dependencies. A second make with no
# edits keeps the archives unchanged, so the PSP module is reused.
.PHONY: ffmpeg-libraries
ffmpeg-libraries: $(FFOUT)/config.h
	$(MAKE) -C $(FFOUT) libavformat/libavformat.a libavcodec/libavcodec.a libavutil/libavutil.a
# Ask make to recheck archive timestamps after upstream make runs.
# An order-only prerequisite could leave yesterday's PRX linked even
# when the new library contains a fix for a failed file probe.
$(FFLIBS): ffmpeg-libraries

-include $(FFMODULE).d
$(FFMODULE).o: $(FFOUT)/config.h
$(FFMODULE).o: CFLAGS += -G0 -O2 -I$(FFOUT) -I$(FFSRC)
$(FFMODULE).elf: $(FFMODULE).o $(CODEC_DIR)/exports.o $(FFLIBS)
	$(LINK.c) -nostartfiles -Wl,-u,sceKernelExitGame,--defsym=_exit=sceKernelExitGame $^ -lm -lpspmodinfo -o $@
	$(FIXUP) $@

$(RELEASE_DIR)/licenses/ffmpeg-LGPLv2.1.txt: $(FFSRC)/COPYING.LGPLv2.1
	mkdir -p $(@D)
	cp $< $@
$(PSP_EBOOT): | $(RELEASE_DIR)/codecs/ffmpeg.prx $(RELEASE_DIR)/licenses/ffmpeg.txt $(RELEASE_DIR)/licenses/ffmpeg-LGPLv2.1.txt
$(BUILD_DIR)/psplayer.prx usb-input volume-test volume-preview guard-test: | $(FFMODULE).prx
EXTRA_CLEAN += $(addprefix $(FFMODULE).,o d elf prx) $(RELEASE_DIR)/codecs/ffmpeg.prx \
    $(RELEASE_DIR)/licenses/ffmpeg.txt $(RELEASE_DIR)/licenses/ffmpeg-LGPLv2.1.txt
