# Run inside the extracted upstream source. Build decoder dependencies
# only. The PSP uses fixed-point arithmetic and needs no C++ runtime here.
dirs = libAACdec libArithCoding libDRCdec libFDK libMpegTPDec libPCMutils libSACdec libSBRdec libSYS
includes = $(addprefix -I,$(addsuffix /include,$(dirs)))
objects = $(patsubst %.cpp,%.o,$(foreach dir,$(dirs),$(wildcard $(dir)/src/*.cpp)))
decoder.a: $(objects)
	psp-ar rcs $@ $^
%.o: %.cpp
	psp-g++ -std=gnu++11 -O2 -G0 -fno-exceptions -fno-rtti -fno-strict-aliasing -fwrapv \
	    -ffunction-sections -fdata-sections -fstack-usage $(includes) -c $< -o $@
