# The FujiNet Terminal's emulation built for the PC (README.md): build/emu
APPS = ../../../../apps

build/emu: host.c $(APPS)/term/emu.c $(APPS)/term/term.h $(wildcard stub/*.h) $(APPS)/build/atari/vthi.h
	mkdir -p build
	$(CC) -O1 -g -Wall -Wno-unused-function -I stub -I $(APPS)/term -I $(APPS)/build/atari -o $@ host.c \
	    $(APPS)/term/emu.c

# (Western Europe's letters' glyph numbers: make -C ../../../../apps term)
$(APPS)/build/atari/vthi.h:
	$(MAKE) -C $(APPS) build/atari/vthi.h

clean:
	rm -rf build

.PHONY: clean
