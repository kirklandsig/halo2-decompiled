// @flags /O2 /GL- /GX
// Havok (third-party physics library): building an object in place: its base
// (havok_noop_constructor), a cleared word, and 128 bytes copied from a default table whose
// first word is -1.
#include <new>
#include "havok_growable_array.h"

void *__fastcall havok_noop_constructor(void *arg_0);

static const unsigned long g_havok_default_collision_mask_table[0x80 / 4] = {0xffffffff};

class c_havok_default_pair_settings
{
public:
	long field_0;
	unsigned char masks[0x80];

	c_havok_default_pair_settings()
	{
		havok_noop_constructor(this);
		field_0 = 0;
		havok_memory_copy_bytes(masks, g_havok_default_collision_mask_table, sizeof(masks));
	}
};

// Initializes collision filter settings with the first mask set to all ones and the remaining masks clear.
// @retail 0x2fbad0
void __cdecl havok_mask_filter_init_settings(void *memory)
{
	new (memory) c_havok_default_pair_settings;
}
