CC     := gcc
CFLAGS := -Wall -Wextra

.PHONY: all clean

all: bin/control_rom.hex ram_lo.hex

bin:
	mkdir -p bin

bin/mc: microcode.c isa.h | bin
	$(CC) $(CFLAGS) microcode.c -o $@

bin/control_rom.hex: bin/mc
	bin/mc

bin/as: assembler.c isa.h | bin
	$(CC) $(CFLAGS) assembler.c -o $@

bin/ld: loader.c | bin
	$(CC) $(CFLAGS) loader.c -o $@

bin/boot.hex: bootloader.casm bin/as
	bin/as $< $@

bin/kernel.hex: main_kernel.casm bin/as
	bin/as $< $@

bin/user.hex: user.casm bin/kernel.hex bin/as
	bin/as $< $@

bin/user2.hex: user2.casm bin/kernel.hex bin/as
	bin/as $< $@

ram_lo.hex: bin/ld bin/boot.hex bin/kernel.hex bin/user.hex bin/user2.hex
	bin/ld 0x0000 bin/boot.hex 0x0100 bin/kernel.hex 0x0800 bin/user.hex 0x0B00 bin/user2.hex

clean:
	rm -f bin/* symbols.casm ram_lo.hex ram_hi.hex