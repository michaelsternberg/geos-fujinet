; FujiNet Terminal, record 7: the Atari's own font for 40 columns (ATASCII), copied out of its OS ROM.
;
; void atascii_font(void)   the ROM's 1K font ($E000, the OS's internal order) to FONT40, where screen.s draws 40
;                           columns from (the attributes' half of the screen copy, which 40 columns doesn't use)
;
; GEOS runs with the OS ROM out (PORTB bit 0): it's put in for the copy, as syn-ack-wire's GEOS version does it. The
; ROM covers $C000-$FFFF while it's in: its NMI vectors aren't GEOS's (no NMIs meanwhile), and GEOS's display list
; is at $C0xx in the RAM under it (ANTIC fetches nothing meanwhile: its DMA off from a vertical blank to the next,
; a frame blank). The font is the one the machine has: an XE's, an XL's, Altirra's in an emulator.

        .include "zeropage.inc"
        .export _atascii_font

PORTB   = $D301         ; bit 0: OS ROM in; bit 7: self-test ROM out
NMIEN   = $D40E
DMACTL  = $D400
VCOUNT  = $D40B
VBLANK  = 124           ; VCOUNT from here on: below the screen, PAL or NTSC
GEOS_DMACTL = %00111010 ; (geos-atari kernal/hw/hw1b.s)
GEOS_NMIEN  = %01000000 ; the vertical blank's
FONT40  = $6000 + 80 * 24

        .segment "OVERLAY7"

_atascii_font:
        php
        sei
        lda #0
        sta NMIEN
        jsr vblank
        lda #0
        sta DMACTL
        lda PORTB
        pha
        ora #$81                ; the OS ROM in, the self-test ROM out
        sta PORTB
        lda #<$E000
        sta ptr1
        lda #>$E000
        sta ptr1+1
        lda #<FONT40
        sta ptr2
        lda #>FONT40
        sta ptr2+1
        ldx #4
        ldy #0
:       lda (ptr1),y
        sta (ptr2),y
        iny
        bne :-
        inc ptr1+1
        inc ptr2+1
        dex
        bne :-
        pla
        sta PORTB
        jsr vblank
        lda #GEOS_DMACTL
        sta DMACTL
        lda #GEOS_NMIEN
        sta NMIEN
        plp
        rts

vblank: lda VCOUNT
        cmp #VBLANK
        bcc vblank
        rts
