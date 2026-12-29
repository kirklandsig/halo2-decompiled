/* Fills the unused upper bytes of the value that a built-in script function returns, for the PC version. Some of the
   console's functions set only the low byte or the low word and leave the rest to chance. */

#ifndef HS_RETURNED_VALUE_H
#define HS_RETURNED_VALUE_H

#if GAME_BUILD

#include "base_definitions.h"
#include "hs_scheduler.h"

extern short const g_hs_type_size_table[k_hs_type_count];

/* Widens a script result to 32 bits using the same type sizes as script comparisons.
   It zero-extends the low byte or sign-extends the low short. Other values pass through unchanged. */
inline long hs_returned_value_widen(short type, long value)
{
	if (g_hs_type_size_table[type] == (long)sizeof(byte))
		return (byte)value;
	if (g_hs_type_size_table[type] == (long)sizeof(short))
		return (short)value;
	return value;
}

#endif

#endif
