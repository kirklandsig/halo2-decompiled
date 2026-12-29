/* Defines the physics state and per-tick requests and results for bipeds and creatures.
   A physics component links an object to its bodies. The surface a character stands on can lack a body.
   Start with s_character_motion_header for state kept between ticks. In walking mode
   s_walker_state follows it. The ground normal points out of the supporting surface.
   Follow s_biped_physics_input to s_biped_physics_result for ground contact.
   Follow s_biped_movement_input to s_biped_physics_move for motion. */

#ifndef CHARACTER_PHYSICS_RECORDS_H
#define CHARACTER_PHYSICS_RECORDS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

/* s_character_physics_contact_input::flags. The contact and movement masks are macros to match the original's code. */
#define k_contact_input_at_rest_flag 1
#define k_contact_input_airborne_bit 1
#define k_contact_input_airborne_flag (1 << k_contact_input_airborne_bit)
/* Walking skips contact selection. Airborne ticks, jumps and the delay after a jump still clear the saved surface. */
#define k_contact_input_skip_ground_search_flag 4
#define k_contact_input_recently_jumped_flag 8
#define k_contact_input_jumped_flag 16

/* Bit positions in s_biped_movement_input::flags. */
enum
{
	_movement_input_at_rest_bit = 1,
	_movement_input_airborne_bit = 2,
	_movement_input_slipping_bit = 3,
	_movement_input_stunned_bit = 4
};

/* s_biped_movement::flags can select speeds from the player settings and let the character
   turn its up axis toward a wall. */
#define _biped_movement_player_speeds_bit 2
#define k_character_physics_follows_surfaces_bit 3
/* character_physics_compute_move also moves the object by one tick of velocity. */
enum { _biped_movement_apply_velocity_bit = 5 };

/* s_biped_movement_input::flags */
#define k_movement_input_physics_active_flag 1
#define k_movement_input_airborne_flag 4
#define k_movement_input_slipping_flag 8
#define k_movement_input_facing_goal_reached_flag 0x20
#define k_movement_input_rotation_unlocked_flag 64

/* The motion header starts in this state before the first e_biped_physics_mode is set. */
enum { _biped_physics_none = 0 };

/* The body that moves the character is the first of its physics component. */
enum { k_character_root_rigid_body_index = 0 };

struct s_biped_movement;
struct s_animation_state;
class c_shape_kind_view;

/* What a character's physics keeps between ticks in every mode. The current mode's state follows this header.
   A carrier is an object that can carry a biped. Such an object can have a phantom, a volume that detects
   bodies inside it. Entering the phantom can make the object the current carrier if the biped has none.
   If no carrier is settled, a reported walking contact with the current carrier makes it the settled carrier.
   Direct support does not report a contact index.
   The last confirmed carrier stays settled until the current carrier is NONE, even if the current
   carrier changes to another object. */
struct s_character_motion_header
{
	byte mode; /* e_biped_physics_mode */
	byte lunge_countdown; /* Ticks left in which a biped skips impacts with bodies of physics components (index not NONE).
	                         Each tick in lunge mode sets it to 0.3 seconds. It then counts down in any mode. */
	byte unknown02[2];
	long object_index;
	long carrier_object_index; /* current carrier or NONE */
	long settled_carrier_index; /* last carrier confirmed by contact, or NONE */
};
CHECK_SIZE(s_character_motion_header, 0x10);
CHECK_OFFSET(s_character_motion_header, object_index, 4);
CHECK_OFFSET(s_character_motion_header, carrier_object_index, 8);
CHECK_OFFSET(s_character_motion_header, settled_carrier_index, 0xc);

/* The walker remembers its supporting body and transform, the last requested velocity and its tick.
   walk_ticks counts walking steps since reset and stops at 254. */
