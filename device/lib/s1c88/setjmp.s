;--------------------------------------------------------------------------
;  setjmp.s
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

; jmp_buf: stack pointer (2), return address as found on the stack (3),
; frame pointer (2).

	.area	_CODE

	.globl ___setjmp

___setjmp::
	ld	iy, hl
	ld	ba, sp
	ld	(iy), ba
	ld	ba, 0 (sp)
	ld	hl, 2 (sp)
	ld	2 (iy), a
	ld	3 (iy), b
	ld	4 (iy), l
	ld	hl, ix
	ld	5 (iy), l
	ld	6 (iy), h
	ld	ba, #0
	ret

	.globl _longjmp

_longjmp::
	ld	iy, hl
	cp	ba, #0
	jrs	nz, 00001$
	ld	ba, #1
00001$:
	ld	ix, ba

	; Restore the stack pointer and the return address.
	ld	hl, (iy)
	ld	sp, hl
	ld	a, 2 (iy)
	ld	(hl), a
	inc	hl
	ld	a, 3 (iy)
	ld	(hl), a
	inc	hl
	ld	a, 4 (iy)
	ld	(hl), a

	; Return value, then the frame pointer.
	ld	ba, ix
	ld	l, 5 (iy)
	ld	h, 6 (iy)
	ld	ix, hl
	ret
