// @flags /O2 /arch:SSE /Gr
/* BIPED_AIRBORNE_AND_MOTION.CPP: helpers for a biped's physics mode

biped_mark_airborne meets biped_is_airborne's two conditions (bit 0 of +0x348 and the
count at +0x399) at once; biped_apply_animation_offset moves a biped in an animation-driven mode
(4 or 5) by an offset, or stores the offset; biped_restore_default_physics returns a biped to the
mode biped_get_default_physics_mode gives. */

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

/* a float rounded to an integer by the x87 (fld, fistp) */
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

/* sets bit 0 of +0x348 and the count at +0x399 to 0.18 seconds of ticks */
// @retail 0xe57e0
void __stdcall biped_mark_airborne(long object_index)
{
	byte *biped = E57E0_BIPED_GET(object_index);

	*(word *)(biped + 0x348) |= 1;
	biped[0x399] = (byte)e57e0_round(g_game_time_globals->ticks_per_second * 0.18f);
	object_set_physics_at_rest(object_index, false);
}

/* in an animation-driven mode (4 or 5), moves the biped by the offset, or
   keeps the offset at +0x3f8 for later */
// Reading the x position through a raw cast, rather than through the position pointer, gives
// retail's operand order for the x sum (offset first); the y and z sums keep the position first.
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