struct s_walker_state
{
	vector3f platform_velocity; /* last sample at the character's position */
	long last_input_tick;
	vector3f last_requested_velocity; /* Saved on grounded ticks without player speed settings. */
	long support_component_index;
	long support_rigid_body_index;
	transform4x3f matrix; /* Last transform saved for a platform or supporting body. */
	long cleared_with_material; // Walkers clear this to NONE with the material and never read it.
	long support_object_index;
	short material;
	byte walk_ticks;
	byte unused_by_walking; // The walking code neither reads nor writes this byte.
	vector3f normal;
	real landing_speed;
};
CHECK_OFFSET(s_walker_state, platform_velocity, 0);
CHECK_OFFSET(s_walker_state, last_input_tick, 0xc);
CHECK_OFFSET(s_walker_state, last_requested_velocity, 0x10);
CHECK_OFFSET(s_walker_state, support_component_index, 0x1c);
CHECK_OFFSET(s_walker_state, support_rigid_body_index, 0x20);
CHECK_OFFSET(s_walker_state, matrix, 0x24);
CHECK_OFFSET(s_walker_state, cleared_with_material, 0x58);
CHECK_OFFSET(s_walker_state, support_object_index, 0x5c);
CHECK_OFFSET(s_walker_state, material, 0x60);
CHECK_OFFSET(s_walker_state, walk_ticks, 0x62);
CHECK_OFFSET(s_walker_state, unused_by_walking, 0x63);
CHECK_OFFSET(s_walker_state, normal, 0x64);
CHECK_OFFSET(s_walker_state, landing_speed, 0x70);
CHECK_SIZE(s_walker_state, 0x74);

/* The common request for character_physics_update_contacts. The initializer clears valid and the caller sets it.
   The initializer passes the facing and control vectors as points.
   character_world_position is the object's world position. Animation tracking adds the main physics body's
   world position in s_biped_physics_input::position. */
struct s_character_physics_contact_input
{
	union
	{
		s_biped_movement const *settings;
		long movement_settings;
	};
	long carrier_object_index; /* current carrier or NONE */
	long settled_carrier_index; /* last carrier confirmed by contact, or NONE */
	long platform_object_index; /* Platform recorded for this tick or last, or NONE. A relocated player can
	                               inherit another biped's platform history. This index is separate from
	                               the two carriers. Only _biped_physics_fallen reads it. */
	long physics_mode;
	union
	{
		bool valid;
		byte is_valid;
	};
	byte unknown15[0x3];
	dword flags;
	point3f character_world_position;
	union
	{
		vector3f facing;
		point3f facing_point;
	};
	union
	{
		vector3f control;
		point3f control_point;
	};
	long physlib_component_index;
};
CHECK_SIZE(s_character_physics_contact_input, 0x44);
CHECK_OFFSET(s_character_physics_contact_input, settings, 0x0);
CHECK_OFFSET(s_character_physics_contact_input, carrier_object_index, 0x4);
CHECK_OFFSET(s_character_physics_contact_input, settled_carrier_index, 0x8);
CHECK_OFFSET(s_character_physics_contact_input, platform_object_index, 0xc);
CHECK_OFFSET(s_character_physics_contact_input, physics_mode, 0x10);
CHECK_OFFSET(s_character_physics_contact_input, valid, 0x14);
CHECK_OFFSET(s_character_physics_contact_input, flags, 0x18);
CHECK_OFFSET(s_character_physics_contact_input, character_world_position, 0x1c);
CHECK_OFFSET(s_character_physics_contact_input, facing, 0x28);
CHECK_OFFSET(s_character_physics_contact_input, control, 0x34);
CHECK_OFFSET(s_character_physics_contact_input, physlib_component_index, 0x40);
CHECK_OFFSET(s_character_physics_contact_input, movement_settings, 0x0);
CHECK_OFFSET(s_character_physics_contact_input, is_valid, 0x14);
CHECK_OFFSET(s_character_physics_contact_input, facing_point, 0x28);
CHECK_OFFSET(s_character_physics_contact_input, control_point, 0x34);

