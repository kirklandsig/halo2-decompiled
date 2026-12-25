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

// In the two animation modes the physics state holds a tracked point and
// an offset that character_physics_track_animation_motion consumes once.
struct s_animation_driven_biped : s_biped_record
{
	byte unknown3f0[0x3f8 - 0x3f0];
	vector3f offset;
	byte unknown404[0x415 - 0x404];
	byte has_pending_offset;
};
CHECK_OFFSET(s_animation_driven_biped, offset, 0x3f8);
CHECK_OFFSET(s_animation_driven_biped, has_pending_offset, 0x415);
CHECK_SIZE(s_animation_driven_biped, 0x418);

// Skip the usual delay before the airborne test succeeds and wake the body.
// @retail 0xe57e0
void __stdcall biped_mark_airborne(long object_index)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(object_index);

	biped->biped_flags |= k_biped_airborne_flag;
	*(byte *)&biped->airborne_ticks = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_airborne_delay_seconds);
	object_set_physics_at_rest(object_index, false);
}

// Apply the change now or let animation tracking take it on the next physics tick.
// @retail 0xe5840
void biped_apply_animation_offset(long object_index, vector3f const *offset, bool move)
{
	s_animation_driven_biped *biped = (s_animation_driven_biped *)OBJECT_DATUM_AT(object_index);
	long mode = biped->physics_mode;

	if (mode == _biped_physics_animation || mode == _biped_physics_vertical_animation)
	{
		if (move)
		{
			// Byte addressing keeps the compiler from combining the x and y additions.
			point3f const *position =
				(point3f const *)((byte *)biped + offsetof(s_object_common_datum, position));
			point3f point;

			point.x = biped->position.x + offset->i;
			point.y = position->y + offset->j;
			point.z = position->z + offset->k;
			object_set_position_and_axes(object_index, &point, NULL, NULL, NULL, false);
		}
		else
		{
			biped->has_pending_offset = 1;
			biped->offset = *offset;
		}
	}
}
