; FujiNet Terminal (record 0): the screen copy's rows drawn fast (term.h: SH_CHR, SH_ATR, srow). The copy holds
; glyphs (screen.s's font: ASCII, and 0-31 and 128+ line drawing) and their attributes.
;
;   sh_ptrs                (asm) ptr3: the glyphs of the copy's row X, sreg: its attributes; A, Y changed
;   sh_draw()              cells sh_from..sh_to-1 of row sh_row drawn from the copy (C: set those first)

        .include "zeropage.inc"
        .import _srow, _scr_putc, _scr_row, _scr_col, _scr_attr
        .export sh_ptrs, _sh_draw, _sh_row, _sh_from, _sh_to

SH_CHR  = $6000
SH_ATR  = SH_CHR + 80 * 24
ROWS    = 24

        .bss
_sh_row:        .res 1
_sh_from:       .res 1
_sh_to:         .res 1

        .rodata
mul80lo:
        .repeat ROWS, i
        .byte <(i * 80)
        .endrepeat
mul80hi:
        .repeat ROWS, i
        .byte >(i * 80)
        .endrepeat

        .code

sh_ptrs:
        ldy _srow,x
        lda mul80lo,y
        sta ptr3
        clc
        adc #<SH_ATR
        sta sreg
        lda mul80hi,y
        adc #>SH_ATR
        sta sreg+1
        lda mul80hi,y
        clc
        adc #>SH_CHR            ; (<SH_CHR is 0)
        sta ptr3+1
        rts

; void sh_draw(void)
_sh_draw:
        ldx _sh_row
        stx _scr_row
        jsr sh_ptrs
        ldy _sh_from
@loop:  cpy _sh_to
        bcs @done
        sty _scr_col
        lda (sreg),y
        sta _scr_attr
        lda (ptr3),y
        jsr _scr_putc           ; (A, X, Y, ptr1, ptr2, tmp1)
        ldy _scr_col
        iny
        bne @loop
@done:  rts
