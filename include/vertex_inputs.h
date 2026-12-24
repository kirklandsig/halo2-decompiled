/* The search for an input of a vertex program by its type, for code that sets such an input itself. */

#ifndef VERTEX_INPUTS_H
#define VERTEX_INPUTS_H

#include "base_definitions.h"

/* Returns the register of the first input of the given type, or NONE. The declaration holds the number of
   inputs at +4 and a pointer to their types, a word each, at +8. Types 3 to 6 are the texture coordinates,
   the normal, the tangent and the binormal. */
static __inline long vertex_input_index(byte const *declaration, short type)
{
	long result = NONE;
	for (long i = 0; i < *(long const *)(declaration + 4); ++i)
	{
		if ((*(short const *const *)(declaration + 8))[i] == type)
		{
			result = i;
			break;
		}
	}
	return result;
}

#endif
