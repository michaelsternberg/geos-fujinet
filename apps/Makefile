# The FujiNet apps for GEOS: cc65 GEOS programs, one build per platform
#   make [PLATFORM=atari] [FN_SERVER=N:HTTPS://host]     build/<platform>/*.cvt
#
# apps/common is the same everywhere; apps/transport/<platform> reaches FujiNet (fn_present, fn_cmd) and says in
# platform.h what the platform has (device IDs, free memory). cc65's target: geos-cbm for the C64 and the Atari
# port of GEOS 64 (geos-atari), geos-apple for Apple GEOS.

PLATFORM  ?= atari
FN_SERVER ?= N:HTTP://localhost:8089
CL65      ?= cl65
PYTHON    ?= python3

ifeq ($(PLATFORM), atari)
TARGET     = geos-cbm
TRANSPORT  = transport/atari/transport.c transport/atari/sio.s
endif
ifndef TARGET
$(error PLATFORM=$(PLATFORM): only atari so far)
endif

BUILD     = build/$(PLATFORM)
ICONS     = build/icons
APPS      = fconfig wifi news weather store
COMMON    = common/fujinet.c common/ui.c common/prefs.c common/disk.s
HEADERS   = $(wildcard common/*.h transport/$(PLATFORM)/*.h)
CFLAGS    = -t $(TARGET) -O -I common -I transport/$(PLATFORM) -I $(ICONS) -DFN_SERVER='"$(FN_SERVER)"'

all: $(foreach a,$(APPS),$(BUILD)/$(a).cvt) $(BUILD)/epson.cvt

$(ICONS)/%.raw: icons/%.txt ../tools/mkicon.py | $(ICONS)
	$(PYTHON) ../tools/mkicon.py raw $< $@

# the Weather app's pictures
$(ICONS)/wx.h: icons/wx.txt ../tools/mkicon.py | $(ICONS)
	$(PYTHON) ../tools/mkicon.py c $< $@
$(BUILD)/weather.cvt: $(ICONS)/wx.h

define app
$(BUILD)/$(1).cvt: $(1)/$(1).c $(1)/$(1).grc $(ICONS)/$(1).raw $(COMMON) $(TRANSPORT) $(HEADERS) | $(BUILD)
	$(CL65) $(CFLAGS) -m $(BUILD)/$(1).map -o $$@ $(1)/$(1).grc $(1)/$(1).c $(COMMON) $(TRANSPORT)
	rm -f $(1)/*.o common/*.o transport/*/*.o
endef
$(foreach a,$(APPS),$(eval $(call app,$(a))))

# the printer driver: printer/epson.s, the platform's printer in transport/<platform>/prn.inc; at $7900
$(BUILD)/epson.cvt: printer/epson.s printer/epson.grc transport/$(PLATFORM)/prn.inc $(ICONS)/epson.raw | $(BUILD)
	$(CL65) -t $(TARGET) -C geos-c-prn.cfg --asm-include-dir transport/$(PLATFORM) -m $(BUILD)/epson.map \
	    -Ln $(BUILD)/epson.lbl -o $@ printer/epson.grc printer/epson.s
	rm -f printer/*.o

$(BUILD) $(ICONS):
	mkdir -p $@

clean:
	rm -rf build */*.o transport/*/*.o

.PHONY: all clean
.SECONDARY:
