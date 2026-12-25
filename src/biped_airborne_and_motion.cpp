// @flags /O2 /arch:SSE /Gr
/* Marks a biped airborne for jumps, strong damage impulses and vehicle exits. Also applies movement
   offsets when an animation controls the biped's position. */

#include "base_definitions.h"
#include "unit_record.h"
#include "real_math_types.h"
#include "globals.h"
#include "biped_airborne_and_motion.h"
#include "object_attachment.h"
#include "object_transforms.h"
#include "character_motion_and_contacts.h"
#include "bipeds.h"
#include "unit_actions.h"
#include "biped_death_physics.h"

struct s_biped_movement_header
{
	byte unknown00[8];
	byte *biped;
};

#define E57E0_BIPED_GET(index) (((s_biped_movement_header *)g_object_headers->data)[(index) & 0xffff].biped)

/* Rounds to an integer in the processor's current rounding mode. */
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
	s_biped_record *biped = (s_biped_record *)E57E0_BIPED_GET(object_index);

	biped->biped_flags |= 1;
	((byte *)biped)[0x399] = (byte)e57e0_round(g_game_time_globals->ticks_per_second * 0.18f);
	object_set_physics_at_rest(object_index, false);
}

/* In the two physics modes in which an animation controls the position (4 and 5), moves the biped by the
   offset at once, or keeps the offset (+0x3f8, with a flag at +0x415) for the next physics update. */
// @retail 0xe5840
void biped_apply_animation_offset(long object_index, vector3f const *offset, bool move)
{
	s_object_common_datum *biped = (s_object_common_datum *)E57E0_BIPED_GET(object_index);
	long mode = ((byte *)biped)[0x3dc];

	if (mode == 4 || mode == 5)
	{
		if (move)
		{
			point3f const *position = (point3f const *)((byte *)biped + 0x64);
			point3f point;

			/* The different read of x matches the original's code. */
			point.x = biped->position.x + offset->i;
			point.y = position->y + offset->j;
			point.z = position->z + offset->k;
			object_set_position_and_axes(object_index, &point, NULL, NULL, NULL, false);
		}
		else
		{
			((byte *)biped)[0x415] = 1;
			*(vector3f *)((byte *)biped + 0x3f8) = *offset;
		}
	}
}
