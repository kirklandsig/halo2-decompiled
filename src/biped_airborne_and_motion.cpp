// @flags /O2 /arch:SSE /Gr
/* Two helpers for the movement of a biped: one marks it as airborne at the start of a jump or a throw, the
   other moves it by an offset while an animation controls its position. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"

struct s_biped_movement_header
{
	byte unknown00[8];
	byte *biped;
};

#define E57E0_BIPED_GET(index) (((s_biped_movement_header *)g_object_headers->data)[(index) & 0xffff].biped)

void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	struct s_location const *location, bool unknown);
void character_physics_set_mode(void *state, long mode);
long biped_get_default_physics_mode(long object_index);
void biped_set_flying_physics(long object_index);
void biped_set_death_physics(long object_index);

/* rounds to an integer in the processor's current rounding mode */
__forceinline long e57e0_round(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

/* Sets the airborne flag (bit 0 of +0x348) and sets the count of airborne ticks (+0x399) to the 0.18
   seconds for which biped_is_airborne would otherwise wait. Also wakes the physics of the biped. */
// @retail 0xe57e0
void __stdcall biped_mark_airborne(long object_index)
{
	byte *biped = E57E0_BIPED_GET(object_index);

	*(word *)(biped + 0x348) |= 1;
	biped[0x399] = (byte)e57e0_round(g_game_time_globals->ticks_per_second * 0.18f);
	object_set_physics_at_rest(object_index, false);
}

/* In the two physics modes in which an animation controls the position (4 and 5), moves the biped by the
   offset at once, or keeps the offset (+0x3f8, with a flag at +0x415) for the next physics update. */
// @retail 0xe5840
void biped_apply_animation_offset(long object_index, vector3f const *offset, bool move)
{
	byte *biped = E57E0_BIPED_GET(object_index);
	long mode = biped[0x3dc];

	if (mode == 4 || mode == 5)
	{
		if (move)
		{
			point3f const *position = (point3f const *)(biped + 0x64);
			point3f point;

			/* x is read in another way than y and z to match the original's code */
			point.x = *(real const *)(biped + 0x64) + offset->i;
			point.y = position->y + offset->j;
			point.z = position->z + offset->k;
			object_set_position_and_axes(object_index, &point, NULL, NULL, NULL, false);
		}
		else
		{
			biped[0x415] = 1;
			*(vector3f *)(biped + 0x3f8) = *offset;
		}
	}
}
