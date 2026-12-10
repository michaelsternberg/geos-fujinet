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
PLATLIB    = transport/atari/frames.s
endif
ifndef TARGET
$(error PLATFORM=$(PLATFORM): only atari so far)
endif

BUILD     = build/$(PLATFORM)
ICONS     = build/icons
# Headlines' and Weather's fonts, a language's letters with accents each (common/font.c): "FujiNet Fonts", made from
# GEOS's system font in geos-atari's kernal (the same on every GEOS) by ../tools/mkfont.py: no copy kept here
GEOS_ATARI ?= ../../geos-atari
APPS      = fconfig config clock wifi headlines scores weather store atrexport atrimport filecopy cvtinst
# apps/common as a library: a program gets only the modules it uses (the list, the prefs, the fonts, the Text Scrap,
# the password dialog...). memset.s is linked as it is: cc65's GEOS memset is GEOS's FillRam, which takes memset's
# arguments wrongly (a wrong destination, a byte left on the C stack), and this one must win over it
LIBSRC    = common/fujinet.c common/slots.c common/net.c common/http.c common/ui.c common/uinet.c common/uiwin.c common/uiwrap.c common/uilist.c common/uibar.c common/article.c common/prefs.c common/font.c common/scrap.c \
            common/password.c common/datafile.c common/cvt.c common/disk.s $(PLATLIB)
