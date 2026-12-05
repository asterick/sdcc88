/* s1c88adr.c */

/*
 *  Copyright (C) 1989-2009  Alan R. Baldwin
 *  Copyright (C) 2026  Bryon Vandiver
 *
 *  Derived from z80adr.c of the ASxxxx assembler suite.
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

/*
 * Read one operand into `esp' and return its addressing mode.
 * A register code is returned in e_addr, a value in the expression.
 */
int
addr(esp)
struct expr *esp;
{
	int c, indx, r;

	if ((c = getnb()) == '#') {
		expr(esp, 0);
		esp->e_mode = S_IMMED;
	} else
	if (c == LFIND) {
		if ((indx = admode(R16)) != 0) {
			r = indx & 0xFF;
			if (r == HL)
				esp->e_mode = S_INDHL;
			else if (r == IX)
				esp->e_mode = S_INDIX;
			else if (r == IY)
				esp->e_mode = S_INDIY;
			else {
				xerr('a', "Only (hl), (ix), (iy) are register-indirect.");
				esp->e_mode = S_INDHL;
			}
			esp->e_base.e_ap = NULL;
		} else {
			char *save = ip;
			if ((indx = admode(CR)) != 0 && (indx & 0xFF) == CR_BR &&
			    (c = getnb()) == ':') {
				expr(esp, 0);		/* (br:ll) */
				esp->e_mode = S_BRLL;
			} else {
				ip = save;		/* (hhll) */
				expr(esp, 0);
				esp->e_mode = S_INDM;
			}
		}
		if ((c = getnb()) != RTIND)
			xerr('a', "Missing ')'.");
	} else {
		unget(c);
		if ((indx = admode(R8)) != 0) {
			esp->e_mode = S_R8;
			esp->e_addr = indx & 0xFF;
			esp->e_base.e_ap = NULL;
		} else
		if ((indx = admode(R16)) != 0) {
			esp->e_mode = S_R16;
			esp->e_addr = indx & 0xFF;
			esp->e_base.e_ap = NULL;
		} else
		if ((indx = admode(CR)) != 0) {
			esp->e_mode = S_CREG;
			esp->e_addr = indx & 0xFF;
			esp->e_base.e_ap = NULL;
		} else
		if ((indx = admode(PALL)) != 0) {
			esp->e_mode = S_PALL;
			esp->e_addr = indx & 0xFF;
			esp->e_base.e_ap = NULL;
		} else {
			expr(esp, 0);			/* displacement or label */
			esp->e_mode = S_USER;
		}
		if ((c = getnb()) == LFIND) {		/* d(ix) / d(iy) / d(sp) */
			if (esp->e_mode != S_USER)
				xerr('a', "Displacement required.");
			if ((indx = admode(R16)) != 0 &&
			    (((indx & 0xFF) == IX) || ((indx & 0xFF) == IY))) {
				esp->e_mode = ((indx & 0xFF) == IX) ? S_IDXIX : S_IDXIY;
			} else if ((indx != 0) && ((indx & 0xFF) == SP)) {
				esp->e_mode = S_IDXSP;
			} else {
				xerr('a', "Register IX, IY or SP required.");
			}
			if ((c = getnb()) != RTIND)
				xerr('a', "Missing ')'.");
		} else {
			unget(c);
		}
	}
	return (esp->e_mode);
}

/*
 * Search an addressing mode table for a match at the input pointer.
 * Returns the table value on a match, else 0.
 */
int
admode(sp)
struct adsym *sp;
{
	char *ptr;
	int i;
	char *ips;

	ips = ip;
	unget(getnb());

	i = 0;
	while ( *(ptr = &sp[i].a_str[0]) ) {
		if (srch(ptr)) {
			return(sp[i].a_val);
		}
		i++;
	}
	ip = ips;
	return(0);
}

/*
 * Returns 1 and advances the input pointer if the input matches `str',
 * else returns 0.
 */
int
srch(str)
char *str;
{
	char *ptr;
	ptr = ip;

	while (*ptr && *str) {
		if (ccase[*ptr & 0x007F] != ccase[*str & 0x007F])
			break;
		ptr++;
		str++;
	}
	if (ccase[*ptr & 0x007F] == ccase[*str & 0x007F]) {
		ip = ptr;
		return(1);
	}

	if (!*str)
		if (!(ctype[*ptr & 0x007F] & LTR16)) {
			ip = ptr;
			return(1);
		}
	return(0);
}

/*
 * Registers.  The 0400 bit distinguishes a match on register code 0
 * from no match in admode(); addr() masks it off.
 */

struct	adsym	R8[] = {
    {	"a",	A|0400	},
    {	"b",	B|0400	},
    {	"l",	L|0400	},
    {	"h",	H|0400	},
    {	"",	0000	}
};

struct	adsym	R16[] = {
    {	"ba",	BA|0400	},
    {	"hl",	HL|0400	},
    {	"ix",	IX|0400	},
    {	"iy",	IY|0400	},
    {	"sp",	SP|0400	},
    {	"",	0000	}
};

/*
 * Control registers.
 */
struct	adsym	CR[] = {
    {	"br",	CR_BR|0400	},
    {	"sc",	CR_SC|0400	},
    {	"nb",	CR_NB|0400	},
    {	"ep",	CR_EP|0400	},
    {	"xp",	CR_XP|0400	},
    {	"yp",	CR_YP|0400	},
    {	"ip",	CR_IP|0400	},
    {	"",	0000		}
};

/*
 * Register sets of `push' and `pop'.
 */
struct	adsym	PALL[] = {
    {	"all",	0|0400	},
    {	"ale",	1|0400	},
    {	"",	0000	}
};

/*
 * Condition codes.
 */
struct	adsym	CND[] = {
    {	"nz",	CC_NZ|0400	},
    {	"nc",	CC_NC|0400	},
    {	"z",	CC_Z|0400	},
    {	"c",	CC_C|0400	},
    {	"",	0000		}
};

/*
 * Conditions on the CE page, available to jrs and cars only.  The value
 * is the offset from the first opcode of the group.
 */
struct	adsym	CNDE[] = {
    {	"lt",	0|0400	},
    {	"le",	1|0400	},
    {	"gt",	2|0400	},
    {	"ge",	3|0400	},
    {	"nv",	5|0400	},
    {	"v",	4|0400	},
    {	"p",	6|0400	},
    {	"m",	7|0400	},
    {	"nf0",	12|0400	},
    {	"nf1",	13|0400	},
    {	"nf2",	14|0400	},
    {	"nf3",	15|0400	},
    {	"f0",	8|0400	},
    {	"f1",	9|0400	},
    {	"f2",	10|0400	},
    {	"f3",	11|0400	},
    {	"",	0000	}
};
