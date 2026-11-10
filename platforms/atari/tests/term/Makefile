# The FujiNet Terminal's emulation built for the PC (README.md): build/emu
APPS = ../../../../apps

build/emu: host.c $(APPS)/term/emu.c $(APPS)/term/term.h $(wildcard stub/*.h)
	mkdir -p build
	$(CC) -O1 -g -Wall -Wno-unused-function -I stub -I $(APPS)/term -o $@ host.c $(APPS)/term/emu.c

clean:
	rm -rf build

.PHONY: clean
