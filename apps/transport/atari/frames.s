; FujiNet for GEOS: the SIO entry's version, apart from sio.s (in the library: only a program that asks links it)

	.export _fn_long_frames
	.import _fn_present

SIO_CALL_VER	= $9052		; after "SIOC" (drv/sio-call.inc)

; unsigned char fn_long_frames(void) - the entry takes data frames over 256 bytes (version 4)
_fn_long_frames:
	jsr	_fn_present
	tay			; (its X=0 left Z set)
	beq	@no
	lda	SIO_CALL_VER
	cmp	#4
	lda	#0
	rol			; (C: version 4 or later)
@no:	ldx	#0
	rts
