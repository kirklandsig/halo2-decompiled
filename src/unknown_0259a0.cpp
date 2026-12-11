// @flags /O2 /Gr
/* UNKNOWN_0259A0.CPP: the out of line copy of function_x82e52f (random_number_math)
   that some callers keep: a real in [0, 1] drawn from the seed. Built with LTCG
   and marked inline so callers assume scratch-register clobbers while still
   tracking globals (retail 0x1e2a90 keeps g_4e0300 in edi at 0x1e2abf and
   g_4e7408 in ebx at 0x1e2bfa across call 0x259a0 at 0x1e2c02 into 0x1e2c71,
   0x1e2cc3 and 0x1e2d7b without reloading either global). */

#include "unknown_11c920.h"

// @retail 0x259a0
inline real function_259a0(dword *seed)
{
	*seed = 1664525 * *seed + 1013904223;
	return (real)(*seed >> 16) * (1.f / 65535.f);
}
