#ifndef CHARACTER_PHYSICS_RECORDS_H
#define CHARACTER_PHYSICS_RECORDS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

struct s_biped_movement;
struct s_animation_state;
class c_z_shape_view;

// The state of the current physics mode follows this header.
struct s_character_motion_header
{
	byte mode;
	byte lunge_countdown;
	byte unknown02[2];
	long object_index;
	long support_object_index;
	long carrier_object_index;
};
CHECK_SIZE(s_character_motion_header, 0x10);
CHECK_OFFSET(s_character_motion_header, object_index, 4);
CHECK_OFFSET(s_character_motion_header, support_object_index, 8);
CHECK_OFFSET(s_character_motion_header, carrier_object_index, 0xc);

/* s_character_physics_contact_input::flags. These and the next are macros to match the original's code. */
#define k_contact_input_at_rest_flag 1
#define k_contact_input_airborne_flag 2
#define k_contact_input_preserve_ground_flag 4
#define k_contact_input_recently_jumped_flag 8
#define k_contact_input_jumped_flag 16

/* s_biped_movement_input::flags */
#define k_movement_input_physics_active_flag 1
#define k_movement_input_airborne_flag 4
#define k_movement_input_slipping_flag 8
#define k_movement_input_facing_goal_reached_flag 0x20
#define k_movement_input_rotation_unlocked_flag 64

/* the input for a contact test of the biped (character_physics_update_contacts), with the fields that are set
   here; character_physics_initialize_contact_input fills the others */
struct s_character_physics_contact_input
{
	union { s_biped_movement const *settings; long movement_settings; };
	long support_object_index;
	long carrier_object_index;
	long platform_object_index;
	long physics_mode;
	union { bool valid; byte is_valid; };
	byte unknown15[0x3];
	dword flags;
	point3f body_position;
	union { vector3f facing; point3f facing_point; };
	union { vector3f control; point3f control_point; };
	long havok_component_index;
};
CHECK_SIZE(s_character_physics_contact_input, 0x44);
CHECK_OFFSET(s_character_physics_contact_input, settings, 0x0);
CHECK_OFFSET(s_character_physics_contact_input, support_object_index, 0x4);
CHECK_OFFSET(s_character_physics_contact_input, carrier_object_index, 0x8);
CHECK_OFFSET(s_character_physics_contact_input, platform_object_index, 0xc);
CHECK_OFFSET(s_character_physics_contact_input, physics_mode, 0x10);
CHECK_OFFSET(s_character_physics_contact_input, valid, 0x14);
CHECK_OFFSET(s_character_physics_contact_input, flags, 0x18);
CHECK_OFFSET(s_character_physics_contact_input, body_position, 0x1c);
CHECK_OFFSET(s_character_physics_contact_input, facing, 0x28);
CHECK_OFFSET(s_character_physics_contact_input, control, 0x34);
CHECK_OFFSET(s_character_physics_contact_input, havok_component_index, 0x40);
CHECK_OFFSET(s_character_physics_contact_input, movement_settings, 0x0);
CHECK_OFFSET(s_character_physics_contact_input, is_valid, 0x14);
CHECK_OFFSET(s_character_physics_contact_input, facing_point, 0x28);
CHECK_OFFSET(s_character_physics_contact_input, control_point, 0x34);

struct s_biped_physics_input : s_character_physics_contact_input
{
	long support_component_index;
	bool dead;
	byte unknown49[0x3];
	union
	{
		point3f position;
		vector3f offset;
	};
};
CHECK_SIZE(s_biped_physics_input, 0x58);
CHECK_OFFSET(s_biped_physics_input, support_component_index, 0x44);
CHECK_OFFSET(s_biped_physics_input, dead, 0x48);
CHECK_OFFSET(s_biped_physics_input, position, 0x4c);
CHECK_OFFSET(s_biped_physics_input, offset, 0x4c);

/* What character_physics_update_contacts finds. flags: bit 0 the biped is off the ground, bit 1 it has just
   landed. contact_index is an index into the contacts of its havok component. */
struct s_biped_physics_result
{
	long object_index;
	union
	{
		dword flags;
		byte low_flags;
	};
	long contact_index;
	long supporting_object_index;
};
CHECK_SIZE(s_biped_physics_result, 0x10);
CHECK_OFFSET(s_biped_physics_result, object_index, 0x0);
CHECK_OFFSET(s_biped_physics_result, flags, 0x4);
CHECK_OFFSET(s_biped_physics_result, low_flags, 0x4);
CHECK_OFFSET(s_biped_physics_result, contact_index, 0x8);
CHECK_OFFSET(s_biped_physics_result, supporting_object_index, 0xc);

/* biped_build_movement_input fills this for character_physics_compute_move. Flag bit 4 means that the biped is
   stunned; the other flags are above. */
