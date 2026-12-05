/* s1c88mch.c */

/*
 *  Copyright (C) 1989-2009  Alan R. Baldwin
 *  Copyright (C) 2026  Bryon Vandiver
 *
 *  Derived from z80mch.c of the ASxxxx assembler suite.
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "asxxxx.h"
#include "s1c88.h"

char	*cpu	= "Epson S1C88";
char	*dsft	= "asm";

/*
 * Inverse of each CE-page condition, indexed like CNDE[].
 */
static const int invcce[16] = {
	3, 2, 1, 0,		/* lt le gt ge */
	5, 4, 7, 6,		/* v nv p m    */
	12, 13, 14, 15,		/* f0..f3      */
	8, 9, 10, 11		/* nf0..nf3    */
};

/*
 * Branch size table.  The assembler makes a fixed number of passes, so the
 * size chosen in pass 1 for a bcall/bjump within an area is recorded here,
 * one bit per instruction in source order, and read back in pass 2.  Pass 0
 * assumes the long form, so a size can only shrink.
 */
#define	NB	512
static unsigned	*bp;		/* current word of the table */
static unsigned	bm;		/* current bit in *bp */
static unsigned	bb[NB];

/* Record decision b (1 = long).  Past the end of the table: long. */
static unsigned
setbit(unsigned b)
{
	if (bp >= &bb[NB])
		return(1);
	if (b)
		*bp |= bm;
	bm <<= 1;
	if (bm == 0) {
		bm = 1;
		++bp;
	}
	return(b);
}

/* Return the next recorded decision.  Past the end of the table: long. */
static unsigned
getbit()
{
	unsigned f;

	if (bp >= &bb[NB])
		return(1);
	f = *bp & bm;
	bm <<= 1;
	if (bm == 0) {
		bm = 1;
		++bp;
	}
	return(f != 0);
}

VOID
minit()
{
	hilo = 0;		/* little-endian */
	bp = bb;
	bm = 1;
	exprmasks(3);		/* 24-bit addresses */
}

/*
 * Prepare the target expression of a relative branch.  Always returns 0:
 * every displacement is emitted as an R_PCR relocation, because the linker
 * may remove bytes between a branch and its target, which changes the
 * displacement even within one area.  A displacement is relative to the
 * address of its last byte, and the linker resolves R_PCR relative to the
 * address after the field, so the callers add 1 to the target.
 */
int
mchpcr(esp)
struct expr *esp;
{
	if (esp->e_flag == 0 && esp->e_base.e_ap == NULL) {
		esp->e_flag = 1;
		esp->e_base.e_sp = &sym[1];	/* .__.ABS. */
	}
	return(0);
}

VOID
machine(mp)
struct mne *mp;
{
	int op, rf, t1, t2, v1, v2, cfb, base, scc;
	struct expr e1, e2;

	clrexpr(&e1);
	clrexpr(&e2);
	op = (int) mp->m_valu;
	rf = mp->m_type;

	t1 = t2 = v1 = v2 = 0;

