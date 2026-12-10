; FujiNet Books: the screen's colours, GTIA's directly (as the Terminal's screen.s does)
;   void __fastcall__ screen_colors(unsigned char bg, unsigned char fg)
; bg: the background's hue and brightness (COLPF2); fg: the text's brightness (COLPF1: in hi-res its hue is the
; background's). GEOS's own: $9A, $94.
; The pointer (player 0) and the text prompt (player 1) go with the background, as the Terminal's do (term.c
; set_colors): its colour XOR $88, half the brightness range away and the hue across the colour wheel, so that the
; pointer isn't lost on a dark background. With GEOS's own background, GEOS's own: $3C, $C4.

        .export _screen_colors
        .import popa

COLPM0  = $d012
COLPM1  = $d013
COLPF1  = $d017
COLPF2  = $d018
GEOS_BG = $9a

_screen_colors:
        sta COLPF1
        jsr popa
        sta COLPF2
        cmp #GEOS_BG
        beq geos
        eor #$88
        sta COLPM0
        sta COLPM1
        rts
geos:   lda #$3c
        sta COLPM0
        lda #$c4
        sta COLPM1
        rts
