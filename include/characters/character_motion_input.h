/* Callers cast s_biped_movement_input to this type to access its animation, ragdoll and lunge fields.
   The full record in character_physics_records.h names fields within unknown05, unknown54 and unknowndc.
   The mode setters copy points and a clip together, and write the lunge velocity and support direction
   as points too. Tracking uses the velocity as a vector. */

#ifndef CHARACTER_MOTION_INPUT_H
#define CHARACTER_MOTION_INPUT_H

#include "animation_graph_lookups.h"
#include "character_physics_records.h"

struct s_character_physics_motion_input
{
	long mode;
	byte mode_input_ready;
	byte unknown05[0x27];
	point3f physics_origin;
	point3f target_position;
	union
	{
		point3f target_velocity;
		vector3f target_velocity_vector;
	};
	c_animation_in_graph animation_id;
	byte unknown54[0x58];
	point3f support_direction;
	byte can_expand_shape;
	byte keeps_small_shape;
	byte unknownba[2];
	byte has_lunge_target;
	byte unknownbd[3];
	point3f lunge_target;
	point3f lunge_target_velocity;
	real lunge_distance;
	byte unknowndc[0xe8 - 0xdc];
	point3f position;
};

CHECK_OFFSET(s_character_physics_motion_input, target_velocity, 0x44);
CHECK_OFFSET(s_character_physics_motion_input, animation_id, 0x50);
CHECK_OFFSET(s_character_physics_motion_input, support_direction, 0xac);
CHECK_OFFSET(s_character_physics_motion_input, lunge_target, 0xc0);
CHECK_OFFSET(s_character_physics_motion_input, position, 0xe8);

#endif