COMMON    = $(BUILD)/common.lib common/memset.s
HEADERS   = $(wildcard common/*.h transport/$(PLATFORM)/*.h)
CFLAGS    = -t $(TARGET) -O -I common -I transport/$(PLATFORM) -I $(ICONS) -DFN_SERVER='"$(FN_SERVER)"'

all: $(foreach a,$(APPS),$(BUILD)/$(a).cvt) $(BUILD)/term.cvt $(BUILD)/reader.cvt $(BUILD)/books.cvt $(BUILD)/epson.cvt \
     $(BUILD)/fonts.cvt

# the server the apps were built for: a change rebuilds them all (FN_SERVER is compiled in)
$(BUILD)/fn_server: FORCE | $(BUILD)
	@echo '$(FN_SERVER)' | cmp -s - $@ || echo '$(FN_SERVER)' > $@

$(ICONS)/%.raw: icons/%.txt ../tools/mkicon.py | $(ICONS)
	$(PYTHON) ../tools/mkicon.py raw $< $@

# the data files' icons (common/prefs.c: FujiNet Prefs; term/lang.c: Terminal Prefs; term/pb.c: Phone Book;
# term/xfer.c: a file received)
$(ICONS)/%_icon.h: icons/%.txt ../tools/mkicon.py | $(ICONS)
	$(PYTHON) ../tools/mkicon.py array $< $@ $*_icon

# the Weather app's pictures
$(ICONS)/wx.h: icons/wx.txt ../tools/mkicon.py | $(ICONS)
	$(PYTHON) ../tools/mkicon.py c $< $@
$(BUILD)/weather.cvt: $(ICONS)/wx.h
# ATR Import's disk images' icon
$(BUILD)/atrimport.cvt: $(ICONS)/atrimage_icon.h
$(BUILD)/filecopy.cvt: $(ICONS)/download_icon.h

$(BUILD)/fonts.cvt: $(GEOS_ATARI)/kernal/bswfont/bswfont.s ../tools/mkfont.py ../server/geosnet/charset.py \
                    ../server/geosnet/regional.py | $(BUILD)
	$(PYTHON) ../tools/mkfont.py $< $@

$(BUILD)/common.lib: $(LIBSRC) $(HEADERS) $(ICONS)/prefs_icon.h $(BUILD)/fn_server | $(BUILD)
	mkdir -p $(BUILD)/lib
	rm -f $@ $(BUILD)/lib/*.o
	for f in $(LIBSRC); do $(CL65) $(CFLAGS) -c -o $(BUILD)/lib/$$(basename $$f).o $$f || exit 1; done
	ar65 r $@ $(BUILD)/lib/*.o

# a program with its own memory layout has <name>/<name>.cfg (headlines: into FREE_RAM)
define app
$(BUILD)/$(1).cvt: $(1)/$(1).c $(1)/$(1).grc $(ICONS)/$(1).raw $(COMMON) $(TRANSPORT) $(HEADERS) \
                   $(wildcard $(1)/$(1).cfg) $(BUILD)/fn_server | $(BUILD)
	$(CL65) $(CFLAGS) $(if $(wildcard $(1)/$(1).cfg),-C $(1)/$(1).cfg) -m $(BUILD)/$(1).map -o $$@ $(1)/$(1).grc \
	    $(1)/$(1).c $(TRANSPORT) $(COMMON)
	rm -f $(1)/*.o common/*.o transport/*/*.o
endef
$(foreach a,$(APPS),$(eval $(call app,$(a))))

# the FujiNet Terminal (docs/terminal.md): its font from Ice-T's (term/font), and the feasibility test
$(BUILD)/vtfont.s: term/font/vt.fnt ../tools/mkvtfont.py | $(BUILD)
	$(PYTHON) ../tools/mkvtfont.py $< $@

# the languages' letters (term/font/lang.txt, record 5's lang.c)
$(BUILD)/vtlang.h: term/font/lang.txt ../tools/mkvtlang.py | $(BUILD)
	$(PYTHON) ../tools/mkvtlang.py $< $@

# the font's upper half for each character set (record 5's lang.c): Ice-T's two-letter glyphs and Western Europe's
# letters (its IBM PC font's, and term/font/west.txt's), its IBM PC font; and the Latin-1 letters' glyphs (emu.c)
$(BUILD)/vthi.h: term/font/vtibm.fnt term/font/west.txt ../tools/mkvtfont.py | $(BUILD)
	$(PYTHON) ../tools/mkvtfont.py hi term/font/vtibm.fnt term/font/west.txt $@

TERM_SRC = term/screen.c term/screen.s term/shadow.s term/emucall.s $(BUILD)/vtfont.s

# A VLIR program (term/term.h): record 1's files (and the list's and the window's, its own copies: only the phone
# book has them, so they aren't in the resident part), record 2's and record 3's compiled
# into OVERLAY1, OVERLAY2 and OVERLAY3 (the password dialog is the library's, in record 0); term.cfg puts the C stack in FREE_RAM, and the program's C files' zeroed data
# (--bss-name FARBSS: not the library's) after it. grc65 is run here, not by cl65, which would
# write term/term.h over the program's own
TERM_REC1 = term/conn.c term/pb.c common/uilist.c common/uiwin.c
TERM_REC3 = term/opts.c term/pbedit.c term/crypt.c
TERM_REC5 = term/lang.c term/help.c
# (save_data, common/datafile.c, is records 5's and 6's: each has a copy, 6's named x_save_data, not in record 0)
TERM_REC6 = term/xfer.c term/xfer.s
TERM_REC8 = term/xask.c common/uilist.c
# record 8's own copy of the list (the phone book's is record 1's), its names changed so that both link
XLIST     = -Dui_list_init=x_list_init -Dui_list_draw=x_list_draw -Dui_list_scroll=x_list_scroll \
            -Dui_list_click=x_list_click -Dui_list_key=x_list_key -Dui_text_fit=x_text_fit
# records 2 and 4: the terminal, emu.c and vt.s built twice, VT100 only and ADM-3A only, their public names prefixed
# (v_, a_) so that both link; record 0 calls them through each record's jump table (term/emujump.s, emucall.s)
TERM_REC2 = term/emu.c term/vt.s term/emujump.s
EMU_SYMS  = term_byte term_bytes term_skipped term_opts term_reset keypad key_send emu_text emu_gfx
EMU_VT    = -DEMU_VT $(foreach s,$(EMU_SYMS),-D$(s)=v_$(s))
EMU_ADM   = -DEMU_ADM $(foreach s,$(EMU_SYMS),-D$(s)=a_$(s))
# record 7: ATASCII (term/atascii.c, atascii.s), the same functions, prefixed t_
TERM_REC7 = term/atascii.c term/atascii.s
EMU_ATA   = $(foreach s,$(EMU_SYMS),-D$(s)=t_$(s))
term: $(BUILD)/term.cvt
$(BUILD)/term.cvt: term/term.c term/term.h term/term.grc term/term.cfg term/screen.c term/screen.s term/screen.h term/shadow.s \
                   term/emucall.s $(TERM_REC1) $(TERM_REC2) $(TERM_REC3) $(TERM_REC5) $(TERM_REC6) $(TERM_REC7) $(TERM_REC8) $(BUILD)/vtfont.s $(BUILD)/vtlang.h $(BUILD)/vthi.h $(ICONS)/download_icon.h $(ICONS)/term.raw $(ICONS)/termprefs_icon.h $(ICONS)/phonebook_icon.h $(COMMON) \
                   $(TRANSPORT) $(HEADERS) \
                   | $(BUILD)
	grc65 -t $(TARGET) -o $(BUILD)/termres.h -s $(BUILD)/termres.s term/term.grc
	mkdir -p $(BUILD)/term
	rm -f $(BUILD)/term/*.o
	for f in $(TERM_REC1); do $(CL65) $(CFLAGS) -I term --code-name OVERLAY1 --rodata-name OVERLAY1 --bss-name FARBSS -c \
	    -o $(BUILD)/term/$$(basename $$f).o $$f || exit 1; done
	$(CL65) $(CFLAGS) -I term -I $(BUILD) --code-name OVERLAY2 --rodata-name OVERLAY2 --bss-name FARBSS $(EMU_VT) -c \
	    -o $(BUILD)/term/emu-vt.o term/emu.c
	$(CL65) $(CFLAGS) -I term --code-name OVERLAY4 --rodata-name OVERLAY4 --bss-name FARBSS $(EMU_ADM) -c \
	    -o $(BUILD)/term/emu-adm.o term/emu.c
	$(CL65) -t $(TARGET) -c -o $(BUILD)/term/vt-vt.o term/vt.s
	$(CL65) -t $(TARGET) --asm-define EMU_ADM -c -o $(BUILD)/term/vt-adm.o term/vt.s
	for f in $(TERM_REC5) common/datafile.c; do $(CL65) $(CFLAGS) -I term -I $(BUILD) --code-name OVERLAY5 \
	    --rodata-name OVERLAY5 --bss-name FARBSS -c -o $(BUILD)/term/$$(basename $$f).o $$f || exit 1; done
	for f in term/xfer.c common/datafile.c; do $(CL65) $(CFLAGS) -I term --code-name OVERLAY6 --rodata-name OVERLAY6 \
	    --bss-name FARBSS -Dsave_data=x_save_data -c -o $(BUILD)/term/x$$(basename $$f).o $$f || exit 1; done
	$(CL65) -t $(TARGET) -c -o $(BUILD)/term/xfer.s.o term/xfer.s
	$(CL65) $(CFLAGS) -I term --code-name OVERLAY8 --rodata-name OVERLAY8 --bss-name FARBSS $(XLIST) -c \
	    -o $(BUILD)/term/xask.c.o term/xask.c
	$(CL65) $(CFLAGS) --code-name OVERLAY8 --rodata-name OVERLAY8 --bss-name FARBSS $(XLIST) -c \
	    -o $(BUILD)/term/xlist.c.o common/uilist.c
	$(CL65) -t $(TARGET) -c -o $(BUILD)/term/jump-vt.o term/emujump.s
	$(CL65) -t $(TARGET) --asm-define EMU_ADM -c -o $(BUILD)/term/jump-adm.o term/emujump.s
	$(CL65) $(CFLAGS) -I term --code-name OVERLAY7 --rodata-name OVERLAY7 --bss-name FARBSS $(EMU_ATA) -c \
	    -o $(BUILD)/term/atascii.c.o term/atascii.c
	$(CL65) -t $(TARGET) -c -o $(BUILD)/term/atascii.s.o term/atascii.s
	$(CL65) -t $(TARGET) --asm-define EMU_ATASCII -c -o $(BUILD)/term/jump-ata.o term/emujump.s
	for f in $(TERM_REC3); do $(CL65) $(CFLAGS) -I term --code-name OVERLAY3 --rodata-name OVERLAY3 --bss-name FARBSS -c \
	    -o $(BUILD)/term/$$(basename $$f).o $$f || exit 1; done
	$(CL65) $(CFLAGS) -I term -I $(BUILD) -C term/term.cfg --bss-name FARBSS -m $(BUILD)/term.map -Ln $(BUILD)/term.lbl -o $@ \
	    $(BUILD)/termres.s term/term.c $(TERM_SRC) $(BUILD)/term/*.o $(TRANSPORT) $(COMMON)
	rm -f term/*.o common/*.o transport/*/*.o $(BUILD)/*.o

# FujiNet Reader (reader/reader.h): a VLIR program, a screen per record, records 1 to 4 built into OVERLAY1-4 (their
# code and constants, and their zeroed data at the overlay area's end, OVBSSn: what must outlive the record is
# put in record 0's BSS by the file itself). grc65 is run here, as for the Terminal
# the list (common/uilist.c) isn't record 0's: records 1 and 2 have a copy each (record 2's names changed so that
# both link), record 3 the page's scroll bar (common/uibar.c)
READER_REC1 = reader/feeds.c common/uilist.c
READER_REC2 = reader/stories.c common/uilist.c
READER_REC3 = reader/post.c common/uibar.c
READER_REC4 = reader/print.c
READER_REC5 = reader/help.c
READER_DEF2 = -Dui_list_init=s_list_init -Dui_list_draw=s_list_draw -Dui_list_scroll=s_list_scroll \
              -Dui_list_click=s_list_click -Dui_list_key=s_list_key
READER_DEF3 =
reader: $(BUILD)/reader.cvt
$(BUILD)/reader.cvt: reader/reader.c reader/reader.h reader/reader.grc reader/reader.cfg $(READER_REC1) $(READER_REC2) \
                     $(READER_REC3) $(READER_REC4) $(READER_REC5) $(ICONS)/reader.raw $(ICONS)/reader_icon.h $(COMMON) $(TRANSPORT) $(HEADERS) $(BUILD)/fn_server | $(BUILD)
	grc65 -t $(TARGET) -o $(BUILD)/readerres.h -s $(BUILD)/readerres.s reader/reader.grc
	mkdir -p $(BUILD)/reader
	rm -f $(BUILD)/reader/*.o
	for r in 1 2 3 4 5; do for f in $$(case $$r in 1) echo $(READER_REC1);; 2) echo $(READER_REC2);; 3) echo $(READER_REC3);; \
	    4) echo $(READER_REC4);; 5) echo $(READER_REC5);; esac); do \
	    $(CL65) $(CFLAGS) -I reader --code-name OVERLAY$$r --rodata-name OVERLAY$$r --bss-name OVBSS$$r \
	    $$(case $$r in 2) echo '$(READER_DEF2)';; 3) echo '$(READER_DEF3)';; esac) -c \
	    -o $(BUILD)/reader/$$r-$$(basename $$f).o $$f || exit 1; done; done
	$(CL65) $(CFLAGS) -I reader -I $(BUILD) -C reader/reader.cfg -m $(BUILD)/reader.map -o $@ $(BUILD)/readerres.s \
	    reader/reader.c $(BUILD)/reader/*.o $(TRANSPORT) $(COMMON)
	rm -f reader/*.o common/*.o transport/*/*.o $(BUILD)/*.o

# FujiNet Books (books/books.h): a VLIR program as the Reader is, records 1-10 built into OVERLAY1-10; the
# reading fonts (books/bookfont.h, record 3, and books/sansfont.h, record 10: data only) made by
# ../tools/mkbookfont.py from X11's New Century Schoolbook and Lucida Sans, with their widths for the server
# (../server/geosnet/bookfont.json, sansfont.json; sysfont.json the system font's, ../tools/mkfont.py):
# `make bookfont` (all are kept in git). Record 4 runs
# once, as the program starts: it has the settings' code (common/prefs.c), its data in the record itself (more
# than OVBSS's room), so that record 0 has room for the lists (common/uilist.c, from common.lib)
BOOKS_REC1 = books/lists.c
BOOKS_REC2 = books/page.c
BOOKS_REC3 = books/bookfont.c
BOOKS_REC4 = books/start.c common/prefs.c
BOOKS_REC5 = books/help.c
BOOKS_REC6 = books/picture.c
BOOKS_REC7 = books/contents.c
BOOKS_REC8 = books/marks.c
BOOKS_REC9 = books/options.c
BOOKS_REC10 = books/sansfont.c
BOOKFONT_PCF ?= /usr/share/fonts/X11/75dpi/ncenR10.pcf.gz
SANSFONT_PCF ?= /usr/share/fonts/X11/75dpi/luRS10.pcf.gz
bookfont: ../tools/mkbookfont.py
	$(PYTHON) ../tools/mkbookfont.py $(BOOKFONT_PCF) bookfont books/bookfont.h ../server/geosnet/bookfont.json
	$(PYTHON) ../tools/mkbookfont.py $(SANSFONT_PCF) sansfont books/sansfont.h ../server/geosnet/sansfont.json
	$(PYTHON) ../tools/mkfont.py $(GEOS_ATARI)/kernal/bswfont/bswfont.s --widths ../server/geosnet/sysfont.json
books: $(BUILD)/books.cvt
$(BUILD)/books.cvt: books/books.c books/books.h books/books.grc books/books.cfg books/bookfont.h books/colors.s \
                    books/askpage.h books/fontload.h books/sansfont.h \
                    $(BOOKS_REC1) $(BOOKS_REC2) $(BOOKS_REC3) $(BOOKS_REC4) $(BOOKS_REC5) $(BOOKS_REC6) \
                    $(BOOKS_REC7) $(BOOKS_REC8) $(BOOKS_REC9) $(BOOKS_REC10) $(ICONS)/books.raw $(ICONS)/prefs_icon.h \
                    $(COMMON) $(TRANSPORT) $(HEADERS) $(BUILD)/fn_server | $(BUILD)
	grc65 -t $(TARGET) -o $(BUILD)/booksres.h -s $(BUILD)/booksres.s books/books.grc
	mkdir -p $(BUILD)/books
	rm -f $(BUILD)/books/*.o
	for r in 1 2 3 4 5 6 7 8 9 10; do for f in $$(case $$r in 1) echo $(BOOKS_REC1);; 2) echo $(BOOKS_REC2);; \
	    3) echo $(BOOKS_REC3);; 4) echo $(BOOKS_REC4);; 5) echo $(BOOKS_REC5);; 6) echo $(BOOKS_REC6);; \
	    7) echo $(BOOKS_REC7);; 8) echo $(BOOKS_REC8);; \
	    9) echo $(BOOKS_REC9);; 10) echo $(BOOKS_REC10);; esac); do \
	    bss=OVBSS$$r; [ $$r = 4 ] && bss=OVERLAY4; \
	    $(CL65) $(CFLAGS) -I books --code-name OVERLAY$$r --rodata-name OVERLAY$$r --data-name OVERLAY$$r \
	    --bss-name $$bss -c -o $(BUILD)/books/$$r-$$(basename $$f).o $$f || exit 1; done; done
	$(CL65) $(CFLAGS) -I books -I $(BUILD) -C books/books.cfg -m $(BUILD)/books.map -o $@ $(BUILD)/booksres.s \
	    books/books.c books/colors.s $(BUILD)/books/*.o $(TRANSPORT) $(COMMON)
	rm -f books/*.o common/*.o transport/*/*.o $(BUILD)/*.o

termtest: $(BUILD)/termtest.cvt
$(BUILD)/termtest.cvt: term/termtest.c term/termtest.grc term/screen.c term/screen.s term/screen.h $(BUILD)/vtfont.s \
                       $(ICONS)/term.raw $(COMMON) $(TRANSPORT) $(HEADERS) | $(BUILD)
	$(CL65) $(CFLAGS) -I term -m $(BUILD)/termtest.map -Ln $(BUILD)/termtest.lbl -o $@ term/termtest.grc \
	    term/termtest.c term/screen.c term/screen.s $(BUILD)/vtfont.s $(TRANSPORT) $(COMMON)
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
