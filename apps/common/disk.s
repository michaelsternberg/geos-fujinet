; FujiNet for GEOS: GEOS disk calls with their error codes, for writing files block by block (the GEOS Store)
; GEOS 64 jump table: geos-cbm (the C64, and GEOS on the Atari)

	.export _disk_alloc, _disk_free_slot, _disk_slot_ts

SetNextFree	= $c292
GetFreeDirBlk	= $c1f6

r1		= $04
r3		= $08
r10		= $16

	.import	ptr1:zp

; unsigned char __fastcall__ disk_alloc(struct tr_se *ts)
; allocate the next free block from *ts on (SetNextFree), *ts becomes that block, returns the GEOS error code
_disk_alloc:
	sta	ts
	stx	ts+1
	sta	ptr1
	stx	ptr1+1
	ldy	#0
	lda	(ptr1),y
	sta	r3
	iny
	lda	(ptr1),y
	sta	r3+1
	jsr	SetNextFree
	lda	ts			; ptr1 again, in case GEOS used it
	sta	ptr1
	lda	ts+1
	sta	ptr1+1
	ldy	#0
	lda	r3
	sta	(ptr1),y
	iny
	lda	r3+1
	sta	(ptr1),y
	txa
	ldx	#0
	rts

; unsigned char disk_free_slot(void)
; a free directory entry (GetFreeDirBlk from the first page): the block is in diskBlkBuf and disk_slot_ts,
; returns the entry's offset in it, or 0 on an error
_disk_free_slot:
	lda	#0
	sta	r10
	jsr	GetFreeDirBlk
	txa
	bne	@err
	lda	r1
	sta	_disk_slot_ts
	lda	r1+1
	sta	_disk_slot_ts+1
	tya
	ldx	#0
	rts
@err:	lda	#0
	tax
	rts

	.bss
_disk_slot_ts:	.res 2
ts:		.res 2
