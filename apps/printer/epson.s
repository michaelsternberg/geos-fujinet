; FujiNet Epson: a GEOS printer driver for an Epson FX-80, or FujiNet's printer emulating one ("Epson 80")
;
; GEOS's printer driver interface (loaded at $7900, called by geoWrite, geoPaint and the rest):
;	InitForPrint	before printing
;	StartPrint	a page of graphics; X: error (0 OK)
;	PrintBuffer	r0: a row of 80 cards (640 bytes: 8 bytes a card, its 8 lines top to bottom), r1: 1920 bytes
;			for the driver (not used: 8 pins print a card row in one pass)
;	StopPrint	the end of a page: form feed
;	GetDimensions	X: width in cards (80, 8"), Y: card rows on a page (94), A: 0 (80 dpi)
;	PrintASCII	r0: a text, 0 at the end; CR ends a line (draft and NLQ printing)
;	StartASCII	a page of text; X: error
;	SetNLQ		near letter quality: the FX-80 has none, so double strike
;
; Graphics: 8 pins at 1/72", a card row a pass (ESC 3 24: lines 24/216" apart). GEOS's 80 dpi across are printed
; with ESC L, 120 dpi: 2 dots become 3 (the first twice), so 640 dots are 960, 8". Blank cards at the end of a
; row aren't sent, a blank row is only its line end.
;
; Where the bytes go is the platform's (transport/<platform>/prn.inc): PrnOpen (X: error), PrnByte (A; keeps X
; and Y), PrnEol (the line's end: CR) and PrnFlush (the rest of the page's bytes, at its end). And PrnBack: C64
; programs (geoWrite) draw what they print into GEOS's background screen and pass its address ($7680 for card
; rows 18-19); where that isn't in main memory as on the C64, PrnBack copies the row into strip, as 16 lines of 40
; bytes (cards 0-39, then 40-79), and returns C clear; C set: the row is at r0, as GEOS has it. PrnClear zeros
; such a row (after it is printed, and at StartPrint), as programs that clear it in main memory expect.

	.include "prn.inc"

r0L		= $02
r0H		= $03
DEV_NOT_FOUND	= $0d

CARDS		= 80			; 640 dots
ROWS		= 94			; 752 lines at 72 dpi: 10.4"
ESC		= $1b
CR		= 13
FF		= 12

	.segment "STARTUP"

	jmp	InitForPrint
	jmp	StartPrint
	jmp	PrintBuffer
	jmp	StopPrint
	jmp	GetDimensions
	jmp	PrintASCII
	jmp	StartASCII
	jmp	SetNLQ

	.code

InitForPrint:
	jsr	PrnOpen
	stx	prnErr
	rts

; a page of graphics: reset, lines 8/72" apart
StartPrint:
	jsr	PrnOpen
	stx	prnErr
	jsr	PrnClear		; the program's print buffer starts blank
	ldy	#0
@1:	lda	gfxInit,y
	jsr	PrnByte
	iny
	cpy	#gfxInitEnd-gfxInit
	bne	@1
	ldx	prnErr
	rts

