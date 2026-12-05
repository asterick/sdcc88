/** @file s1c88.h
    Common definitions for the Epson S1C88 port.
*/
#ifndef S1C88_H
#define S1C88_H 1

#include "common.h"
#include "ralloc.h"
#include "gen.h"
#include "peep.h"

typedef struct
  {
    int noOmitFramePtr;
  }
S1C88_OPTS;

extern S1C88_OPTS s1c88_opts;

#endif
