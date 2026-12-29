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
#include "biped_airborne.h"
#include "x87_round.h"

// A biped whose animation controls its position. In either animation mode s_animation_tracking_state
// (src/characters/character_animation_tracking.cpp) starts at 0x3ec with the tracked position. Its x coordinate
// occupies the last four bytes of s_biped_record. The next tracking update applies a pending offset
// once and clears has_pending_offset.
struct s_animation_driven_biped : s_biped_record
{
	real tracked_y;
	real tracked_z;
	vector3f offset;
	vector3f velocity;
	short graph_index;
	short animation_index;
	bool is_vertical;
	byte has_pending_offset;
};
CHECK_OFFSET(s_animation_driven_biped, offset, 0x3f8);
CHECK_OFFSET(s_animation_driven_biped, velocity, 0x404);
CHECK_OFFSET(s_animation_driven_biped, is_vertical, 0x414);
CHECK_OFFSET(s_animation_driven_biped, has_pending_offset, 0x415);
CHECK_SIZE(s_animation_driven_biped, 0x418);

// Marks a biped airborne and wakes its body. Skips the usual delay before the airborne test succeeds.
// @retail 0xe57e0
void __stdcall biped_mark_airborne(long object_index)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(object_index);

	biped->biped_flags |= k_biped_airborne_flag;
	biped->airborne_ticks = (signed char)real_to_long(g_game_time_globals->ticks_per_second * k_airborne_delay_seconds);
	object_set_physics_at_rest(object_index, false);
}

// Moves an animation-driven biped by the offset at once, or saves it for the next tracking update.
// At the end of a move-up or move-down animation, the caller measures the offset from the pelvis at
// frame zero to its current position. A change of animation set or mode moves the biped at once.
// @retail 0xe5840
void biped_apply_animation_offset(long object_index, vector3f const *offset, bool move_now)
{
	s_animation_driven_biped *biped = (s_animation_driven_biped *)OBJECT_DATUM_AT(object_index);
	long mode = biped->physics_mode;

	if (mode == _biped_physics_animation || mode == _biped_physics_vertical_animation)
	{
		if (move_now)
		{
			// The y and z reads use a separate address to match the original's code.
			// Byte addressing keeps the compiler from combining the x and y additions.
			point3f const *position =
				(point3f const *)((byte *)biped + offsetof(s_object_common_datum, position));
			point3f destination;

			destination.x = biped->position.x + offset->i;
			destination.y = position->y + offset->j;
			destination.z = position->z + offset->k;
			object_set_position_and_axes(object_index, &destination, NULL, NULL, NULL, false);
		}
		else
		{
			biped->has_pending_offset = 1;
			biped->offset = *offset;
		}
	}
}