; a page of text: reset (1/6" lines, 10 cpi), double strike for NLQ
StartASCII:
	jsr	PrnOpen
	stx	prnErr
	lda	#ESC
	jsr	PrnByte
	lda	#'@'
	jsr	PrnByte
	lda	nlq
	beq	@1
	jsr	DoubleStrike
@1:	ldx	prnErr
	rts

SetNLQ:	lda	#1
	sta	nlq
DoubleStrike:
	lda	#ESC
	jsr	PrnByte
	lda	#'G'
	jmp	PrnByte

GetDimensions:
	ldx	#CARDS
	ldy	#ROWS
	lda	#0
	rts

StopPrint:
	lda	#FF
	jsr	PrnByte
	jsr	PrnFlush
	ldx	prnErr
	rts

; r0: a text; CR ends a line, other control characters are left out
PrintASCII:
	ldy	#0
@1:	lda	(r0L),y
	beq	@3
	cmp	#CR
	bne	@2
	jsr	PrnEol
	jmp	@4
@2:	cmp	#' '
	bcc	@4
	cmp	#$7f
	bcs	@4
	jsr	PrnByte
@4:	iny
	bne	@1
@3:	ldx	prnErr
	rts

; r0: a card row
PrintBuffer:
	lda	prnErr
	beq	@go
	jmp	@out
@go:	lda	r0L
	sta	saveR0
	lda	r0H
	sta	saveR0+1
	jsr	PrnBack			; C clear: the row is in strip
	lda	#0
	rol	a
	eor	#1
	sta	inStrip
	lda	#0			; the cards up to the last that isn't blank
	sta	card
	sta	ncards
@scan:	ldx	card
	jsr	GetCard
	ldy	#7
	lda	#0
@or:	ora	lines,y
	dey
	bpl	@or
	tay
	beq	@blank
	ldx	card
	inx
	stx	ncards
@blank:	inc	card
	lda	card
	cmp	#CARDS
	bne	@scan
	lda	ncards
	bne	@gfx
	jmp	@eol
@gfx:	lda	#0			; ESC L n: 12 columns a card
	sta	cols+1
	lda	ncards
	asl	a
	asl	a
	rol	cols+1
	sta	cols			; 4n
	asl	a
	sta	tmp
	lda	cols+1
	rol	a
	sta	tmp+1			; 8n
	lda	cols
	clc
	adc	tmp
	sta	cols
	lda	cols+1
	adc	tmp+1
	sta	cols+1
	lda	#ESC
	jsr	PrnByte
	lda	#'L'
	jsr	PrnByte
	lda	cols
	jsr	PrnByte
	lda	cols+1
	jsr	PrnByte
	lda	#0
	sta	card
@card:	ldx	card
	jsr	GetCard
	lda	#0
	sta	dot
@dot:	ldx	#0			; its dot: a column of 8 pins, the top one bit 7
@pin:	asl	lines,x
	rol	a
	inx
	cpx	#8
	bne	@pin
	pha
	jsr	PrnByte
	lda	dot
	lsr	a
	pla
	bcs	@odd
	jsr	PrnByte			; the first of 2 dots twice
@odd:	inc	dot
	lda	dot
	cmp	#8
	bne	@dot
	inc	card
	lda	card
	cmp	ncards
	bne	@card
@eol:	jsr	PrnEol
	lda	saveR0
	sta	r0L
	lda	saveR0+1
	sta	r0H
	lda	inStrip
	beq	@out
	jsr	PrnClear		; and blank again for the next row
@out:	ldx	prnErr
	rts

; X: a card of the row (0-79) to lines, its 8 lines top first; uses r0
GetCard:
	lda	inStrip
	bne	@strip
	lda	#0			; the row as GEOS has it: 8 bytes a card
	sta	r0H
	txa
	asl	a
	rol	r0H
	asl	a
	rol	r0H
	asl	a
	rol	r0H
	clc
	adc	saveR0
	sta	r0L
	lda	r0H
	adc	saveR0+1
	sta	r0H
	ldy	#7
@1:	lda	(r0L),y
	sta	lines,y
	dey
	bpl	@1
	rts
@strip:	txa				; strip: 16 lines of 40 bytes, cards 40-79 in lines 8-15
	cmp	#40
	bcc	@2
	sbc	#40
	clc
	adc	#<(strip+320)
	sta	r0L
	lda	#>(strip+320)
	bne	@3
@2:	clc
	adc	#<strip
	sta	r0L
	lda	#>strip
@3:	adc	#0
	sta	r0H
	ldx	#0
	ldy	#0
@4:	lda	(r0L),y
	sta	lines,x
	lda	r0L
	clc
	adc	#40
	sta	r0L
	bcc	@5
	inc	r0H
@5:	inx
	cpx	#8
	bne	@4
	rts

	.rodata

gfxInit:	.byte	ESC, '@', ESC, '3', 24
gfxInitEnd:

	.data

prnErr:		.byte	DEV_NOT_FOUND	; until PrnOpen
nlq:		.byte	0
saveR0:		.word	0
card:		.byte	0
ncards:		.byte	0
dot:		.byte	0
cols:		.word	0
tmp:		.word	0
lines:		.res	8
inStrip:	.byte	0

	.bss

strip:		.res	640		; a row as 16 lines of 40 bytes (PrnBack)

	.code
	PrnTransport			; the platform's PrnOpen, PrnByte, PrnEol, PrnFlush
