; FujiNet Books: the screen's colours, GTIA's directly (as the Terminal's screen.s does)
;   void __fastcall__ screen_colors(unsigned char bg, unsigned char fg)
; bg: the background's hue and brightness (COLPF2); fg: the text's brightness (COLPF1: in hi-res its hue is the
; background's). GEOS's own: $9A, $94.

        .export _screen_colors
        .import popa

COLPF1  = $d017
COLPF2  = $d018

_screen_colors:
        sta COLPF1
        jsr popa
        sta COLPF2
        rts
