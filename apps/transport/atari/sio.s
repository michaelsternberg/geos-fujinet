; FujiNet for GEOS: the disk driver's SIO entry (drv/sio-call.inc)

	.export _fn_sio, _fn_present

SIO_CALL_SIG	= $904e		; "SIOC", version, JMP SioCall
SIO_CALL	= $9053

; unsigned char __fastcall__ fn_sio(fn_dcb *dcb) - A/X: the DCB, returns its status
_fn_sio:
	jsr	SIO_CALL
	ldx	#0
	rts

; unsigned char fn_present(void)
_fn_present:
	ldx	#3
:	lda	SIO_CALL_SIG,x
	cmp	sig,x
	bne	@no
	dex
	bpl	:-
	lda	SIO_CALL_SIG+4		; version 1 or later
	beq	@no
	lda	#1
	ldx	#0
	rts
@no:	lda	#0
	tax
	rts

sig:	.byte	"SIOC"
