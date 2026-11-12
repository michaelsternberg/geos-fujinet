/* the PC harness (../README.md): what emu.c takes from cc65's geos.h, with geos-cbm's values */
#define TAB 9
#define LF 10
#define CR 13
#define KEY_F1 1
#define KEY_F2 2
#define KEY_F3 3
#define KEY_F4 4
#define KEY_F7 14
#define KEY_UP 16
#define KEY_DOWN 17
#define KEY_LARROW 20
#define KEY_DELETE 29
#define KEY_RIGHT 30
#define __fastcall__
struct menu { int dummy; };     /* (term.h declares geosMenu) */

/* and POKEY's registers emu.c uses */
extern unsigned char pokey_[16];
#define KBCODE pokey_[9]
#define AUDF1 pokey_[0]
#define AUDC1 pokey_[1]
#define POT3 pokey_[3]
#define POTGO pokey_[11]
extern unsigned char trig1_, porta_, consol_;
#define TRIG1 trig1_
#define PORTA porta_
#define CONSOL consol_

/* cc65 has it, glibc not */
char *utoa(unsigned v, char *s, int radix);
