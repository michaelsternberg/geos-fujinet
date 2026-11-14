; FujiNet Terminal: the 80x25 text screen of 4x8 characters, straight into GEOS's Atari screen memory
;
; GEOS on the Atari (geos-atari) keeps its 320x200 hi-res screen linear at $A038, 40 bytes a line (README-Atari.md),
; so a text row is 320 bytes and a column is one nibble of a byte. Rows 0-23 are the terminal, row 24 the status
; line. The glyphs are tools/mkvtfont.py's: _vt_font (0-127, Ice-T's VT100 font) 8 planes, both nibbles in each
; byte; _vt_hi (128-255: the user's language's letters, or the IBM PC set, record 5's) two to a byte, unpacked
; into the planes' slot 128 to be drawn.
;
; C calls: scr_row, scr_col, scr_attr (and scr_top, scr_bot for scrolling) are set first, then
;   scr_putc(glyph)        a glyph at scr_row/scr_col (scr_attr: bit 0 inverse, bit 1 underline)
;   scr_clrrow(row)        a row blank
;   scr_clear()            the whole screen blank
;   scr_open()             the terminal's own display list (1: done, 0: GEOS's isn't where it should be, and the
;                          scrolls copy memory instead)
;   scr_close()            GEOS's display list again; the rows are put back in order first (scr_close in C)
;   scr_scroll()           rows scr_top+1..scr_bot one row up, scr_bot blank (scr_count rows: with the
;                          terminal's display list on, set to n for n rows at once; it's 0 again after)
;   scr_rscroll()          rows scr_top..scr_bot-1 one row down, scr_top blank (and scr_count)
;   scr_color(bg, fg)      the background (hue and brightness) and the text's brightness, GTIA directly
;   frames_on/frames_off   scr_frames counts frames (GEOS's intBotVector) in between, for timing
; Blank is pixels off: the background colour.
;
; 40 columns (scr_wide $80: ATASCII, record 7): rows 0-23 have a cell a byte across, drawn from the Atari's own
; font (copied out of its OS ROM at FONT40: atascii.s); the glyph is an ATASCII character, bit 7 inverse. The status
; line stays 80 columns. The screen memory and its rows are the same either way: only a cell's width differs.
;
; Scrolling: hi-res ANTIC DMA takes about 40% of the CPU, so copying 7K for one scroll takes ~90 ms. With
; scr_open, each of the 200 lines has its own LMS in a display list of the terminal's, and a row's address is in
; scr_rowlo/scr_rowhi: a scroll turns the rows round in those tables, rewrites the moved rows' LMS addresses and
; clears one row (a few ms). The rows aren't in screen order in memory then, so GEOS can't draw on the screen until
; scr_close (in C: it puts the rows back in order) has given it back its own display list.

        .include "zeropage.inc"
        .import _vt_font, _vt_hi, popa

        .export _scr_row, _scr_col, _scr_attr, _scr_top, _scr_bot, _scr_count
        .export _scr_putc, _scr_clrrow, _scr_clear, _scr_scroll, _scr_rscroll, _scr_color
        .export _scr_frames, _frames_on, _frames_off
        .export _scr_open, _scr_dlmode, _scr_geosdl, _scr_rowlo, _scr_rowhi, _scr_dlstart, _scr_wide

FONT40  = $6000 + 80 * 24       ; the ROM font at 40 columns: where the 80 columns' attributes are (term.h's SH_ATR)

