# Build the upstream decoder in its extracted folder. FAAD2's fixed-point
# mode disables Main prediction. SBR stays with our other two AAC modules.
sources := $(wildcard libfaad/*.c)
decoder.a: $(sources:.c=.o)
	psp-ar rcs $@ $^
%.o: %.c
	psp-gcc -std=gnu11 -O2 -G0 -fno-strict-aliasing -ffunction-sections -fdata-sections -fstack-usage \
	    -DHAVE_INTTYPES_H=1 -DHAVE_MEMCPY=1 -DHAVE_STRING_H=1 -DHAVE_STRINGS_H=1 \
	    -DHAVE_SYS_STAT_H=1 -DHAVE_SYS_TYPES_H=1 -DHAVE_LRINTF=1 -DDISABLE_SBR \
	    -DPACKAGE_VERSION='"2.11.2"' -Iinclude -Ilibfaad -c $< -o $@
