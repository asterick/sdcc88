/** @file s1c88.h
    Common definitions for the Epson S1C88 port.
*/
#include "common.h"
#include "ralloc.h"
#include "gen.h"
#include "peep.h"
#include "support.h"

typedef struct
  {
    int noOmitFramePtr;
  }
S1C88_OPTS;

extern S1C88_OPTS s1c88_opts;
