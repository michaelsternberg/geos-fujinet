; FujiNet Epson on the Atari: FujiNet's printer P1: on SIO, through the disk driver's SIO entry
; (geos-atari drv/sio-call.inc)
;
; The printer takes records of 40 bytes (command 'W', aux1 'N'). Each is read up to an ATASCII EOL ($9B), which
; ends the line (FujiNet's Epson, like an 850 interface, makes it a CR), and the rest of the record is left out.
; So a line ends with $9B, a page with zeros (which an Epson ignores), and a data byte $9B (a column of graphics)
; is sent as $9A: the bottom pin's dot is lost.
;
; Uses prnErr (the driver's): no more is sent after an error.
;
; The background screen is in the 130XE's bank 0 here, a line after the other (40 bytes from $6038): what a C64
; program passes as card rows k and k+1 at $6000+320*k are lines 8k-8k+15 at $6038+320*k (SioBack, version 2).
; PrnBack copies a row from there, PrnClear zeros it.

.macro PrnTransport

SIO_CALL_SIG	= $904e			; "SIOC", version, JMP SioCall
SIO_CALL	= $9053
SIO_BACK	= $9056			; version 2
PRN_DEVICE	= $40			; P1:
PRN_RECORD	= 40
PRN_TRIES	= 5
EOL		= $9b

; X: 0 OK, or the error (no SIO entry, or the printer doesn't answer)
PrnOpen:
	lda	#0
	sta	prnPos
	ldx	#3
@sig:	lda	SIO_CALL_SIG,x
	cmp	@sioc,x
	bne	@no
	dex
	bpl	@sig
	lda	SIO_CALL_SIG+4
	beq	@no
	lda	#'S'			; status: is there a printer?
	ldx	#$40
	ldy	#4
	jmp	PrnSio
@no:	ldx	#DEV_NOT_FOUND
	rts
@sioc:	.byte	"SIOC"

; A: a byte (X and Y kept)
PrnByte:
	cmp	#EOL
	bne	PrnPut
	lda	#EOL-1
PrnPut:	stx	prnX
	sty	prnY
	ldx	prnPos
	sta	prnBuf,x
	inx
	stx	prnPos
	cpx	#PRN_RECORD
	bne	@1
	jsr	PrnSend
@1:	ldx	prnX
	ldy	prnY
	rts

; the end of a line (X and Y kept)
PrnEol:	lda	#EOL
	jsr	PrnPut
	lda	prnPos
	beq	@1
	stx	prnX
	sty	prnY
	jsr	PrnSend
	ldx	prnX
	ldy	prnY
@1:	rts

; what is left: filled up with zeros
PrnFlush:
	lda	prnPos
	beq	@2
@1:	lda	#0
	jsr	PrnPut
	ldx	prnPos
	bne	@1
@2:	rts

; the record (if nothing went wrong yet), sent again when it fails, PRN_TRIES times in all: the SIO entry
; repeats only a command nobody answered, and a record can come through bad (a checksum: FujiNet's ERROR,
; once in some thousands of records in atari800). FujiNet prints a record only when it came through whole, so
; one sent again isn't printed twice
PrnSend:
	lda	#0
	sta	prnPos
	lda	prnErr
	bne	@1
	lda	#PRN_TRIES
	sta	prnTry
@again:	lda	#'W'
	ldx	#$80
	ldy	#PRN_RECORD
	jsr	PrnSio
	stx	prnErr
	txa
	beq	@1
	dec	prnTry
	bne	@again
@1:	rts

; A: command, X: direction, Y: length; returns X: GEOS error
PrnSio:	sta	prnDcb+2
	stx	prnDcb+3
	sty	prnDcb+8
	lda	#0
	sta	prnDcb+9
	lda	#<prnDcb
	ldx	#>prnDcb
	jmp	SIO_CALL

; r0 in the background screen: its row to strip, C clear; else C set
PrnBack:
	lda	#0
	beq	BackCopy

; r0 in the background screen: zeros to its row (C64 programs clear their print buffer at r0 in main memory,
; geoWrite with FillRam before it draws a row: on the C64 that's the background screen, here not)
PrnClear:
	ldy	#0
	tya
@1:	sta	strip,y
	sta	strip+256,y
	sta	strip+384,y
	iny
	bne	@1
	lda	#1

; A: 0 from the background screen to strip, 1 back
BackCopy:
	sta	backBlk+6
	lda	r0H
	cmp	#$60
	bcc	@no
	cmp	#$80
	bcs	@no
	lda	prnErr			; the SIO entry is there
	bne	@no
	lda	SIO_CALL_SIG+4		; with SioBack?
	cmp	#2
	bcc	@no
	ldx	#0			; 0: from it to strip, 1: from strip to it
	ldy	#2
	lda	backBlk+6
	beq	@dir
	ldx	#2
	ldy	#0
@dir:	lda	#<strip
	sta	backBlk,y
	lda	#>strip
	sta	backBlk+1,y
	lda	r0L
	clc
	adc	#$38
	sta	backBlk,x
	lda	r0H
	adc	#0
	sta	backBlk+1,x
	lda	#<backBlk
	ldx	#>backBlk
	jsr	SIO_BACK
	clc
	rts
@no:	sec
	rts

backBlk:	.word	0, 0, 640		; from, to, count
		.byte	0			; direction

prnDcb:	.byte	PRN_DEVICE, 1, 0, 0
	.word	prnBuf
	.byte	10, 0, 0, 0, 'N', 0
prnPos:	.byte	0
prnX:	.byte	0
prnY:	.byte	0
prnTry:	.byte	0
prnBuf:	.res	PRN_RECORD

.endmacro