/* Walkers add the previous support component or NONE. The ragdoll flag covers both active and frozen
   ragdolls. A frozen ragdoll keeps its pose and normally uses a single physics body.
   Animation tracking adds the main body's world position. */
struct s_biped_physics_input : s_character_physics_contact_input
{
	long support_component_index;
	bool ragdoll_active_or_frozen;
	byte unknown49[0x3];
	union
	{
		point3f position;
		vector3f position_vector;
	};
};
CHECK_SIZE(s_biped_physics_input, 0x58);
CHECK_OFFSET(s_biped_physics_input, support_component_index, 0x44);
CHECK_OFFSET(s_biped_physics_input, ragdoll_active_or_frozen, 0x48);
CHECK_OFFSET(s_biped_physics_input, position, 0x4c);
CHECK_OFFSET(s_biped_physics_input, position_vector, 0x4c);

/* s_biped_physics_result::flags */
enum
{
	k_contact_airborne = 1,
	k_contact_landed = 2
};

/* Ground state and contacts from character_physics_update_contacts. Without k_contact_airborne the character is on the
   ground. Inactive walkers and long-resting ragdolls can count as grounded without contact. k_contact_landed marks a
   walking landing with a selected contact, walkable support found by search and positive landing speed. Direct support
   from a single chosen contact skips landing detection. contact_index selects a contact in the character's physics
   component. */
struct s_biped_physics_result
{
	long object_index; /* newly confirmed carrier, or NONE. Walking confirms a carrier only when no carrier
	                      is settled and the reported ground contact belongs to the current carrier. */
	union
	{
		dword flags;
		byte low_flags;
	};
	long contact_index; /* NONE if no contact was selected for the caller */
	long touching_object_index; /* touching object for AI bump reports, preferring bipeds, or NONE */
};
CHECK_SIZE(s_biped_physics_result, 0x10);
CHECK_OFFSET(s_biped_physics_result, object_index, 0x0);
CHECK_OFFSET(s_biped_physics_result, flags, 0x4);
CHECK_OFFSET(s_biped_physics_result, low_flags, 0x4);
CHECK_OFFSET(s_biped_physics_result, contact_index, 0x8);
CHECK_OFFSET(s_biped_physics_result, touching_object_index, 0xc);

/* What a character wants to do in this tick: the movement request for character_physics_compute_move.
   character_physics_initialize_movement_input fills in what all modes share. Each mode adds its own data and can
   override shared values.
   s_character_physics_motion_input groups the animation indices and uses points for the mode setters. */
