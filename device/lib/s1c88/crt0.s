;--------------------------------------------------------------------------
;  crt0.s - startup code for the Pokemon Mini (Epson S1C88)
;
;  Copyright (C) 2026, Bryon Vandiver
;
;  This library is free software; you can redistribute it and/or modify it
;  under the terms of the GNU General Public License as published by the
;  Free Software Foundation; either version 2, or (at your option) any
;  later version.
;
;  This library is distributed in the hope that it will be useful,
;  but WITHOUT ANY WARRANTY; without even the implied warranty of
;  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
;  GNU General Public License for more details.
;
;  You should have received a copy of the GNU General Public License
;  along with this library; see the file COPYING. If not, write to the
;  Free Software Foundation, 51 Franklin Street, Fifth Floor, Boston,
;   MA 02110-1301, USA.
;
;  As a special exception, if you link this library with other files,
;  some of which are compiled with SDCC, to produce an executable,
;  this library does not by itself cause the resulting executable to
;  be covered by the GNU General Public License. This exception does
;  not however invalidate any other reasons why the executable file
;   might be covered by the GNU General Public License.
;--------------------------------------------------------------------------

; Cartridge header, checked and used by the BIOS:
;   0x2100  "PM"              cartridge marker
;   0x2102  reset slot        6 bytes: bjump __start
;   0x2108  26 IRQ slots      6 bytes each: bjump _irq_v<N>
;   0x21A4  "NINTENDO"        BIOS watermark
; The BIOS dispatches interrupt N to 0x2102 + 6*N.  A bjump is always 6 bytes
; and can reach a handler in any bank.  The program defines _irq_v<N> (an
; __interrupt(N) function is given that name); the library supplies a default
; handler for every slot it does not define.
;
; The BIOS enters the cartridge with all RAM cleared, the stack pointer set,
; interrupts masked, NB = CB = 1 and the page registers EP, XP and YP zero.
; Compiled code requires EP = XP = YP = 0 for near data access.

	.module crt0
	.globl	_main
	.globl	s__INITIALIZER
	.globl	s__INITIALIZED
	.globl	l__INITIALIZER

	; Area order.  _HOME must follow _CODE so that it is placed in ROM.
	.area	_CODE
	.area	_HOME
	.area	_GSINIT
	.area	_GSFINAL
	.area	_INITIALIZER
	.area	_DATA
	.area	_INITIALIZED

	; Target address cell for calls through function pointers.
	.area	_DATA
__sdcc_fptr::
	.ds	2

	; The header is an absolute area so that every element has a fixed address.
	.area	_HEADER (ABS)

	.org	0x2100
	.ascii	"PM"
	.org	0x2102 + 6 * 0
	bjump	__start
	.irp	n,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26
	.globl	_irq_v'n
	.org	0x2102 + 6 * n
	bjump	_irq_v'n
	.endm
	.org	0x2102 + 6 * 27
	.ascii	"NINTENDO"

	.area	_CODE
__start::
	ld	a, #0x00
	ld	ep, a
	ld	xp, a
	ld	yp, a

	bcall	gsinit
	bcall	_main

	; main returned: enter the BIOS shutdown routine through software
	; interrupt vector 0x48, with the return value of main in BA.
	int	(0x48)
1$:
	halt
	jrs	1$

	; Copy the initial values of initialized variables from ROM to RAM,
	; then run the _GSINIT code of the other modules.  The BIOS has
	; already cleared the uninitialized variables.
	.area	_GSINIT
gsinit::
	ld	hl, #s__INITIALIZER
	ld	iy, #s__INITIALIZED
	ld	ix, #l__INITIALIZER
1$:
	cp	ix, #0x0000
	jrs	z, 2$
	ld	a, (hl)
	ld	(iy), a
	inc	hl
	inc	iy
	dec	ix
	jrs	1$
2$:

	.area	_GSFINAL
	ret