struct s_biped_movement_input
{
	long mode;
	bool enabled;
	byte unknown05[0x3];
	s_biped_movement const *definition;
	long support_object_index;
	long carrier_object_index;
	union
	{
		dword flags;
		byte low_flags;
	};
	long component_index;
	s_animation_state *animation;
	real scale;
	long value; // Collision layer passed to the standing clearance test.
	real bank_angle;
	byte unknown2c[0x24];
	short animation_graph_index;
	short animation_index;
	long support_component_index;
	transform4x3f matrix;
	vector3f support_normal;
	real rate;
	vector3f direction;
	bool has_external_force;
	byte unknowna9[0xf];
	byte can_expand_shape;
	byte keeps_small_shape;
	byte unknownba[0x22];
	vector3f control;
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f facing_goal;
	vector3f facing;
	vector3f ground_velocity;
	real gravity;
	real boost;
	vector3f velocity;
	real speed;
	union
	{
		long airborne_acceleration;
		real direct_acceleration;
	};
	c_z_shape_view *requested_shape;
};
CHECK_SIZE(s_biped_movement_input, 0x150);
CHECK_OFFSET(s_biped_movement_input, mode, 0x0);
CHECK_OFFSET(s_biped_movement_input, enabled, 0x4);
CHECK_OFFSET(s_biped_movement_input, definition, 0x8);
CHECK_OFFSET(s_biped_movement_input, support_object_index, 0xc);
CHECK_OFFSET(s_biped_movement_input, carrier_object_index, 0x10);
CHECK_OFFSET(s_biped_movement_input, flags, 0x14);
CHECK_OFFSET(s_biped_movement_input, low_flags, 0x14);
CHECK_OFFSET(s_biped_movement_input, component_index, 0x18);
CHECK_OFFSET(s_biped_movement_input, animation, 0x1c);
CHECK_OFFSET(s_biped_movement_input, scale, 0x20);
CHECK_OFFSET(s_biped_movement_input, value, 0x24);
CHECK_OFFSET(s_biped_movement_input, bank_angle, 0x28);
CHECK_OFFSET(s_biped_movement_input, animation_graph_index, 0x50);
CHECK_OFFSET(s_biped_movement_input, animation_index, 0x52);
CHECK_OFFSET(s_biped_movement_input, support_component_index, 0x54);
CHECK_OFFSET(s_biped_movement_input, matrix, 0x58);
CHECK_OFFSET(s_biped_movement_input, support_normal, 0x8c);
CHECK_OFFSET(s_biped_movement_input, rate, 0x98);
CHECK_OFFSET(s_biped_movement_input, direction, 0x9c);
CHECK_OFFSET(s_biped_movement_input, has_external_force, 0xa8);
CHECK_OFFSET(s_biped_movement_input, can_expand_shape, 0xb8);
CHECK_OFFSET(s_biped_movement_input, keeps_small_shape, 0xb9);
CHECK_OFFSET(s_biped_movement_input, control, 0xdc);
CHECK_OFFSET(s_biped_movement_input, position, 0xe8);
CHECK_OFFSET(s_biped_movement_input, forward, 0xf4);
CHECK_OFFSET(s_biped_movement_input, up, 0x100);
CHECK_OFFSET(s_biped_movement_input, facing_goal, 0x10c);
CHECK_OFFSET(s_biped_movement_input, facing, 0x118);
CHECK_OFFSET(s_biped_movement_input, ground_velocity, 0x124);
CHECK_OFFSET(s_biped_movement_input, gravity, 0x130);
CHECK_OFFSET(s_biped_movement_input, boost, 0x134);
CHECK_OFFSET(s_biped_movement_input, velocity, 0x138);
CHECK_OFFSET(s_biped_movement_input, speed, 0x144);
CHECK_OFFSET(s_biped_movement_input, airborne_acceleration, 0x148);
CHECK_OFFSET(s_biped_movement_input, direct_acceleration, 0x148);
CHECK_OFFSET(s_biped_movement_input, requested_shape, 0x14c);

/* The result of a movement step (character_physics_compute_move). flags: bit 0 the biped slips, bit 1 the
   standing shape is allowed, bit 2 requests the end of the physics mode. biped_choose_movement_animation
   uses direction to select the set and value to force the animation request. */
struct s_biped_physics_move
{
	union
	{
		dword flags;
		long signed_flags;
	};
	long direction;
	byte value;
	byte unknown09[0x3];
	vector3f velocity;
	vector3f forward;
	vector3f up;
	matrix3x3 rotation;
	union
	{
		bool placed;
		byte placement_valid;
	};
	byte unknown55[0x3];
	union
	{
		point3f placement; /* where mode 4 or 5 puts the biped when placed is set */
		vector3f placement_vector;
	};
	vector3f ground_velocity;
};
CHECK_SIZE(s_biped_physics_move, 0x70);
CHECK_OFFSET(s_biped_physics_move, flags, 0x0);
CHECK_OFFSET(s_biped_physics_move, signed_flags, 0x0);
CHECK_OFFSET(s_biped_physics_move, direction, 0x4);
CHECK_OFFSET(s_biped_physics_move, value, 0x8);
CHECK_OFFSET(s_biped_physics_move, velocity, 0xc);
CHECK_OFFSET(s_biped_physics_move, forward, 0x18);
CHECK_OFFSET(s_biped_physics_move, up, 0x24);
CHECK_OFFSET(s_biped_physics_move, rotation, 0x30);
CHECK_OFFSET(s_biped_physics_move, placed, 0x54);
CHECK_OFFSET(s_biped_physics_move, placement_valid, 0x54);
CHECK_OFFSET(s_biped_physics_move, placement, 0x58);
CHECK_OFFSET(s_biped_physics_move, placement_vector, 0x58);
CHECK_OFFSET(s_biped_physics_move, ground_velocity, 0x64);

#endif