SCREEN  = $a038
ROWS    = 25
GLYPHS  = 129                   ; (tools/mkvtfont.py: 0-127, and 128 an upper glyph unpacked)
COLPF1  = $d017                 ; the text's brightness (hi-res: its hue is the background's)
COLPF2  = $d018                 ; the background
INTBOT  = $849f                 ; GEOS intBotVector: called every frame
DLISTL  = $d402
VCOUNT  = $d40b
GEOSDL  = $c026                 ; geos-atari's display list (kernal/hw/displaylist.s, the kernal's header area)
DLSIZE  = 3 + 200 * 3 + 3
; the display list: in the programs' free RAM ($6000-$7BFF, platform.h's FREE_RAM), after what term.c keeps there
; (ANTIC reads main RAM there also while GEOS has a bank of the 130XE's in: its PORTB values keep bit 5 set). At a
; 1K boundary, which a display list can't cross.
dlbuf   = $7000

        .bss
_scr_row:    .res 1
_scr_col:    .res 1
_scr_attr:   .res 1
_scr_top:    .res 1
_scr_bot:    .res 1
_scr_count:  .res 1             ; scr_scroll/scr_rscroll: how many rows (0 taken as 1; back to 0 after)
_scr_frames: .res 2
oldbot:      .res 2
mask:        .res 1             ; the column's nibble
keep:        .res 1             ; the other nibble
inv:         .res 1             ; $ff: inverse
gl:          .res 8             ; an upper glyph's lines, unpacked
ul:          .res 1             ; $ff: underline
_scr_wide:   .res 1             ; $80: 40 columns (ATASCII)
pages:       .res 1
rest:        .res 1
_scr_dlmode: .res 1
_scr_dlstart:
dlstart:     .res 2             ; 1: the terminal's display list is on
dlrowlo:     .res ROWS          ; where a row's 8 LMS addresses are in the display list
dlrowhi:     .res ROWS
_scr_rowlo:  .res ROWS          ; a row's address: SCREEN + r * 320 until scrolled
_scr_rowhi:  .res ROWS

        .rodata
linlo:
        .repeat ROWS, r
        .byte <(SCREEN + r * 320)
        .endrepeat
linhi:
        .repeat ROWS, r
        .byte >(SCREEN + r * 320)
        .endrepeat
geossig:
        .byte $70, $70, $70, $4f, <SCREEN, >SCREEN
rowlo = _scr_rowlo
rowhi = _scr_rowhi

        .code

; void scr_putc(unsigned char glyph)
_scr_putc:
        bit _scr_wide
        bpl :+
        ldy _scr_row
        cpy #24                 ; (the status line: 80 columns still)
        bcs :+
        jmp putc40
:       tax
        ldy _scr_row
        lda _scr_col
        lsr a                   ; the byte: col / 2; C: an odd column, the low nibble
        php
        clc
        adc rowlo,y
        sta ptr1
        lda rowhi,y
        adc #0
        sta ptr1+1
        plp
        lda #$f0
        bcc :+
        lda #$0f
:       sta mask
        eor #$ff
        sta keep
        lda ptr1                ; ptr2 = ptr1 + 240: lines 6 and 7
        clc
        adc #240
        sta ptr2
        lda ptr1+1
        adc #0
        sta ptr2+1
        ldy #0
        lda _scr_attr
        lsr a
        bcc :+
        dey
:       sty inv
        ldy #0
        lsr a
        bcc :+
        dey
:       sty ul
        cpx #128                ; an upper glyph: unpacked into slot 128 first
        bcc :+
        jsr unpack
:
        .repeat 8, ln
        lda _vt_font + ln * GLYPHS,x
        .if ln = 7
        ora ul
        .endif
        eor inv
        and mask
        sta tmp1
        .if ln < 6
        ldy #ln * 40
        lda (ptr1),y
        and keep
        ora tmp1
        sta (ptr1),y
        .else
        ldy #(ln - 6) * 40
        lda (ptr2),y
        and keep
        ora tmp1
        sta (ptr2),y
        .endif
        .endrepeat
        rts

; glyph X (128-255) from _vt_hi into the planes' slot 128, its nibble in both; X 128 then. Uses tmp1-tmp4
unpack: txa
        and #$40
        sta tmp4                ; 0: the pair's high nibble
        txa
        and #$3f
        sta tmp2                ; tmp2/3 = _vt_hi + pair * 8
        lda #0
        sta tmp3
        .repeat 3
        asl tmp2
        rol tmp3
        .endrepeat
        lda tmp2
        clc
        adc #<_vt_hi
        sta tmp2
        lda tmp3
        adc #>_vt_hi
        sta tmp3
        ldy #7
@line:  lda (tmp2),y
        ldx tmp4
        beq :+
        asl a
        asl a
        asl a
        asl a
:       and #$f0
        sta tmp1
        lsr a
        lsr a
        lsr a
        lsr a
        ora tmp1
        sta gl,y
        dey
        bpl @line
        .repeat 8, ln
        lda gl + ln
        sta _vt_font + ln * GLYPHS + 128
        .endrepeat
        ldx #128
        rts

; scr_putc at 40 columns: A an ATASCII character (bit 7 inverse), drawn from the ROM font at FONT40 (the OS's
; internal order: ATASCII 0-31 at 64, 32-95 at 0, 96-127 as they are), a byte for each of its 8 lines; scr_attr
; bit 0 inverse (the cursor), bit 1 underline. Uses ptr4 (sh_draw has ptr3 and sreg)
putc40:
        tax
        and #$80                ; inverse: the character's bit 7, and scr_attr's bit 0
        beq :+
        lda #$ff
:       sta inv
        lda _scr_attr
        lsr a
        bcc :+
        lda inv
        eor #$ff
        sta inv
:       lda _scr_attr           ; (bit 1: underline)
        and #2
        beq :+
        lda #$ff
:       sta ul
        txa
        and #$7f
        cmp #$60                ; the internal code
        bcs @int
        cmp #$20
        bcs :+
        adc #$40                ; (C clear)
        bne @int
:       sbc #$20                ; (C set)
@int:   sta ptr4                ; ptr4 = FONT40 + code * 8
        lda #0
        sta ptr4+1
        .repeat 3
        asl ptr4
        rol ptr4+1
        .endrepeat
        lda ptr4
        clc
        adc #<FONT40
        sta ptr4
        lda ptr4+1
        adc #>FONT40
        sta ptr4+1
        ldy _scr_row            ; ptr1: the cell's byte on its first line; ptr2 that + 240 (lines 6, 7)
        lda _scr_col
        clc
        adc rowlo,y
        sta ptr1
        lda rowhi,y
        adc #0
        sta ptr1+1
        lda ptr1
        clc
        adc #240
        sta ptr2
        lda ptr1+1
        adc #0
        sta ptr2+1
        .repeat 8, ln
        ldy #ln
        lda (ptr4),y
        eor inv
        .if ln = 7
        ora ul
        .endif
        .if ln < 6
        ldy #ln * 40
        sta (ptr1),y
        .else
        ldy #(ln - 6) * 40
        sta (ptr2),y
        .endif
        .endrepeat
        rts

; void scr_clrrow(unsigned char row): 320 bytes of 0
_scr_clrrow:
        tay
        lda rowlo,y
        sta @a1+1
        sta @a2+1
        lda rowhi,y
        sta @a1+2
        sta @a2+2
        inc @a2+2               ; the second part: +256..+319
        lda #0
        ldx #0
@a1:    sta $ffff,x
        inx
        bne @a1
        ldx #63
@a2:    sta $ffff,x
        dex
        bpl @a2
        rts

; void scr_clear(void): the rows in screen order too, unless the terminal's display list is on
_scr_clear:
        lda _scr_dlmode
        bne :+
        jsr _scr_linear
:       lda #ROWS - 1
@l:     pha
        jsr _scr_clrrow
        pla
        sec
        sbc #1
        bpl @l
        rts

; void scr_linear(void): the row tables for rows in screen order
_scr_linear:
        ldx #ROWS - 1
:       lda linlo,x
        sta rowlo,x
        lda linhi,x
        sta rowhi,x
        dex
        bpl :-
        rts

; void scr_scroll(void)
_scr_scroll:
        lda _scr_dlmode
        bne @dl
        jmp copyscroll
@dl:
        ldx _scr_top            ; the rows' addresses one up, the top row's to the bottom
        lda rowlo,x
        pha
        lda rowhi,x
        pha
:       cpx _scr_bot
        beq :+
        lda rowlo+1,x
        sta rowlo,x
        lda rowhi+1,x
        sta rowhi,x
        inx
        bne :-
:       pla
        sta rowhi,x
        pla
        sta rowlo,x
        lda _scr_bot            ; the old top row blank before it's shown at the bottom
        jsr _scr_clrrow
        dec _scr_count          ; more rows: the display list once at the end
        beq :+
        bpl @dl
:       lda #0
        sta _scr_count
        jmp setlms

; void scr_rscroll(void)
_scr_rscroll:
        lda _scr_dlmode
        bne @dl
        jmp copyrscroll
@dl:
        ldx _scr_bot            ; the rows' addresses one down, the bottom row's to the top
        lda rowlo,x
        pha
        lda rowhi,x
        pha
:       cpx _scr_top
        beq :+
        lda rowlo-1,x
        sta rowlo,x
        lda rowhi-1,x
        sta rowhi,x
        dex
        bne :-                  ; (x > top >= 0 here)
:       pla
        sta rowhi,x
        pla
        sta rowlo,x
        lda _scr_top
        jsr _scr_clrrow
        dec _scr_count
        beq :+
        bpl @dl
:       lda #0
        sta _scr_count
        ; fall through

; rows scr_top..scr_bot's LMS addresses in the display list from the row tables
setlms:
        ldx _scr_top
@row:   lda dlrowlo,x
        sta ptr1
        lda dlrowhi,x
        sta ptr1+1
        lda rowlo,x
        sta tmp1
        lda rowhi,x
        sta tmp2
        ldy #0
@line:  lda tmp1
        sta (ptr1),y
        iny
        lda tmp2
        sta (ptr1),y
        iny
        iny                     ; the next LMS's address
        lda tmp1
        clc
        adc #40
        sta tmp1
        bcc :+
        inc tmp2
:       cpy #24
        bne @line
        cpx _scr_bot
        beq :+
        inx
        bne @row
:       rts

; unsigned char scr_open(void): the terminal's display list, a LMS for each line
_scr_open:
        ldx #5                  ; GEOS's display list where it should be?
:       lda GEOSDL,x
        cmp geossig,x
        beq :+
        lda #0                  ; no: scrolls copy memory
        rts
:       dex
        bpl :--
        jsr _scr_linear
        lda #<dlbuf             ; ptr1: the display list, not across a 1K boundary
        sta ptr1
        lda #>dlbuf
        sta ptr1+1
        and #3                  ; (dlbuf & $3ff) + DLSIZE > $400: from the next 1K
        cmp #>($400 - DLSIZE)
        bcc @fits
        bne @next
        lda ptr1
        cmp #<($400 - DLSIZE)
        bcc @fits
        beq @fits
@next:  lda #0
        sta ptr1
        lda ptr1+1
        and #$fc
        clc
        adc #4
        sta ptr1+1
@fits:  lda ptr1
        sta dlstart
        lda ptr1+1
        sta dlstart+1
        ldy #0
        lda #$70                ; 24 blank lines, as GEOS's
        sta (ptr1),y
        iny
        sta (ptr1),y
        iny
        sta (ptr1),y
        lda #3
        jsr addptr
        ldx #0                  ; each row: where its first LMS address is, then 8 x $4F lo hi
@row:   lda ptr1
        clc
        adc #1
        sta dlrowlo,x
        lda ptr1+1
        adc #0
        sta dlrowhi,x
        lda #8
        sta tmp1
@line:  ldy #0
        lda #$4f
        sta (ptr1),y
        lda #3
        jsr addptr
        dec tmp1
        bne @line
        inx
        cpx #ROWS
        bne @row
        ldy #0                  ; jump and wait for the vertical blank, to the start
        lda #$41
        sta (ptr1),y
        iny
        lda dlstart
        sta (ptr1),y
        iny
        lda dlstart+1
        sta (ptr1),y
        lda #0
        sta _scr_top
        lda #ROWS - 1
        sta _scr_bot
        jsr setlms
        jsr vblank
        lda dlstart
        sta DLISTL
        lda dlstart+1
        sta DLISTL+1
        lda #1
        sta _scr_dlmode
        rts

; void scr_geosdl(void): GEOS's display list again (the rows must be in screen order: scr_close in C)
_scr_geosdl:
        lda _scr_dlmode
        beq :+
        jsr vblank
        lda #<GEOSDL
        sta DLISTL
        lda #>GEOSDL
        sta DLISTL+1
        lda #0
        sta _scr_dlmode
:       rts

addptr: clc
        adc ptr1
        sta ptr1
        bcc :+
        inc ptr1+1
:       rts

; until the vertical blank (ANTIC is between frames, waiting at the display list's jump)
vblank:
:       lda VCOUNT
        cmp #124
        bcc :-
        rts

; the bytes of rows scr_top+1..scr_bot to row scr_top: (bot - top) * 320 bytes, from low to high
copyscroll:
        ldy _scr_top
        lda rowlo,y
        sta @dst+1
        lda rowhi,y
        sta @dst+2
        lda rowlo+1,y
        sta @src+1
        lda rowhi+1,y
        sta @src+2
        jsr count
        beq @tail
@page:  ldx #0
@src:   lda $ffff,x
@dst:   sta $ffff,x
        inx
        bne @src
        inc @src+2
        inc @dst+2
        dec pages
        bne @page
@tail:  ldx rest                ; the last part of a page, a multiple of 64
        beq @done
        lda @src+1
        sta @s2+1
        lda @src+2
        sta @s2+2
        lda @dst+1
        sta @d2+1
        lda @dst+2
        sta @d2+2
        ldx #0
@s2:    lda $ffff,x
@d2:    sta $ffff,x
        inx
        cpx rest
        bne @s2
@done:  lda _scr_bot
        jmp _scr_clrrow

; the bytes of rows scr_top..scr_bot-1 to one row lower: from high to low
copyrscroll:
        ldy _scr_bot            ; the last byte of row bot - 1 is rowaddr(bot) - 1: going down a page at a time
        lda rowlo,y             ; from the page below rowaddr(bot), x = 255..0
        sec
        sbc #0
        sta @src+1
        lda rowhi,y
        sbc #1
        sta @src+2
        ldy _scr_bot            ; dst = src + 320
        lda @src+1
        clc
        adc #<320
        sta @dst+1
        lda @src+2
        adc #>320
        sta @dst+2
        jsr count
        beq @tail
@page:  ldx #255
@src:   lda $ffff,x
@dst:   sta $ffff,x
        dex
        cpx #255
        bne @src
        dec @src+2
        dec @dst+2
        dec pages
        bne @page
@tail:  lda rest                ; the first part, a multiple of 64: the last 'rest' bytes of the page below
        beq @done
        lda @src+2
        sta @s2+2
        lda @dst+2
        sta @d2+2
        lda @src+1
        sta @s2+1
        lda @dst+1
        sta @d2+1
        ldx #255
@s2:    lda $ffff,x
@d2:    sta $ffff,x
        dex
        txa
        clc
        adc rest
        bcs @s2                 ; until x = 255 - rest
@done:  lda _scr_top
        jmp _scr_clrrow

; pages, rest = (scr_bot - scr_top) * 320 = n * 256 + n * 64; Z: no whole pages
count:
        lda _scr_bot
        sec
        sbc _scr_top
        sta pages               ; n pages ...
        asl a
        asl a
        asl a
        asl a
        asl a
        asl a                   ; ... and n * 64 more: whole pages of it to 'pages'
        sta rest
        lda _scr_bot
        sec
        sbc _scr_top
        lsr a
        lsr a                   ; n * 64 / 256
        clc
        adc pages
        sta pages
        rts

; void scr_color(unsigned char bg, unsigned char fg)
_scr_color:
        sta COLPF1
        jsr popa
        sta COLPF2
        rts

; the frame counter
_frames_on:
        lda #0
        sta _scr_frames
        sta _scr_frames+1
        lda INTBOT
        sta oldbot
        lda INTBOT+1
        sta oldbot+1
        sei
        lda #<tick
        sta INTBOT
        lda #>tick
        sta INTBOT+1
        cli
        rts

_frames_off:
        sei
        lda oldbot
        sta INTBOT
        lda oldbot+1
        sta INTBOT+1
        cli
        rts

tick:   inc _scr_frames
        bne :+
        inc _scr_frames+1
:       lda oldbot
        ora oldbot+1
        beq :+
        jmp (oldbot)
:       rts