struct s_biped_movement_input
{
	long mode;
	bool mode_input_ready; /* The common initializer clears this and each mode setter sets it. */
	byte unknown05[0x3];
	s_biped_movement const *definition;
	long carrier_object_index; /* current carrier or NONE */
	long settled_carrier_index; /* last carrier confirmed by contact, or NONE */
	union
	{
		dword flags; /* k_movement_input_ and _movement_input_ */
		byte low_flags;
	};
	long component_index;
	s_animation_state *animation;
	real scale; /* multiplies movement speed and flight acceleration */
	long collision_layer; /* used to test standing clearance */
	real bank_angle; /* radians */
	point3f physics_origin; /* World position of the character's body 0, which animation tracking moves. */
	point3f target_position;
	point3f target_velocity;
	/* The two shorts form the animation_id in character_motion_input.h. Keep them
	   separate here so a movement input does not construct a clip. */
	short animation_graph_index;
	short animation_index;
	long support_component_index;
	transform4x3f matrix; /* Last transform saved for a platform or supporting body. */
	vector3f support_normal;
	real stun_fraction; /* fraction of stun recovery remaining */
	vector3f direction;	/* Walking uses this axis to convert movement to world coordinates. */
	bool has_external_force;
	byte unknowna9[3];
	vector3f support_direction; /* ragdoll ground normal, or world up after contact expires */
	byte can_expand_shape; /* Lets a fallen body switch to a later collision sphere that fits. */
	byte keeps_small_shape; /* Selects the first sphere and overrides can_expand_shape. */
	byte unknownba[2];
	bool has_lunge_target;
	byte unknownbd[3];
	point3f lunge_target;
	vector3f lunge_target_velocity;
	real lunge_distance; /* world units */
	vector3f control;
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f facing_goal;
	vector3f facing;
	vector3f body_velocity; /* current body velocity before subtracting any support motion */
	real gravity;
	real boost;
	vector3f velocity; /* requested velocity in the movement axes chosen by the physics mode */
	real acceleration; /* acceleration limit in world units per second squared */
	union
	{
		/* Limit of the horizontal acceleration in the air, for walkers and fallen bodies. Flight sets it too, but
		   nothing reads it there. The copy from the player settings takes all 32 bits as a long. */
		long airborne_acceleration_bits;
		real airborne_acceleration;
	};
	c_shape_kind_view *requested_shape; /* NULL skips the standing test */
};
CHECK_SIZE(s_biped_movement_input, 0x150);
CHECK_OFFSET(s_biped_movement_input, mode, 0x0);
CHECK_OFFSET(s_biped_movement_input, mode_input_ready, 0x4);
CHECK_OFFSET(s_biped_movement_input, definition, 0x8);
CHECK_OFFSET(s_biped_movement_input, carrier_object_index, 0xc);
CHECK_OFFSET(s_biped_movement_input, settled_carrier_index, 0x10);
CHECK_OFFSET(s_biped_movement_input, flags, 0x14);
CHECK_OFFSET(s_biped_movement_input, low_flags, 0x14);
CHECK_OFFSET(s_biped_movement_input, component_index, 0x18);
CHECK_OFFSET(s_biped_movement_input, animation, 0x1c);
CHECK_OFFSET(s_biped_movement_input, scale, 0x20);
CHECK_OFFSET(s_biped_movement_input, collision_layer, 0x24);
CHECK_OFFSET(s_biped_movement_input, bank_angle, 0x28);
CHECK_OFFSET(s_biped_movement_input, physics_origin, 0x2c);
CHECK_OFFSET(s_biped_movement_input, target_position, 0x38);
CHECK_OFFSET(s_biped_movement_input, target_velocity, 0x44);
CHECK_OFFSET(s_biped_movement_input, animation_graph_index, 0x50);
CHECK_OFFSET(s_biped_movement_input, animation_index, 0x52);
CHECK_OFFSET(s_biped_movement_input, support_component_index, 0x54);
CHECK_OFFSET(s_biped_movement_input, matrix, 0x58);
CHECK_OFFSET(s_biped_movement_input, support_normal, 0x8c);
CHECK_OFFSET(s_biped_movement_input, stun_fraction, 0x98);
CHECK_OFFSET(s_biped_movement_input, direction, 0x9c);
CHECK_OFFSET(s_biped_movement_input, has_external_force, 0xa8);
CHECK_OFFSET(s_biped_movement_input, support_direction, 0xac);
CHECK_OFFSET(s_biped_movement_input, can_expand_shape, 0xb8);
CHECK_OFFSET(s_biped_movement_input, keeps_small_shape, 0xb9);
CHECK_OFFSET(s_biped_movement_input, has_lunge_target, 0xbc);
CHECK_OFFSET(s_biped_movement_input, lunge_target, 0xc0);
CHECK_OFFSET(s_biped_movement_input, lunge_target_velocity, 0xcc);
CHECK_OFFSET(s_biped_movement_input, lunge_distance, 0xd8);
CHECK_OFFSET(s_biped_movement_input, control, 0xdc);
CHECK_OFFSET(s_biped_movement_input, position, 0xe8);
CHECK_OFFSET(s_biped_movement_input, forward, 0xf4);
CHECK_OFFSET(s_biped_movement_input, up, 0x100);
CHECK_OFFSET(s_biped_movement_input, facing_goal, 0x10c);
CHECK_OFFSET(s_biped_movement_input, facing, 0x118);
CHECK_OFFSET(s_biped_movement_input, body_velocity, 0x124);
CHECK_OFFSET(s_biped_movement_input, gravity, 0x130);
CHECK_OFFSET(s_biped_movement_input, boost, 0x134);
CHECK_OFFSET(s_biped_movement_input, velocity, 0x138);
CHECK_OFFSET(s_biped_movement_input, acceleration, 0x144);
CHECK_OFFSET(s_biped_movement_input, airborne_acceleration_bits, 0x148);
CHECK_OFFSET(s_biped_movement_input, airborne_acceleration, 0x148);
CHECK_OFFSET(s_biped_movement_input, requested_shape, 0x14c);

