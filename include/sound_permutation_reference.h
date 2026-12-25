#ifndef SOUND_PERMUTATION_REFERENCE_H
#define SOUND_PERMUTATION_REFERENCE_H

#include "layout_checks.h"

/* A sound permutation is selected by its pitch range and its index within that range. */
struct s_sound_permutation_reference
{
	char pitch_range_index;
	char permutation_index;
};
CHECK_SIZE(s_sound_permutation_reference, 0x2);
CHECK_OFFSET(s_sound_permutation_reference, pitch_range_index, 0x0);
CHECK_OFFSET(s_sound_permutation_reference, permutation_index, 0x1);

#endif
