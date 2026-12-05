/* s1c88.h */

/*
 *  Copyright (C) 1989-2009  Alan R. Baldwin
 *  Copyright (C) 2026  Bryon Vandiver
 *
 *  Derived from z80.h of the ASxxxx assembler suite.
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

/*
 * Indirect addressing delimiters
 */
#define	LFIND	'('
#define	RTIND	')'

/*
 * 8-bit registers, as encoded in the register field of the opcodes.
 */
#define	A	0
#define	B	1
#define	L	2
#define	H	3

/*
 * 16-bit registers, as encoded in the register field of the opcodes.
 * SP has no field value; its instructions have separate opcodes.
 */
#define	BA	0
#define	HL	1
#define	IX	2
#define	IY	3
#define	SP	4

/*
 * Control registers.  These values are internal; the opcodes do not
 * share a register field.
 */
#define	CR_BR	0
#define	CR_SC	1
#define	CR_NB	2
#define	CR_EP	3
#define	CR_XP	4
#define	CR_YP	5
#define	CR_IP	6

/*
 * Branch condition codes, as encoded in jrs/jrl/cars/carl.
 */
#define	CC_C	0
#define	CC_NC	1
#define	CC_Z	2
#define	CC_NZ	3

/*
 * Addressing modes returned by addr().
 */
#define	S_IMMED	30		/* #nn / #mmnn                     */
#define	S_R8	31		/* a/b/l/h                         */
#define	S_R16	33		/* ba/hl/ix/iy/sp                  */
#define	S_INDHL	34		/* (hl)                            */
#define	S_INDIX	35		/* (ix)                            */
#define	S_INDIY	36		/* (iy)                            */
#define	S_IDXIX	37		/* d(ix)                           */
#define	S_IDXIY	38		/* d(iy)                           */
#define	S_INDM	39		/* (hhll)                          */
#define	S_CREG	40		/* br/sc/nb/ep/xp/yp/ip: e_addr = CR_* */
#define	S_PALL	41		/* all/ale: e_addr = 0/1           */
#define	S_IDXSP	42		/* d(sp)                           */
#define	S_BRLL	43		/* (br:ll)                         */

/*
 * Instruction classes (mne.m_type).  For the arithmetic and logic
 * instructions m_valu is the base opcode of the 8-bit forms.
 */
#define	S_LD	60
#define	S_ADD	61
#define	S_ADC	62
#define	S_SUB	63
#define	S_SBC	64
#define	S_AND	65		/* 8-bit only */
#define	S_OR	66		/* 8-bit only */
#define	S_CP	67
#define	S_XOR	68		/* 8-bit only */
#define	S_INC	69
#define	S_DEC	70
#define	S_PUSH	71
#define	S_POP	72
#define	S_EX	73
#define	S_INH	74		/* inherent: m_valu = opcode              */
#define	S_JP	75		/* jp hl / jp (kk) / jp [cc,]target       */
#define	S_CALL	76		/* call (hhll)                            */
#define	S_JRS	77		/* m_valu = unconditional opcode          */
#define	S_JRL	78		/* m_valu = unconditional opcode          */
#define	S_CARS	79		/* m_valu = unconditional opcode          */
#define	S_CARL	80		/* m_valu = unconditional opcode          */
#define	S_DJR	81		/* djr nz                                 */
#define	S_ROT	82		/* sla/sll/sra/srl/rl/rlc/rr/rrc/cpl/neg: m_valu = base of CE page */
#define	S_SWAP	83		/* swap a / swap (hl)                     */
#define	S_INHE	84		/* CE-prefixed inherent: m_valu = second byte */
#define	S_BIT	85		/* bit                                    */
#define	S_INT	86		/* int (kk)                               */
#define	S_LDC	87		/* unused                                 */
#define	S_PCALL	88		/* bcall [cc,]target: call, with `ld nb' if the bank differs */
#define	S_PJUMP	89		/* bjump [cc,]target: jump, with `ld nb' if the bank differs */

/*
 * Relocation mode of the bank byte in the `ld nb,#bank' of a bcall/bjump.
 * The linker stores the bank of the target symbol (address >> 16) there, or
 * removes the `ld nb' when the target is in the same bank or in bank 0.
 * The value must match the one the linker tests.
 */
#define	R_S1C88_BANK	0x800

/*
 * Register and condition tables.
 */
struct adsym {
	char	a_str[4];	/* addressing string */
	int	a_val;		/* addressing mode value */
};

extern	struct	adsym	R8[];
extern	struct	adsym	R16[];
extern	struct	adsym	CND[];
extern	struct	adsym	CNDE[];
extern	struct	adsym	CR[];
extern	struct	adsym	PALL[];

	/* s1c88adr.c */
extern	int	addr(struct expr *esp);
extern	int	admode(struct adsym *sp);
extern	int	srch(char *str);

	/* asout.c */
extern	void	outr1be(struct expr *esp, int r);

	/* s1c88mch.c */
extern	void	machine(struct mne *mp);
extern	void	minit(void);