/* s_biped_physics_move::direction, the movement animation that physics asks for */
enum e_movement_direction
{
	_movement_direction_none = 0,
	_movement_direction_idle = 1,
	_movement_direction_right = 2,
	_movement_direction_left = 3,
	_movement_direction_forward = 4,
	_movement_direction_back = 5,
	/* 6 to 9 have animations of their own, but no physics mode selects them. */
	_movement_direction_unknown_6 = 6,
	_movement_direction_unknown_7 = 7,
	_movement_direction_unknown_8 = 8,
	_movement_direction_unknown_9 = 9,
	_movement_direction_up = 0xa,
	_movement_direction_down = 0xb
};

/* s_biped_physics_move::flags */
enum
{
	_move_can_stand_bit = 1,
	k_move_slipping = 1,
	k_move_can_stand = 1 << _move_can_stand_bit,
	k_move_end_mode = 4,
	k_move_on_platform = 8
};

/* The move returned by character_physics_compute_move. Its flags report slipping, clearance to stand, a request to
   end the mode and a successful platform velocity sample. k_move_on_platform stays set even when conveyor motion
   replaces the sampled velocity.
   A platform sample sets rotation to identity. In the absence of a sample and conveyor motion,
   a continuing support component supplies the change from the saved orientation, even if the
   rigid body changes. A vehicle with its parking brake fully engaged supplies no such change.
   The move initializer leaves rotation untouched. */
struct s_biped_physics_move
{
	union
	{
		dword flags;
		long signed_flags;
	};
	long direction; /* e_movement_direction */
	byte may_interrupt; /* permits idle to interrupt the current animation */
	byte unknown09[0x3];
	vector3f velocity;
	vector3f forward;
	vector3f up;
	matrix3x3 rotation;
	bool placed;
	byte unknown55[0x3];
	union
	{
		point3f placement; /* where animation tracking puts the biped when placed is set */
		vector3f placement_vector;
	};
	vector3f ground_velocity; /* Conveyor, platform or support velocity when walking, otherwise zero. */
};
CHECK_SIZE(s_biped_physics_move, 0x70);
CHECK_OFFSET(s_biped_physics_move, flags, 0x0);
CHECK_OFFSET(s_biped_physics_move, signed_flags, 0x0);
CHECK_OFFSET(s_biped_physics_move, direction, 0x4);
CHECK_OFFSET(s_biped_physics_move, may_interrupt, 0x8);
CHECK_OFFSET(s_biped_physics_move, velocity, 0xc);
CHECK_OFFSET(s_biped_physics_move, forward, 0x18);
CHECK_OFFSET(s_biped_physics_move, up, 0x24);
CHECK_OFFSET(s_biped_physics_move, rotation, 0x30);
CHECK_OFFSET(s_biped_physics_move, placed, 0x54);
CHECK_OFFSET(s_biped_physics_move, placement, 0x58);
CHECK_OFFSET(s_biped_physics_move, placement_vector, 0x58);
CHECK_OFFSET(s_biped_physics_move, ground_velocity, 0x64);

#endif
