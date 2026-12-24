// @flags /O2 /Gr
/* RANDOM_FRACTION.CPP: the out of line copy of random_next_real (random_number_math)
   that some callers keep: a real in [0, 1] drawn from the seed. Built with LTCG
   and marked inline so callers assume scratch-register clobbers while still
   tracking globals (retail actor_remove_and_adjust_drops keeps g_object_headers in edi at 0x1e2abf and
   g_random_seeds in ebx at 0x1e2bfa across call random_draw_fraction at 0x1e2c02 into 0x1e2c71,
   0x1e2cc3 and 0x1e2d7b without reloading either global). */

#include "base_definitions.h"

// Steps the seed and returns a random number from 0 to 1.
// @retail 0x259a0
inline real random_draw_fraction(dword *seed)
{
	*seed = 1664525 * *seed + 1013904223;
	return (real)(*seed >> 16) * (1.f / 65535.f);
}
