# GEOS + FujiNet on the Atari: geos-atari's GEOS on a big SIO disk (README-BigSIO.md there) with the FujiNet apps
#   make [FN_SERVER=N:HTTPS://host] [GEOS_ATARI=dir]     build/GEOS_FUJINET.ATR, for D1: of a FujiNet
#   make packages                                       the GEOS Store's programs: ../../server/packages/atari
#   make test-app APP=news AT="70 80" [PRESS=..] [CLICK=..]   an app as DESK TOP in atari800 + FujiNet-PC

GEOS_ATARI ?= $(abspath ../../../geos-atari)
FN_SERVER  ?= N:HTTP://localhost:8089
PYTHON     ?= python3

APPS_DIR   = ../../apps
APPS       = fconfig wifi news weather store
APP_CVT    = $(foreach a,$(APPS),$(APPS_DIR)/build/atari/$(a).cvt)
XEX        = $(GEOS_ATARI)/build/atari_130_bigsio/GEOS_BIGSIO.XEX
BUILD      = build
ATR        = $(BUILD)/GEOS_FUJINET.ATR
# the files of the disk, after the apps: DESK TOP, geoWrite, fonts, desk accessories
BASE_CVT   = $(GEOS_ATARI)/ramdisk/cvt-320k/*
# the GEOS Store's programs besides the apps
SAMPLES    = $(GEOS_ATARI)/ramdisk/cvt-128k/EGYPTIAN.CVT $(GEOS_ATARI)/ramdisk/cvt-128k/Yahtzee.cvt \
	     $(GEOS_ATARI)/ramdisk/cvt-128k/GEOTILE.CVT $(GEOS_ATARI)/ramdisk/cvt-128k/GEOTACTO.CVT \
	     $(GEOS_ATARI)/ramdisk/cvt-320k/ROMA.CVT $(GEOS_ATARI)/ramdisk/cvt-320k/CALIFORN.CVT
# SYN-ACK WIRE and its instructions (it finds them by their class), from a syn-ack-wire checkout's
# make geos build/geos/synack-help.cvt (left out when they aren't built)
SYN_ACK_WIRE ?= $(abspath ../../../syn-ack-wire/client)
SYNACK_CVT = $(wildcard $(SYN_ACK_WIRE)/build/geos/synack.cvt $(SYN_ACK_WIRE)/build/geos/synack-help.cvt)

all: $(ATR)

apps:
	$(MAKE) -C $(APPS_DIR) PLATFORM=atari FN_SERVER='$(FN_SERVER)'

geos:
	@test -d $(GEOS_ATARI) || { echo "no geos-atari at $(GEOS_ATARI): GEOS_ATARI=dir"; exit 1; }
	$(MAKE) -C $(GEOS_ATARI) bigsio

$(ATR): apps geos | $(BUILD)
	$(PYTHON) $(GEOS_ATARI)/tools/mkbigatr.py --name FUJINET --xex $(XEX) -o $@ $(APP_CVT) $(BASE_CVT)
	$(PYTHON) $(GEOS_ATARI)/tools/geosimg.py check $@

packages: apps
	mkdir -p ../../server/packages/atari
	cp $(APP_CVT) ../../server/packages/atari/
	@test -n "$(SYNACK_CVT)" || echo "no SYN-ACK WIRE: make -C $(SYN_ACK_WIRE) geos build/geos/synack-help.cvt"
	for f in $(SAMPLES) $(SYNACK_CVT); do b=$$(basename "$$f"); cp "$$f" "../../server/packages/atari/$${b%.*}.cvt"; done

APP ?= news
AT  ?= 75
test-app: apps geos
	$(PYTHON) tests/run_app.py $(APPS_DIR)/build/atari/$(APP).cvt --at $(AT) \
	    $(if $(PRESS),--press $(PRESS)) $(if $(CLICK),--click $(CLICK)) --keep $(BUILD)/test-$(APP)

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)

.PHONY: all apps geos packages test-app clean
