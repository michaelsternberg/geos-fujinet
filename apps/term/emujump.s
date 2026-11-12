; FujiNet Terminal: the start of the terminal's record, 2 (VT100), 4 (ADM-3A, -D EMU_ADM) or 7 (ATASCII,
; -D EMU_ATASCII): a jump to each of its
; entry points, in the same order in both, so that record 0 calls the same addresses whichever is in (emucall.s).
; term.cfg puts JUMP2 and JUMP4 first in their records.

.ifdef EMU_ADM
        .define PREFIX "_a_"
        .segment "JUMP4"
.elseif .defined(EMU_ATASCII)
        .define PREFIX "_t_"
        .segment "JUMP7"
.else
        .define PREFIX "_v_"
        .segment "JUMP2"
.endif

.macro entry name
        .import .ident(.concat(PREFIX, name))
        jmp .ident(.concat(PREFIX, name))
.endmacro

        entry "term_byte"               ; +0 (as emucall.s)
        entry "term_bytes"              ; +3
        entry "term_skipped"            ; +6
        entry "term_opts"               ; +9
        entry "term_reset"              ; +12
        entry "keypad"                  ; +15
        entry "key_send"                ; +18
