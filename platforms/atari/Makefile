# GEOS + FujiNet on the Atari: geos-atari's GEOS on a big SIO disk (README-BigSIO.md there) with the FujiNet apps
#   make [FN_SERVER=N:HTTPS://host] [GEOS_ATARI=dir]     build/GEOS_FUJINET_130XE.ATR, for D1: of a FujiNet
#   make packages                                       the GEOS Store's programs: ../../server/packages/atari
#   make test-app APP=headlines AT="70 80" [PRESS=..] [CLICK=..]   an app as DESK TOP in atari800 + FujiNet-PC
#   make test-printer                                   a test page through FujiNet Epson: build/test-printer/*.png
#   make data                                           build/DATA.ATR, an empty disk for D2: (GEOS's drive B)

GEOS_ATARI ?= $(abspath ../../../geos-atari)
FN_SERVER  ?= N:HTTP://localhost:8089
PYTHON     ?= python3

APPS_DIR   = ../../apps
# in DESK TOP's order: DESK TOP and the first 7 fill its first page
APPS       = fconfig config wifi term headlines weather store reader books filecopy atrimport atrexport cvtinst
APP_CVT    = $(foreach a,$(APPS),$(APPS_DIR)/build/atari/$(a).cvt) $(APPS_DIR)/build/atari/epson.cvt \
             $(APPS_DIR)/build/atari/fonts.cvt
XEX        = $(GEOS_ATARI)/build/atari_130_bigsio/GEOS_BIGSIO.XEX
BUILD      = build
ATR        = $(BUILD)/GEOS_FUJINET_130XE.ATR
# the files of the disk from geos-atari's ramdisk/cvt-320k, after the apps and the printer driver: DESK TOP,
# geoWrite, GeoDex, the fonts, Note Pad and Text Manager (FConfig copies to the Text Scrap); and Calendar, as
# build/CALENDAR.CVT, its years 20xx (../../tools/calendar2000.py). Games, calculators and the other desk
# accessories are in the GEOS Store (SAMPLES); not the C64's MPS-803 driver (it prints through the C64's serial
# bus): FujiNet Epson is the disk's printer. cvt/COMMODOR.CVT: the Commodore font (10 point, every character 8
# pixels wide: geoWrite's monospaced font), from the GEOS Applications disk (../../tools/d64cvt.py extract).
# cvt/GEOWRITE.CVT: geoWrite for the Atari (ramdisk/cvt-320k's) with its pictures printed right across the line,
# from geowrite-atari's fix/picture-print (drawPrintedPicture): make; make cvt; build/en/geoWrite.cvt
BASE       = $(GEOS_ATARI)/ramdisk/cvt-320k
DISK_CVT   = $(addprefix $(BASE)/,DESKTOP.cvt GEODEX.CVT TEXT_MAN.CVT \
             CALIFORN.CVT ROMA.CVT DWINELLE.CVT UNIVERSI.CVT) cvt/GEOWRITE.CVT cvt/COMMODOR.CVT
NOTEPAD    = $(BASE)/NotePad 2.0.cvt
CALENDAR   = $(BUILD)/CALENDAR.CVT
# "PC Tools": the PC's Python tools in brief, a geoWrite document from ../../docs/user/tools.md
TOOLS_DOC  = $(BUILD)/TOOLS.CVT
# Scores (apps/scores) is built but neither on the disk nor in the GEOS Store: ESPN's API refuses the server's
# data-centre address (server/serve.py --scores)
# the FujiNet programs in the GEOS Store only, not on the disk: FujiNet Clock (a diagnostic, for a GEOS whose date
# stays at its default)
STORE_ONLY = clock
STORE_CVT  = $(foreach a,$(STORE_ONLY),$(APPS_DIR)/build/atari/$(a).cvt)
# the GEOS Store's programs besides the apps (packages.toml in the packages folder: their categories and
# descriptions); the fonts are on the disk and in the Store
SAMPLES    = $(GEOS_ATARI)/ramdisk/cvt-128k/EGYPTIAN.CVT $(GEOS_ATARI)/ramdisk/cvt-128k/Yahtzee.cvt \
	     $(addprefix $(BASE)/,GEOTILE.CVT GEOTACTO.CVT SOLO_POK.CVT STATESNC.CVT WRISTWAT.CVT INFO_VIE.CVT \
	     SHOW-FON.CVT SELECT_A.CVT PROGRMMR.CVT HEX-DEC-.CVT ROMA.CVT CALIFORN.CVT DWINELLE.CVT UNIVERSI.CVT) \
	     cvt/FONTVIEW.CVT