	switch (rf) {

	case S_INH:
		outab(op);
		break;

	case S_LD:
		t1 = addr(&e1);
		comma(1);
		t2 = addr(&e2);
		v1 = (int) (e1.e_addr & 0xFF);
		v2 = (int) (e2.e_addr & 0xFF);
		if (t1 == S_R8 && v1 == A && t2 == S_CREG) {	/* ld a,cr */
			if (v2 == CR_BR)      { outab(0xCE); outab(0xC0); }
			else if (v2 == CR_SC) { outab(0xCE); outab(0xC1); }
			else if (v2 >= CR_NB && v2 <= CR_YP) { outab(0xCE); outab(0xC8 + (v2 - CR_NB)); }
			else xerr('a', "No `ld a,<cr>' for this control register.");
		} else if (t1 == S_CREG && t2 == S_R8 && v2 == A) {	/* ld cr,a */
			if (v1 == CR_BR)      { outab(0xCE); outab(0xC2); }
			else if (v1 == CR_SC) { outab(0xCE); outab(0xC3); }
			else if (v1 >= CR_NB && v1 <= CR_YP) { outab(0xCE); outab(0xCC + (v1 - CR_NB)); }
			else xerr('a', "No `ld <cr>,a' for this control register.");
		} else if (t1 == S_CREG && t2 == S_IMMED) {		/* ld cr,#imm */
			if (v1 == CR_BR)      { outab(0xB4); outrb(&e2, 0); }	/* ld br,#hh */
			else if (v1 == CR_SC) { outab(0x9F); outrb(&e2, 0); }	/* ld sc,#nn */
			else if (v1 >= CR_NB && v1 <= CR_YP)
				{ outab(0xCE); outab(0xC4 + (v1 - CR_NB)); outrb(&e2, 0); } /* ld nb/ep/xp/yp,#pp */
			else xerr('a', "No `ld <cr>,#imm' for this control register.");
		} else if (t1 == S_R8) {			/* ld r8, <src> */
			switch (t2) {
			case S_R8:    outab(0x40 + (v1 << 3) + v2);		break;
			case S_IMMED: outab(0xB0 + v1); outrb(&e2, 0);		break;
			case S_INDHL: outab(0x40 + (v1 << 3) + 5);		break;
			case S_INDIX: outab(0x40 + (v1 << 3) + 6);		break;
			case S_INDIY: outab(0x40 + (v1 << 3) + 7);		break;
			case S_IDXIX: outab(0xCE); outab(0x40 + (v1 << 3)); outrb(&e2, R_SGND); break;
			case S_IDXIY: outab(0xCE); outab(0x41 + (v1 << 3)); outrb(&e2, R_SGND); break;
			case S_INDM:  outab(0xCE); outab(0xD0 + v1); outrw(&e2, 0); break;
			case S_BRLL:  outab(0x44 + (v1 << 3)); outrb(&e2, 0);	break;	/* ld r8,(br:ll) */
			default:      xerr('a', "Invalid Addressing Mode.");	break;
			}
		} else if (t1 == S_BRLL && t2 == S_R8) {
			outab(0x78 + v2); outrb(&e1, 0);		/* ld (br:ll),r8 */
		} else if (t1 == S_BRLL && t2 == S_IMMED) {
			outab(0xDD); outrb(&e1, 0); outrb(&e2, 0);	/* ld (br:ll),#nn */
		} else if ((t1 == S_INDHL || t1 == S_INDIX || t1 == S_INDIY) && t2 == S_R8) {
			outab((t1 == S_INDHL ? 0x68 : t1 == S_INDIX ? 0x60 : 0x70) + v2);
		} else if ((t1 == S_IDXIX || t1 == S_IDXIY) && t2 == S_R8) {
			outab(0xCE);
			outab(0x44 + (v2 << 3) + (t1 == S_IDXIY ? 1 : 0));
			outrb(&e1, R_SGND);
		} else if (t1 == S_INDM && t2 == S_R8) {
			outab(0xCE); outab(0xD4 + v2); outrw(&e1, 0);
		} else if (t1 == S_R16) {		/* ld rr, <src> */
			if (t2 == S_IMMED) {
				if (v1 == SP) { outab(0xCF); outab(0x6E); }	/* ld sp,#mmnn */
				else outab(0xC4 + v1);				/* ld rr,#mmnn */
				outrw(&e2, 0);
			} else if (t2 == S_INDM) {
				if (v1 == SP) { outab(0xCF); outab(0x78); }	/* ld sp,(hhll) */
				else outab(0xB8 + v1);				/* ld rr,(hhll) */
				outrw(&e2, 0);
			} else if (t2 == S_R16) {
				if (v1 <= IY && v2 <= IY) {
					outab(0xCF);			/* ld rr,rr' */
					outab(0xE0 + (v1 << 2) + v2);
				} else if (v2 == SP) {			/* ld rr,sp */
					outab(0xCF);
					outab(v1 == BA ? 0xF8 : v1 == HL ? 0xF4 :
					      v1 == IX ? 0xFA : 0xFE);
				} else if (v1 == SP) {			/* ld sp,rr */
					outab(0xCF);
					outab(0xF0 + v2);
				} else {
					xerr('a', "Invalid Addressing Mode.");
				}
			} else if (t2 == S_INDHL || t2 == S_INDIX || t2 == S_INDIY) {
				if (v1 > IY)
					xerr('a', "Only ba/hl/ix/iy load from (rr).");
				else {				/* ld rr,(hl)/(ix)/(iy) */
					outab(0xCF);
					outab((t2 == S_INDHL ? 0xC0 : t2 == S_INDIX ? 0xD0 : 0xD8) + v1);
				}
			} else if (t2 == S_IDXSP) {
				if (v1 > IY)
					xerr('a', "Only ba/hl/ix/iy load from dd(sp).");
				else {				/* ld rr,d(sp) */
					outab(0xCF); outab(0x70 + v1); outrb(&e2, R_SGND);
				}
			} else {
				xerr('a', "Invalid Addressing Mode.");
			}
		} else if ((t1 == S_INDHL || t1 == S_INDIX || t1 == S_INDIY) && t2 == S_R16) {
			if (v2 > IY)
				xerr('a', "Only ba/hl/ix/iy store to (rr).");
			else {				/* ld (hl)/(ix)/(iy),rr */
				outab(0xCF);
				outab((t1 == S_INDHL ? 0xC4 : t1 == S_INDIX ? 0xD4 : 0xDC) + v2);
			}
		} else if ((t1 == S_INDHL || t1 == S_INDIX || t1 == S_INDIY) && t2 == S_IMMED) {
			outab(t1 == S_INDHL ? 0xB5 : t1 == S_INDIX ? 0xB6 : 0xB7);	/* ld (mem),#nn */
			outrb(&e2, 0);
		} else if (t1 == S_IDXSP && t2 == S_R16) {
			if (v2 > IY)
				xerr('a', "Only ba/hl/ix/iy store to dd(sp).");
			else {				/* ld d(sp),rr */
				outab(0xCF); outab(0x74 + v2); outrb(&e1, R_SGND);
			}
		} else if (t1 == S_INDM && t2 == S_R16) {
			if (v2 == SP) { outab(0xCF); outab(0x7C); }	/* ld (hhll),sp */
			else outab(0xBC + v2);				/* ld (hhll),rr */
			outrw(&e1, 0);
		} else {
			xerr('a', "Invalid Addressing Mode.");
		}
		break;

	case S_ADD:
	case S_ADC:
	case S_SUB:
	case S_SBC:
	case S_AND:
	case S_OR:
	case S_CP:
	case S_XOR:
		t1 = addr(&e1);
		comma(1);
		t2 = addr(&e2);
		v1 = (int) (e1.e_addr & 0xFF);
		v2 = (int) (e2.e_addr & 0xFF);
		if (t1 == S_R8) {			/* op a,src */
			if (v1 != A) {
				xerr('a', "8-bit ALU destination must be A.");
			} else if (t2 == S_R8) {
				if (v2 == A)
					outab(op + 0);
				else if (v2 == B)
					outab(op + 1);
				else
					xerr('a', "8-bit ALU source must be A or B.");
			} else if (t2 == S_IMMED) {
				outab(op + 2);			/* op a,#nn */
				outrb(&e2, 0);
			} else if (t2 == S_INDHL) {
				outab(op + 3);			/* op a,(hl) */
			} else if (t2 == S_INDIX) {
				outab(op + 6);			/* op a,(ix) */
			} else if (t2 == S_INDIY) {
				outab(op + 7);			/* op a,(iy) */
			} else if (t2 == S_INDM) {
				outab(op + 5); outrw(&e2, 0);	/* op a,(hhll) */
			} else if (t2 == S_IDXIX) {
				outab(0xCE); outab(op + 0); outrb(&e2, R_SGND);	/* op a,d(ix) */
			} else if (t2 == S_IDXIY) {
				outab(0xCE); outab(op + 1); outrb(&e2, R_SGND);	/* op a,d(iy) */
			} else if (t2 == S_BRLL) {
				outab(op + 4); outrb(&e2, 0);		/* op a,(br:ll) */
			} else {
				xerr('a', "Invalid Addressing Mode.");
			}
		} else if (t1 == S_R16) {		/* 16-bit add/adc/sub/sbc/cp */
			cfb = (rf == S_ADD) ? 0x00 : (rf == S_ADC) ? 0x04 :
			      (rf == S_SUB) ? 0x08 : (rf == S_SBC) ? 0x0C :
			      (rf == S_CP)  ? 0x18 : -1;
			if (t2 == S_R16 && v2 <= IY && (v1 == BA || v1 == HL)) {
				if (cfb < 0)
					xerr('a', "No 16-bit form for this operation.");
				else { outab(0xCF); outab(cfb + (v1 == HL ? 0x20 : 0x00) + v2); }
			} else if (t2 == S_R16 && (v2 == BA || v2 == HL) &&
				   (v1 == IX || v1 == IY || v1 == SP)) {
				base = -1;		/* add/sub ix/iy/sp,ba/hl; cp sp,ba/hl */
				if (rf == S_ADD)      base = (v1 == IX) ? 0x40 : (v1 == IY) ? 0x42 : 0x44;
				else if (rf == S_SUB) base = (v1 == IX) ? 0x48 : (v1 == IY) ? 0x4A : 0x4C;
				else if (rf == S_CP && v1 == SP) base = 0x5C;
				if (base < 0)
					xerr('a', "No 16-bit form for this register/operation.");
				else { outab(0xCF); outab(base + (v2 == HL ? 1 : 0)); }
			} else if (t2 == S_IMMED) {
				if ((rf == S_ADD || rf == S_SUB || rf == S_CP) && v1 <= IY) {
					outab((rf == S_ADD ? 0xC0 :		/* add/sub/cp ba..iy,#mmnn */
					       rf == S_SUB ? 0xD0 : 0xD4) + v1);
					outrw(&e2, 0);
				} else if ((rf == S_ADD || rf == S_SUB || rf == S_CP) && v1 == SP) {
					outab(0xCF);				/* add/sub/cp sp,#mmnn */
					outab(rf == S_ADD ? 0x68 : rf == S_SUB ? 0x6A : 0x6C);
					outrw(&e2, 0);
				} else if ((rf == S_ADC || rf == S_SBC) && (v1 == BA || v1 == HL)) {
					outab(0xCF);				/* adc/sbc ba/hl,#mmnn */
					outab((rf == S_ADC ? 0x60 : 0x62) + (v1 == HL ? 1 : 0));
					outrw(&e2, 0);
				} else {
					xerr('a', "No 16-bit immediate form for this register/operation.");
				}
			} else {
				xerr('a', "Invalid Addressing Mode.");
			}
		} else if (t1 == S_BRLL) {		/* and/or/xor/cp (br:ll),#nn */
			if (t2 == S_IMMED &&
			    (rf == S_AND || rf == S_OR || rf == S_XOR || rf == S_CP)) {
				outab(rf == S_AND ? 0xD8 : rf == S_OR ? 0xD9 :
				      rf == S_XOR ? 0xDA : 0xDB);
				outrb(&e1, 0);
				outrb(&e2, 0);
			} else {
				xerr('a', "Only and/or/xor/cp (br:ll),#nn.");
			}
		} else if (t1 == S_INDHL) {		/* op (hl),a/#nn/(ix)/(iy) */
			if (t2 == S_R8 && v2 == A)	{ outab(0xCE); outab(op + 4); }
			else if (t2 == S_IMMED)		{ outab(0xCE); outab(op + 5); outrb(&e2, 0); }
			else if (t2 == S_INDIX)		{ outab(0xCE); outab(op + 6); }
			else if (t2 == S_INDIY)		{ outab(0xCE); outab(op + 7); }
			else xerr('a', "Invalid [hl]-destination ALU form.");
		} else if (t1 == S_CREG) {		/* and/or/xor sc,#nn ; cp br,#hh */
			if (v1 == CR_SC && t2 == S_IMMED &&
			    (rf == S_AND || rf == S_OR || rf == S_XOR)) {
				outab(rf == S_AND ? 0x9C : rf == S_OR ? 0x9D : 0x9E);
				outrb(&e2, 0);
			} else if (v1 == CR_BR && t2 == S_IMMED && rf == S_CP) {
				outab(0xCE); outab(0xBF); outrb(&e2, 0);
			} else {
				xerr('a', "Invalid control-register ALU form.");
			}
		} else {
			xerr('a', "Invalid Addressing Mode.");
		}
		break;

	case S_INC:
	case S_DEC:
		t1 = addr(&e1);
		v1 = (int) (e1.e_addr & 0xFF);
		if (t1 == S_R8) {
			outab((rf == S_INC ? 0x80 : 0x88) + v1);	/* inc/dec a/b/l/h */
		} else if (t1 == S_R16) {
			if (v1 == SP)
				outab(rf == S_INC ? 0x87 : 0x8F);	/* inc/dec sp */
			else
				outab((rf == S_INC ? 0x90 : 0x98) + v1);/* inc/dec ba/hl/ix/iy */
		} else if (t1 == S_CREG && v1 == CR_BR) {
			outab(rf == S_INC ? 0x84 : 0x8C);		/* inc/dec br */
		} else if (t1 == S_INDHL) {
			outab(rf == S_INC ? 0x86 : 0x8E);		/* inc/dec (hl) */
		} else if (t1 == S_BRLL) {
			outab(rf == S_INC ? 0x85 : 0x8D); outrb(&e1, 0);	/* inc/dec (br:ll) */
		} else {
			xerr('a', "Invalid Addressing Mode.");
		}
		break;

	case S_PUSH:
	case S_POP:
		t1 = addr(&e1);
		v1 = (int) (e1.e_addr & 0xFF);
		if (t1 == S_R16 && v1 <= IY) {
			outab((rf == S_PUSH ? 0xA0 : 0xA8) + v1);	/* push/pop ba/hl/ix/iy */
		} else if (t1 == S_R8) {
			outab(0xCF);					/* push/pop a/b/l/h */
			outab((rf == S_PUSH ? 0xB0 : 0xB4) + v1);
		} else if (t1 == S_CREG) {				/* push/pop br/ep/ip/sc */
			base = (v1 == CR_BR) ? 0 : (v1 == CR_EP) ? 1 :
			       (v1 == CR_IP) ? 2 : (v1 == CR_SC) ? 3 : -1;
			if (base < 0)
				xerr('a', "Only br/ep/ip/sc are stackable control registers.");
			else
				outab((rf == S_PUSH ? 0xA4 : 0xAC) + base);
		} else if (t1 == S_PALL) {				/* push/pop all/ale */
			outab(0xCF);
			outab((rf == S_PUSH ? 0xB8 : 0xBC) + v1);
		} else {
			xerr('a', "Invalid Addressing Mode.");
		}
		break;

	case S_EX:
		t1 = addr(&e1);
		comma(1);
		t2 = addr(&e2);
		v1 = (int) (e1.e_addr & 0xFF);
		v2 = (int) (e2.e_addr & 0xFF);
		if (t1 == S_R16 && v1 == BA && t2 == S_R16 && v2 >= HL && v2 <= SP) {
			outab(0xC7 + v2);		/* ex ba,hl/ix/iy/sp */
		} else if (t1 == S_R8 && v1 == A && t2 == S_R8 && v2 == B) {
			outab(0xCC);			/* ex a,b */
		} else if (t1 == S_R8 && v1 == A && t2 == S_INDHL) {
			outab(0xCD);			/* ex a,(hl) */
		} else {
			xerr('a', "Invalid Addressing Mode.");
		}
		break;

	case S_JP:
		if ((v1 = admode(CND)) != 0) {
			/* jp cc, target is a synonym of jrl cc, target. */
			outab(0xEC + (v1 & 0xFF));
			comma(1);
			expr(&e2, 0);
			if (mchpcr(&e2)) {
				v2 = (int) (e2.e_addr - dot.s_addr - 1);
				outab(v2 & 0xFF);
				outab((v2 >> 8) & 0xFF);
			} else {
				e2.e_addr += 1;
				outrw(&e2, R_PCR);
			}
			break;
		}
		if ((v1 = admode(CNDE)) != 0) {
			/*
			 * jp cc, target with a CE-page condition, which has no
			 * jrl form: a jrs on the inverse condition around an
			 * unconditional jrl (6 bytes).
			 */
			outab(0xCE);
			outab(0xE0 + invcce[v1 & 0x0F]);
			outab(4);		/* skip the 3-byte jrl */
			comma(1);
			outab(0xF3);
			expr(&e2, 0);
			if (mchpcr(&e2)) {
				v2 = (int) (e2.e_addr - dot.s_addr - 1);
				outab(v2 & 0xFF);
				outab((v2 >> 8) & 0xFF);
			} else {
				e2.e_addr += 1;
				outrw(&e2, R_PCR);
			}
			break;
		}
		t1 = addr(&e1);
		v1 = (int) (e1.e_addr & 0xFF);
		if (t1 == S_R16 && v1 == HL)
			outab(0xF4);		/* jp hl */
		else if (t1 == S_INDM)
			{ outab(0xFD); outrb(&e1, 0); }	/* jp (kk) */
		else if (t1 == S_USER) {
			/* jp target is accepted as a synonym of jrl target. */
			outab(0xF3);
			if (mchpcr(&e1)) {
				v1 = (int) (e1.e_addr - dot.s_addr - 1);
				outab(v1 & 0xFF);
				outab((v1 >> 8) & 0xFF);
			} else {
				e1.e_addr += 1;
				outrw(&e1, R_PCR);
			}
		}
		else
			xerr('a', "jp takes hl, a (kk) vector, or cc, label.");
		break;

	case S_INT:
		t1 = addr(&e1);
		if (t1 == S_INDM)
			{ outab(0xFC); outrb(&e1, 0); }
		else
			xerr('a', "int takes a (kk) vector operand.");
		break;

	case S_CALL:
		t1 = addr(&e1);
		if (t1 == S_INDM) {
			outab(0xFB);
			outrw(&e1, 0);
		} else {
			xerr('a', "Only `call (hhll)' supported (use carl for a label target).");
		}
		break;

	case S_JRS:
	case S_CARS:
		cfb = (rf == S_JRS) ? 0xE4 : 0xE0;
		if ((v1 = admode(CND)) != 0) {
			outab(cfb + (v1 & 0xFF));
			comma(1);
		} else if ((v1 = admode(CNDE)) != 0) {
			outab(0xCE);
			outab((rf == S_JRS ? 0xE0 : 0xF0) + (v1 & 0xFF));
			comma(1);
		} else {
			outab(op);
		}
		expr(&e2, 0);
		if (mchpcr(&e2)) {
			v2 = (int) (e2.e_addr - dot.s_addr);
			if (pass == 2 && ((v2 < -128) || (v2 > 127)))
				xerr('a', "Branching Range Exceeded.");
			outab(v2);
		} else {
			e2.e_addr += 1;
			outrb(&e2, R_PCR);
		}
		break;

	case S_JRL:
	case S_CARL:
		cfb = (rf == S_JRL) ? 0xEC : 0xE8;
		if ((v1 = admode(CND)) != 0) {
			outab(cfb + (v1 & 0xFF));
			comma(1);
		} else {
			outab(op);
		}
		expr(&e2, 0);
		if (mchpcr(&e2)) {
			v2 = (int) (e2.e_addr - dot.s_addr - 1);
			outab(v2 & 0xFF);
			outab((v2 >> 8) & 0xFF);
		} else {
			e2.e_addr += 1;
			outrw(&e2, R_PCR);
		}
		break;

	case S_DJR:
		if ((v1 = admode(CND)) != 0 && (v1 & 0xFF) == CC_NZ) {
			outab(0xF5);
			comma(1);
		} else {
			xerr('a', "djr requires the NZ condition.");
		}
		expr(&e2, 0);
		if (mchpcr(&e2)) {
			v2 = (int) (e2.e_addr - dot.s_addr);
			if (pass == 2 && ((v2 < -128) || (v2 > 127)))
				xerr('a', "Branching Range Exceeded.");
			outab(v2);
		} else {
			e2.e_addr += 1;
			outrb(&e2, R_PCR);
		}
		break;

	case S_ROT:
		t1 = addr(&e1);
		v1 = (int) (e1.e_addr & 0xFF);
		if (t1 == S_R8 && v1 == A)
			{ outab(0xCE); outab(op + 0); }
		else if (t1 == S_R8 && v1 == B)
			{ outab(0xCE); outab(op + 1); }
		else if (t1 == S_BRLL)
			{ outab(0xCE); outab(op + 2); outrb(&e1, 0); }
		else if (t1 == S_INDHL)
			{ outab(0xCE); outab(op + 3); }
		else
			xerr('a', "Operand must be a, b, (br:ll) or (hl).");
		break;

	case S_SWAP:
		t1 = addr(&e1);
		v1 = (int) (e1.e_addr & 0xFF);
		if (t1 == S_R8 && v1 == A)
			outab(0xF6);
		else if (t1 == S_INDHL)
			outab(0xF7);
		else
			xerr('a', "swap operand must be a or (hl).");
		break;

	case S_INHE:
		outab(0xCE);
		outab(op);
		break;

	case S_BIT:
		t1 = addr(&e1);
		comma(1);
		t2 = addr(&e2);
		v1 = (int) (e1.e_addr & 0xFF);
		v2 = (int) (e2.e_addr & 0xFF);
		if (t1 == S_R8 && v1 == A && t2 == S_R8 && v2 == B)
			outab(0x94);
		else if (t1 == S_R8 && v1 == A && t2 == S_IMMED)
			{ outab(0x96); outrb(&e2, 0); }
		else if (t1 == S_R8 && v1 == B && t2 == S_IMMED)
			{ outab(0x97); outrb(&e2, 0); }
		else if (t1 == S_INDHL && t2 == S_IMMED)
			{ outab(0x95); outrb(&e2, 0); }
		else if (t1 == S_BRLL && t2 == S_IMMED)
			{ outab(0xDC); outrb(&e1, 0); outrb(&e2, 0); }
		else
			xerr('a', "Invalid bit form.");
		break;

	case S_PCALL:
	case S_PJUMP:
		/* bcall/bjump [cc,] target: `ld nb,#bank' followed by carl/jrl
		   (6 bytes).  A CE-page condition has no carl/jrl form; it is
		   assembled as a jrs on the inverse condition around an
		   unconditional bcall/bjump (9 bytes). */
		scc = -1;
		if ((v1 = admode(CND)) != 0) {
			v1 &= 0xFF;
			comma(1);
		} else if ((v1 = admode(CNDE)) != 0) {
			scc = v1 & 0x0F;
			v1 = -1;
			comma(1);
		} else {
			v1 = -1;
		}
		expr(&e1, 0);

		/*
		 * A target in the current area is in the same bank: emit a plain
		 * cars/jrs (2 bytes) or carl/jrl (3 bytes).  The size is chosen
		 * in pass 1 and recorded in the bit table.  The CE-page conditions
		 * always use the full form below.
		 */
		if (scc < 0 && e1.e_flag == 0 && e1.e_base.e_ap == dot.s_area) {
			int useLong;
			int disp;

			if (pass == 0) {
				useLong = 1;
			} else if (pass == 1) {
				struct expr et = e1;
				if (et.e_addr >= dot.s_addr)
					et.e_addr -= fuzz;
				disp = (int) (et.e_addr - dot.s_addr - 1);
				useLong = (disp < -128 || disp > 127);
				setbit(useLong);
			} else {
				useLong = getbit();
			}

			/* The displacement is left to the linker, which may remove
			   bytes between the branch and its target. */
			if (!useLong) {
				/* cars/jrs [cc,] target */
				if (v1 < 0)
					outab(rf == S_PCALL ? 0xF0 : 0xF1);
				else
					outab((rf == S_PCALL ? 0xE0 : 0xE4) + v1);
				if (pass == 2) {
					disp = (int) (e1.e_addr - dot.s_addr);
					if (disp < -128 || disp > 127)
						xerr('a', "Branching Range Exceeded.");
				}
				e1.e_addr += 1;
				outrb(&e1, R_PCR);
			} else {
				/* carl/jrl [cc,] target */
				if (v1 < 0)
					outab(rf == S_PCALL ? 0xF2 : 0xF3);
				else
					outab((rf == S_PCALL ? 0xE8 : 0xEC) + v1);
				e1.e_addr += 1;
				outrw(&e1, R_PCR);
			}
			break;
		}

		if (rf == S_PCALL)
			op = (v1 < 0) ? 0xF2 : (0xE8 + v1);
		else
			op = (v1 < 0) ? 0xF3 : (0xEC + v1);
		/* The linker removes a redundant `ld nb' by rewriting the bytes that
		   precede the bank byte, and recognises the skip of a CE-page
		   condition there, so these bytes must be in the same T line as
		   the bank byte. */
		outchk(scc >= 0 ? 6 : 3, 5);
		if (scc >= 0) {
			/* Skip the 6-byte branch below if the condition is false. */
			outab(0xCE);
			outab(0xE0 + invcce[scc]);
			outab(7);
		}
		/* The bank byte is relocated with R_S1C88_BANK and the displacement
		   with R_PCR, which keeps the low 16 bits of the distance.  The bank
		   relocation uses a copy, as the displacement needs the biased
		   address. */
		outab(0xCE); outab(0xC4);		/* ld nb,#bank */
		e2 = e1;
		outr1be(&e2, R_S1C88_BANK);
		outab(op);
		e1.e_addr += 1;
		outrw(&e1, R_PCR);
		break;

	default:
		xerr('a', "Unknown instruction class.");
		break;
	}
}
