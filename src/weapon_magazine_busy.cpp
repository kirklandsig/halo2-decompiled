// @flags /O2 /Gr
/* Tells whether a weapon is busy with its magazines. */

#include "weapons.h"
#include "base_definitions.h"
#include "globals.h"
#include "weapon_magazine_busy.h"

/* a magazine of the weapon; value is its state: 0 idle, 1 to 6 the steps of reloading and chambering */
struct s_object_slot
{
	short value;
	byte unknown02[14];
};

struct s_weapon_magazine_states_view
{
	dword tag_index;
	byte unknown04[0x220];
	s_object_slot slots[1];
};

struct s_weapon_magazine_count_view
{
	byte unknown00[0x2c0];
	long slot_count;
};

// Tells whether a magazine, or any of them for -1, is reloading or chambering.
// @retail 0x100880
bool weapon_magazine_is_busy(long object_index, long slot_index)
{
	s_weapon_magazine_states_view *object = *(s_weapon_magazine_states_view **)((byte *)g_object_headers->data + 8 + (object_index & 0xffff) * 12);
	s_weapon_magazine_count_view *definition = (s_weapon_magazine_count_view *)g_tag_instances[object->tag_index & 0xffff].bytes;
	bool result = false;
	for (long i = 0; i < definition->slot_count; i++)
	{
		if (slot_index == NONE || slot_index == i)
		{
			long value = object->slots[(short)i].value;
			if (value > _magazine_idle && value <= _magazine_chambering)
			{
				result = true;
				break;
			}
		}
	}
	return result;
}
