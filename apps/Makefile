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
# News's and Weather's fonts, a language's letters with accents each (common/font.c): "FujiNet Fonts", made from
# GEOS's system font in geos-atari's kernal (the same on every GEOS) by ../tools/mkfont.py: no copy kept here
GEOS_ATARI ?= ../../geos-atari
FONT_APPS = news weather
# the Text Scrap (common/scrap.c, a 1K buffer): only where it's used
SCRAP_APPS = fconfig
# the password dialog (common/password.c)
PASS_APPS = wifi term
APPS      = fconfig wifi news weather store
# common/memset.s: cc65's GEOS memset is GEOS's FillRam, which takes memset's arguments wrongly (a wrong destination,
# a byte left on the C stack)
COMMON    = common/fujinet.c common/ui.c common/prefs.c common/disk.s common/memset.s
HEADERS   = $(wildcard common/*.h transport/$(PLATFORM)/*.h)
CFLAGS    = -t $(TARGET) -O -I common -I transport/$(PLATFORM) -I $(ICONS) -DFN_SERVER='"$(FN_SERVER)"'

all: $(foreach a,$(APPS),$(BUILD)/$(a).cvt) $(BUILD)/epson.cvt $(BUILD)/fonts.cvt

# the server the apps were built for: a change rebuilds them all (FN_SERVER is compiled in)
$(BUILD)/fn_server: FORCE | $(BUILD)
	@echo '$(FN_SERVER)' | cmp -s - $@ || echo '$(FN_SERVER)' > $@

$(ICONS)/%.raw: icons/%.txt ../tools/mkicon.py | $(ICONS)
	$(PYTHON) ../tools/mkicon.py raw $< $@

# the Weather app's pictures
$(ICONS)/wx.h: icons/wx.txt ../tools/mkicon.py | $(ICONS)
	$(PYTHON) ../tools/mkicon.py c $< $@
$(BUILD)/weather.cvt: $(ICONS)/wx.h

$(BUILD)/fonts.cvt: $(GEOS_ATARI)/kernal/bswfont/bswfont.s ../tools/mkfont.py ../server/geosnet/charset.py \
                    ../server/geosnet/regional.py | $(BUILD)
	$(PYTHON) ../tools/mkfont.py $< $@

define app
$(BUILD)/$(1).cvt: $(1)/$(1).c $(1)/$(1).grc $(ICONS)/$(1).raw $(COMMON) common/font.c common/scrap.c common/password.c \
                   $(TRANSPORT) $(HEADERS) \
                   $(BUILD)/fn_server | $(BUILD)
	$(CL65) $(CFLAGS) -m $(BUILD)/$(1).map -o $$@ $(1)/$(1).grc $(1)/$(1).c $(COMMON) $(TRANSPORT) \
	    $(if $(filter $(1),$(FONT_APPS)),common/font.c) $(if $(filter $(1),$(SCRAP_APPS)),common/scrap.c) \
	    $(if $(filter $(1),$(PASS_APPS)),common/password.c)
	rm -f $(1)/*.o common/*.o transport/*/*.o
endef
$(foreach a,$(APPS),$(eval $(call app,$(a))))

# the FujiNet Terminal (docs/terminal.md): its font from Ice-T's (term/font), and the feasibility test
$(BUILD)/vtfont.s: term/font/vt.fnt ../tools/mkvtfont.py | $(BUILD)
	$(PYTHON) ../tools/mkvtfont.py $< $@

TERM_SRC = term/screen.c term/screen.s $(BUILD)/vtfont.s

term: $(BUILD)/term.cvt
$(BUILD)/term.cvt: term/term.c term/term.grc term/screen.c term/screen.s term/screen.h $(BUILD)/vtfont.s \
                   $(ICONS)/term.raw common/password.c $(COMMON) $(TRANSPORT) $(HEADERS) | $(BUILD)
	$(CL65) $(CFLAGS) -I term -m $(BUILD)/term.map -Ln $(BUILD)/term.lbl -o $@ term/term.grc term/term.c \
	    $(TERM_SRC) common/password.c $(COMMON) $(TRANSPORT)
	rm -f term/*.o common/*.o transport/*/*.o $(BUILD)/*.o

termtest: $(BUILD)/termtest.cvt
$(BUILD)/termtest.cvt: term/termtest.c term/termtest.grc term/screen.c term/screen.s term/screen.h $(BUILD)/vtfont.s \
                       $(ICONS)/term.raw $(COMMON) $(TRANSPORT) $(HEADERS) | $(BUILD)
	$(CL65) $(CFLAGS) -I term -m $(BUILD)/termtest.map -Ln $(BUILD)/termtest.lbl -o $@ term/termtest.grc \
	    term/termtest.c term/screen.c term/screen.s $(BUILD)/vtfont.s $(COMMON) $(TRANSPORT)
	rm -f term/*.o common/*.o transport/*/*.o $(BUILD)/*.o

# the printer driver: printer/epson.s, the platform's printer in transport/<platform>/prn.inc; at $7900
$(BUILD)/epson.cvt: printer/epson.s printer/epson.grc transport/$(PLATFORM)/prn.inc $(ICONS)/epson.raw | $(BUILD)
	$(CL65) -t $(TARGET) -C geos-c-prn.cfg --asm-include-dir transport/$(PLATFORM) -m $(BUILD)/epson.map \
	    -Ln $(BUILD)/epson.lbl -o $@ printer/epson.grc printer/epson.s
	rm -f printer/*.o

$(BUILD) $(ICONS):
	mkdir -p $@

clean:
	rm -rf build */*.o transport/*/*.o

.PHONY: all clean term termtest FORCE
.SECONDARY:
