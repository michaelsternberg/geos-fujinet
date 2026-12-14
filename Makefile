# GEOS + FujiNet: programs for GEOS that use FujiNet's network, their server, and per platform the disk to boot
#   make                 the Atari disk (platforms/atari: build/GEOS_FUJINET_130XE.ATR), with geos-atari next to this
#   make test            the server's tests
#   make packages        the GEOS Store's programs for the server (server/packages/<platform>), built for FN_SERVER

FN_SERVER ?= N:HTTP://localhost:8089

all: atari

atari:
	$(MAKE) -C platforms/atari FN_SERVER='$(FN_SERVER)'

packages:
	$(MAKE) -C platforms/atari packages FN_SERVER='$(FN_SERVER)'

test:
	python3 -m unittest discover -s server/tests
	python3 -m unittest tools/test_geos_tnfsd.py
	python3 -m unittest tools/test_md2geowrite.py

clean:
	$(MAKE) -C apps clean
	$(MAKE) -C platforms/atari clean

.PHONY: all atari packages test clean
