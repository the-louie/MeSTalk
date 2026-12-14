| Modem 1 receive: the MFP's "receive buffer full" interrupt (vector 0x130)
| straight into the Iorec ring serial.c reads (TOS layout: buf.l at 0,
| size.w at 4, head.w at 6, tail.w at 8, the last byte written).
| MeSTalk owns the vector while Modem 1 is open, so incoming bytes reach it
| whoever had the vector before: TOS, or a resident program that hooked it
| and does not pass the bytes on.
| TOS's handler also does flow control MeSTalk does not use.
	.text
	.globl	mfp_rx_isr
	.globl	mfp_iorec

mfp_rx_isr:
	movem.l	%d0-%d1/%a0-%a1,-(%sp)
	move.l	mfp_iorec,%a0
	move.b	0xfffffa2f,%d0		| UDR: the byte (reading clears "buffer full")
	move.w	8(%a0),%d1		| tail + 1, wrapped
	addq.w	#1,%d1
	cmp.w	4(%a0),%d1
	blo.s	1f
	moveq	#0,%d1
1:	cmp.w	6(%a0),%d1		| full: the byte is lost (serial_read notices)
	beq.s	2f
	move.l	(%a0),%a1
	move.b	%d0,0(%a1,%d1.w)
	move.w	%d1,8(%a0)
2:	movem.l	(%sp)+,%d0-%d1/%a0-%a1
	bclr	#4,0xfffffa0f		| ISRA bit 4: end of this interrupt
	rte

	.bss
	.even
mfp_iorec:
	.space	4
