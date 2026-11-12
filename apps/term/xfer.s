; FujiNet Terminal, record 6 (xfer.c): XMODEM's check of a block, CRC-16 or the arithmetic checksum.
;
; unsigned __fastcall__ xm_check(const unsigned char *p, unsigned len): xm_crc set, the CRC-16 (XMODEM's: the CCITT
; polynomial $1021, from 0, high bit first); not, the sum of the bytes (its low byte). The CRC a byte at a time
; without a table (Greg Cook's, 6502.org): the 512-byte table it replaced didn't fit in the record.

        .export _xm_check
        .import popax, _xm_crc
        .importzp ptr1, tmp1, tmp2, tmp3, tmp4

        .segment "OVERLAY6"

_xm_check:
        sta tmp3                ; len
        stx tmp4
        jsr popax
        sta ptr1
        stx ptr1+1
        lda #0
        sta tmp1                ; the CRC's low byte (or the sum)
        sta tmp2                ; its high byte
@loop:  lda tmp3
        ora tmp4
        beq @done
        ldy #0
        lda (ptr1),y
        ldx _xm_crc
        bne @crc
        clc                     ; the checksum
        adc tmp1
        sta tmp1
        jmp @next
@crc:   eor tmp2                ; the byte into the high byte
        sta tmp2
        lsr                     ; the x^12 term's top
        lsr
        lsr
        lsr
        tax
        asl                     ; the x^5 term's top
        eor tmp1
        sta tmp1
        txa
        eor tmp2
        sta tmp2
        asl                     ; the rest, fed back from x^12
        asl
        asl
        tax
        asl
        asl
        eor tmp2                ; x^5's bottom
        tay
        txa
        rol                     ; x^12's bottom, x^5's middle
        eor tmp1
        sta tmp2                ; the bytes swapped
        sty tmp1
@next:  inc ptr1
        bne :+
        inc ptr1+1
:       lda tmp3
        bne :+
        dec tmp4
:       dec tmp3
        jmp @loop
@done:  lda tmp1
        ldx tmp2
        rts
