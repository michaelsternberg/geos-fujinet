; FujiNet Terminal (records 2 and 4: assembled for each, -D EMU_ADM for 4): the fast path for what arrived (emu.c's term_bytes). Text is most of it: a run of
; printable characters is put in the screen copy and drawn here, without C's call per character.
;
;   emu_text(p, n)   p[0..n-1] from the cursor on, while they're printable (32-126): into the screen copy (as
;                    glyphs: emu_gfx set, 95-126 are DEC line drawing, vt_gfx) with cur_attr, drawn, the cursor
;                    moved on. It stops at the last column (wrap_next set: the next character goes on the next
;                    line, which C does) and returns how many it took; 0 when wrap_next was set already.
;
; Two characters share a byte of the screen (4 pixels each, the left one in the high nibble): from an even column
; on, pairs are drawn whole (put2: the byte made from both glyphs and stored, no reading back), about twice as fast
; as screen.s's scr_putc, which merges one nibble into what's there.

        .include "zeropage.inc"
        .import _cur_r, _cur_c, _cur_attr, _wrap_next, _scr_row, _scr_col, _scr_attr, _scr_putc
        .import _vt_font, _vt_gfx, _scr_rowlo, _scr_rowhi
        .import sh_ptrs, popax
; (the names emu.c has in each record: the Makefile's v_ and a_ prefixes)
.ifdef EMU_ADM
        .define _emu_text _a_emu_text
        .define _emu_gfx _a_emu_gfx
        .define OVERLAY "OVERLAY4"
.else
        .define _emu_text _v_emu_text
        .define _emu_gfx _v_emu_gfx
        .define OVERLAY "OVERLAY2"
.endif
        .export _emu_text, _emu_gfx

COLS    = 80
GLYPHS  = 136                   ; screen.s's font: 8 planes of GLYPHS bytes, the glyph in both nibbles

        .segment "FARBSS"               ; (the program's zeroed data: term.cfg)
_emu_gfx:       .res 1          ; DEC line drawing for 95-126
count:          .res 1
took:           .res 1
gla:            .res 1
glb:            .res 1
inv2:           .res 1          ; $ff inverse
ul2:            .res 1          ; $ff underline
pair:           .res 8

        .segment OVERLAY

; the glyph for character A: C clear, A the glyph; C set: not printable (X changed)
glyph:  cmp #32
        bcc @no
        cmp #127
        bcs @no
        ldx _emu_gfx
        beq @yes
        cmp #95
        bcc @yes
        tax
        lda _vt_gfx-95,x
@yes:   clc
        rts
@no:    sec
        rts

; unsigned char __fastcall__ emu_text(const unsigned char *p, unsigned char n)
_emu_text:
        sta count
        jsr popax
        sta ptr4
        stx ptr4+1
        lda _wrap_next
        beq :+
        lda #0
        tax
        rts
:       ldx _cur_r
        stx _scr_row
        jsr sh_ptrs             ; ptr3, sreg: the row in the copy
        lda _cur_attr
        sta _scr_attr
        ldx #0
        lsr a
        bcc :+
        dex
:       stx inv2
        ldx #0
        lsr a
        bcc :+
        dex
:       stx ul2
        lda #0
        sta took

@loop:  ldy took
        cpy count
        bne :+
        jmp @end
:       lda (ptr4),y
        jsr glyph
        bcc :+
        jmp @end
:       sta gla
        lda _cur_c              ; an even column and another printable character: a pair
        lsr a
        bcs @single
        iny
        cpy count
        beq @single
        lda (ptr4),y
        jsr glyph
        bcs @single
        sta glb
        ldy _cur_c
        lda gla
        sta (ptr3),y
        lda _cur_attr
        sta (sreg),y
        iny
        lda glb
        sta (ptr3),y
        lda _cur_attr
        sta (sreg),y
        jsr put2
        inc took
        inc took
        lda _cur_c
        cmp #COLS - 2
        beq @lastpair
        adc #2                  ; (C clear)
        sta _cur_c
        jmp @loop
@lastpair:
        lda #COLS - 1
        sta _cur_c
        bne @last               ; (always)

@single:
        ldy _cur_c
        lda gla
        sta (ptr3),y
        lda _cur_attr
        sta (sreg),y
        sty _scr_col
        lda gla
        jsr _scr_putc           ; (A, X, Y, ptr1, ptr2, tmp1)
        inc took
        lda _cur_c
        cmp #COLS - 1
        beq @last
        inc _cur_c
        jmp @loop
@last:  lda #1
        sta _wrap_next
@end:   lda took
        ldx #0
        rts

; gla and glb at the cursor's row, columns cur_c (even) and cur_c+1, with inv2 and ul2
put2:   ldy _cur_r
        lda _cur_c
        lsr a
        clc
        adc _scr_rowlo,y
        sta ptr1
        lda _scr_rowhi,y
        adc #0
        sta ptr1+1
        lda ptr1                ; ptr2 = ptr1 + 240: lines 6 and 7
        clc
        adc #240
        sta ptr2
        lda ptr1+1
        adc #0
        sta ptr2+1
        ldx gla
        .repeat 8, ln
        lda _vt_font + ln * GLYPHS,x
        and #$f0
        sta pair + ln
        .endrepeat
        ldx glb
        .repeat 8, ln
        lda _vt_font + ln * GLYPHS,x
        and #$0f
        ora pair + ln
        .if ln = 7
        ora ul2
        .endif
        eor inv2
        .if ln < 6
        ldy #ln * 40
        sta (ptr1),y
        .else
        ldy #(ln - 6) * 40
        sta (ptr2),y
        .endif
        .endrepeat
        rts
