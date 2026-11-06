; calls into the printer driver at $7900

	.export _prn_call, _prn_r0

; unsigned char __fastcall__ prn_call(unsigned char entry) - entry: 0 InitForPrint, 1 StartPrint ... 7 SetNLQ;
; returns the driver's X
_prn_call:
	sta	@j+1
	asl	a
	clc
	adc	@j+1
	sta	@j+1
@j:	jsr	$7900
	txa
	ldx	#0
	rts

; void __fastcall__ prn_r0(const void *p)
_prn_r0:
	sta	$02
	stx	$03
	rts
