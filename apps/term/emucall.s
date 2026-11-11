; FujiNet Terminal, record 0: the terminal's entry points (term.h's record 2 functions), at the start of whichever
; of its records is in, 2 (VT100) or 4 (ADM-3A): their jumps (emujump.s). load() reads the session's (term.c: emu_rec).

        .import __VLIR2_START__
        .export _term_byte, _term_bytes, _term_skipped, _term_opts, _term_reset, _keypad, _key_send

_term_byte      = __VLIR2_START__ + 0
_term_bytes     = __VLIR2_START__ + 3
_term_skipped   = __VLIR2_START__ + 6
_term_opts      = __VLIR2_START__ + 9
_term_reset     = __VLIR2_START__ + 12
_keypad         = __VLIR2_START__ + 15
_key_send       = __VLIR2_START__ + 18
