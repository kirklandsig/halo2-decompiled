// @flags /O2 /GL-
// Havok clears all eight fields of a type description. If the caller then exports a descriptor
// into this record, the declared item list and count stay zero because the export skips them.

#include "havok_type_description_clear.h"

struct s_havok_type_description_words
{
	long values[8];
};

// Sets all eight fields of the type description to zero. A null pointer has no effect.
// @retail 0x2da010
void __cdecl havok_type_description_construct(s_havok_type_description_words *block)
{
	if (block)
	{
		block->values[0] = 0;
		block->values[1] = 0;
		block->values[2] = 0;
		block->values[3] = 0;
		block->values[4] = 0;
		block->values[5] = 0;
		block->values[6] = 0;
		block->values[7] = 0;
	}
}