# cvt/FONTVIEW.CVT: FontViewer (Roger L. Lawhorn, 1990), from the GeoPrint disk (../../tools/d64cvt.py extract)
# SYN-ACK WIRE and its instructions (it finds them by their class), on the disk and in the GEOS Store, from a
# syn-ack-wire checkout's make geos build/geos/synack-help.cvt (left out when they aren't built)
SYN_ACK_WIRE ?= $(abspath ../../../syn-ack-wire/client)
SYNACK_CVT = $(wildcard $(SYN_ACK_WIRE)/build/geos/synack.cvt $(SYN_ACK_WIRE)/build/geos/synack-help.cvt)

all: $(ATR)

apps:
	$(MAKE) -C $(APPS_DIR) PLATFORM=atari FN_SERVER='$(FN_SERVER)' GEOS_ATARI='$(GEOS_ATARI)'

geos:
	@test -d $(GEOS_ATARI) || { echo "no geos-atari at $(GEOS_ATARI): GEOS_ATARI=dir"; exit 1; }
	$(MAKE) -C $(GEOS_ATARI) bigsio

$(ATR): apps geos $(CALENDAR) $(TOOLS_DOC) | $(BUILD)
	$(PYTHON) $(GEOS_ATARI)/tools/mkbigatr.py --name FUJINET --xex $(XEX) -o $@ $(APP_CVT) $(CALENDAR) $(DISK_CVT) \
	    "$(NOTEPAD)" $(TOOLS_DOC) $(SYNACK_CVT)
	$(PYTHON) $(GEOS_ATARI)/tools/geosimg.py check $@

data: $(BUILD)/DATA.ATR

$(BUILD)/DATA.ATR: | geos $(BUILD)
	$(PYTHON) $(GEOS_ATARI)/tools/mkbigatr.py --name DATA --xex $(XEX) -o $@
	$(PYTHON) $(GEOS_ATARI)/tools/geosimg.py check $@

$(CALENDAR): $(GEOS_ATARI)/ramdisk/cvt-320k/CALENDAR.CVT ../../tools/calendar2000.py | $(BUILD)
	$(PYTHON) ../../tools/calendar2000.py "$<" $@

$(TOOLS_DOC): ../../docs/user/tools.md ../../tools/md2geowrite.py | $(BUILD)
	$(PYTHON) ../../tools/md2geowrite.py $< --name "PC Tools" -o $@

packages: apps
	mkdir -p ../../server/packages/atari
	cp $(APP_CVT) $(STORE_CVT) ../../server/packages/atari/
	@test -n "$(SYNACK_CVT)" || echo "no SYN-ACK WIRE: make -C $(SYN_ACK_WIRE) geos build/geos/synack-help.cvt"
	for f in $(SAMPLES) $(SYNACK_CVT); do b=$$(basename "$$f"); cp "$$f" "../../server/packages/atari/$${b%.*}.cvt"; done

test-printer: apps geos
	$(PYTHON) tests/run_prntest.py --keep $(BUILD)/test-printer

APP ?= headlines
AT  ?= 75
test-app: apps geos
	$(PYTHON) tests/run_app.py $(APPS_DIR)/build/atari/$(APP).cvt --at $(AT) \
	    $(if $(PRESS),--press $(PRESS)) $(if $(CLICK),--click $(CLICK)) --keep $(BUILD)/test-$(APP)

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)

.PHONY: all apps geos packages data test-app test-printer clean
