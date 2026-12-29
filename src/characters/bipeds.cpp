// @flags /O2 /arch:SSE /Gr
/* Defines how a biped, a character on foot or in flight, moves, fights and reacts to hits.
   The callback table g_object_type_biped links the object system to spawning, movement and animation.
   biped_tick_movement_and_animation prepares movement each tick. biped_late_update handles contacts after physics.

   Ground contacts guide jumps, landings, footsteps and the choice of a pathfinding sector, an area
   the AI can walk on. Outside multiplayer a biped that stands upright can lean to either side.
   Falling can trigger dialogue or fatal damage. Riders can comment on a tumbling
   vehicle and need a clear place to stand when they get out.
   A marker on the model guides the camera and the point the biped aims from. The collision capsule,
   two spheres joined by a cylinder, helps measure the gap to a melee target.

   Short callbacks live in biped_object_callbacks.cpp. biped_lunge_and_ragdoll.cpp moves the body
   during a melee lunge (a rush at the target) or a fall.
   Death or a knockdown stun puts the biped in fallen physics (_biped_physics_fallen).
   It usually slides on a sphere before it can become a ragdoll (ragdoll_mode), several bodies linked by joints.
   Its physics component (s_physlib_component) can hold the model's bodies even with ragdoll activation disabled. */
#include "tag_groups.h"
#include "collision_flags.h"
#include "object_kinds.h"
#include "object_lifecycle.h"
#include "object_dispatch.h"
#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "character_physics_records.h"
#include "scratch_pose.h"
#include "player_datum.h"
#include "player_control_gamepad_input.h"
#include "unit_record.h"

#include "base_definitions.h"
#include "biped_platform_contact.h"
#include "model_tag.h"
#include "units.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "vector_scale.h"
#include "vector2f_products.h"
#include "normalize3d.h"
#include "physlib_components.h"
#include "object_markers.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include "bit_vector.h"
#include "collision_model_lookup.h"
#include "physics_globals.h"
#include "animation_state.h"
#include "unit_weapon_views.h"
#include "object_tag_definitions.h"
#include <math.h>
#include <string.h>

#include "biped_lunge_and_ragdoll.h"
#include "kill_volumes.h"
#include "unit_object_type.h"
#include "bipeds.h"
#include "biped_airborne.h"
#include "unit_eye_position.h"
#include "command_scripts.h"
#include "breakable_surface_groups.h"
#include "structure_geometry.h"
#include "object_transforms.h"
#include "character_motion_and_contacts.h"
#include "unit_animation_layers.h"
#include "biped_camera_pitch.h"
#include "simulation_entity_create.h"
#include "biped_physics_reset.h"
#include "object_queries.h"
#include "game_time_conversion.h"
#include "unit_requests.h"
#include "unit_animation_control.h"
#include "object_memory_and_update.h"
#include "unit_request_ticks.h"
#include "damage.h"
#include "game_physlib_world.h"
#include "object_attachment.h"
#include "impact_damage_events.h"
#include "physlib_scenery_map.h"
#include "physlib_bsp_surface_keys.h"
#include "scenario_object_placement.h"
#include "simulation_control.h"
#include "game_difficulty_table.h"
#include "unit_accessors.h"
#include "physlib_contact_queries.h"
#include "vector_angle_and_perpendicular.h"
#include "collision_queries.h"
#include "collision_result.h"
#include "biped_airborne_and_motion.h"
#include "curve_tables.h"
#include "actor_path_maneuvers.h"
#include "vector_basis_and_quaternion.h"
#include "pathfinding_surfaces.h"
#include "character_physics_flight.h"
#include "physics_model_body_groups.h"
#include "physlib_component_insertion.h"
#include "game_loop.h"
#include "unit_animation_access.h"
#include "physlib_component_node_body.h"
#include "physlib_component_main_body.h"
#include "object_velocity_change.h"
#include "matrix4x3.h"
#include "quaternion_and_segment_math.h"
#include "weapons.h"
#include "unit_weapon_queries.h"
#include "view_projection_and_weather.h"
#include "physlib_component_constraint_body_indices.h"
#include "matrix_products.h"
#include "ai_unit_contact.h"
#include "scenario_unit_playback.h"
#include "actor_lifecycle.h"
#include "moving_platform_velocity.h"
#include "camera_modes.h"
#include "simulation_objects.h"
#include "object_deletion.h"
#include "ai_dialogue_requests.h"
#include "cutscene_state.h"
#include "biped_death_physics.h"
#include "location_queries.h"
#include "material_impact_response.h"
#include "character_physics_move.h"
#include "animation_movement_input.h"
#include "unit_actions.h"
#include "object_set_placement.h"
#include "game_subsystem_callbacks.h"
#include "game_engine_defaults.h"
#include "biped_object_callbacks.h"
#include "object_base_type.h"
#include "damage_report.h"
#include "object_velocities.h"
#include "impacts.h"
#include "object_script_values.h"
#include "vehicle_tag_definition.h"
#include "x87_round.h"
#include "physics_part_tables.h"
#include "physlib_multisphere_query.h"
#include "bitstream_vectors.h"
#include "object_datum.h"
#include "physics_model_body_assembly.h"
#include "value_limits.h"
#include "whole_byte.h"
#include <stddef.h>

enum
{
	k_exit_placement_attempts = 2,
	k_exit_allow_downward = 1,
	k_bsp_region_shift = 8,
	k_bsp_pair_shift = 16,
	k_ragdoll_joint_scale_count = 4,
	k_melee_height_samples = 3,
	k_biped_dialogue_priority = 0xd
};

enum
{
	// landing_kind, or NONE
	_landing_soft = 0,
	_landing_hard = 1,
	// animation_movement_class
	_movement_idle_or_turn = 0,
	_movement_step_or_airborne = 1,
	_movement_other = 2,
	k_max_biped_counter = 0x7f,
	k_max_stun_ticks = 0xff,
	k_max_long_fall_ticks = 0xfe,
	k_max_ragdoll_bodies = 32,
	k_speed_spread_phases = 0x89,
	k_speed_spread_modifier = 8
};

// These string IDs name an animation, a marker (a point attached to a model)
// and a node (a moving part of the model).
enum
{
	_animation_on_dead_biped = 0x700003d,
	_marker_camera_offset = 0xb0000dd,
	_node_footstep_search = 0x60005ba
};

enum
{
	// Spoken lines
	_dialogue_stunned = 0x14,
	_dialogue_long_fall = 0xe,
	_dialogue_vehicle_fall = 0x54,
	_dialogue_vehicle_tumble = 0x56
};

// Bits of biped_flags. See also bipeds.h and biped_airborne.h.
enum
{
	_biped_slipping_bit = 1,
	_biped_copy_definition_bit = 3,
	_biped_turned_in_lunge_bit = 5,
	_biped_external_force_bit = 7,
	_biped_ragdoll_failed_bit = 8,
	_biped_ragdoll_delayed_bit = 9,
	_biped_ragdoll_blocked_bit = 10,
	_biped_movement_applied_bit = 11,
	_biped_valid_contact_bit = 12,
	_biped_lunge_crouch_bit = 13,
	_biped_lunge_height_started_bit = 14,
	_biped_fatal_fall_checked_bit = 15,
	k_biped_lunge_crouch = 1 << _biped_lunge_crouch_bit,
	k_biped_external_force = 1 << _biped_external_force_bit,
	k_biped_sprinting = 1 << _biped_sprinting_bit,
	k_biped_ground_state = k_biped_airborne_flag | (1 << _biped_slipping_bit),
	k_biped_clear_ragdoll_flags = 0xf8ff, // all but the three ragdoll bits above
	k_biped_flags_high_byte_offset = 1,
	k_block_ragdoll_high_byte = 1 << (_biped_ragdoll_blocked_bit - 8)
};

enum
{
	k_physlib_active = 1 << _unit_physics_active_bit,
	// s_physlib_component::flags
	_component_uses_physics_model_bit = 11,
	_component_ignores_surface_velocity_bit = 18,
	// object_flags
	_object_supports_ground_query_bit = 22,
	// unit.flags in the definition
	_unit_definition_airborne_dialogue_bit = 6,
	_unit_definition_face_body_bit = 11,
	_unit_definition_block_impulses_and_idle_turns_bit = 20,
	// biped.flags in the definition
	_biped_definition_copy_to_biped_flags_bit = 1,
	_biped_definition_fall_immune_bit = 2,
	_biped_definition_tumble_bit = 3,
	_biped_definition_spread_speed_bit = 6,
	_biped_definition_fall_when_stunned_bit = 10,
	_biped_definition_disable_ragdoll_bit = 11,
	k_biped_use_moving_turn_speed = 1,
	// biped.physics.flags in the definition
	_biped_sphere_bit = 1,
	// The flags of a vehicle's definition
	_vehicle_rider_fall_damage_bit = 6,
	// control_flags
	_control_tight_turn_bit = 3,
	k_control_tight_turn = 1 << _control_tight_turn_bit,
	k_control_lean_left = 1 << _input_lean_left_bit,
	k_control_lean_right = 1 << _input_lean_right_bit,

	k_death_animation_flags = k_animation_set_clears_first_flag | k_animation_set_without_transition_flag,
	k_biped_orientation_changed = 4 // This mask marks an orientation change in simulation_entity_mark_changed.
};

#define k_camera_offset_max_step 0.01f
#define k_inverted_exit_delay_seconds 0.55f
#define k_movement_input_threshold 0.1f
#define k_eye_trace_backstep 0.25f
#define k_eye_trace_fraction 0.9f
#define k_eye_clearance 0.05f
#define k_speed_spread_step 0.00729927f
#define k_untargeted_lunge_distance 0.3f
#define k_biped_random_fraction 1.5259022e-05f
#define k_ragdoll_min_hit_distance 0.001f
#define k_ragdoll_opposite_side_scale 0.65f
#define k_minimum_rising_speed 0.001f
#define k_strong_damage_impulse 1.4f
#define k_impulse_spin_angle 1.5707964f
#define k_ground_probe_backstep 0.4f
#define k_support_probe_lift 0.05f
#define k_support_probe_length 2.0f
#define k_lunge_height_speed 0.15f
#define k_ragdoll_root_lift 0.125f
#define k_ragdoll_blend_seconds 0.267f
#define k_ragdoll_exit_speed_squared 1.4f
#define k_ragdoll_min_hit_push 1.5f
#define k_ragdoll_max_hit_push 3.25f
#define k_ragdoll_min_lift 0.75f
#define k_ragdoll_max_lift 1.5f
#define k_ragdoll_hit_scale_limit 0.7f
#define k_ragdoll_hit_body_multiplier 2.0f
#define k_ragdoll_push_down 2.0f
#define k_ragdoll_reposition_seconds 0.3f
#define k_tight_turn_cosine 0.99f
#define k_reverse_turn_cosine 0.9f
#define k_pose_turn_cosine 0.98f
#define k_lunge_turn_radians_per_second 9.424778f
#define k_ragdoll_clearance 0.025f
#define k_minimum_pivot_distance 0.001f
#define k_bump_repeat_seconds 0.1f
#define k_bump_reset_seconds 0.5f
#define k_long_fall_min_airborne_seconds 0.5f
#define k_long_fall_probe_length 6.0f
#define k_long_fall_jump_scale 1.5f
#define k_fall_dialogue_interval_seconds 0.5f
#define k_tumble_spin_range 1.0471976f
#define k_tumble_min_spin 1.5707964f
#define k_tumble_up_threshold 0.8f
#define k_vehicle_fall_probe_length 8.0f
#define k_vehicle_lookahead_seconds 2.0f
#define k_vehicle_gravity_displacement_scale 2.0f // Half the square of the lookahead time.
#define k_vehicle_ground_normal_min 0.3f
#define k_vehicle_upright_threshold 0.6f
#define k_vehicle_turn_rate_threshold 1.5707964f
#define k_skid_delay_seconds 0.1f
#define k_skid_speed_squared 1.0f
#define k_jump_hold_seconds 0.3f
#define k_jump_contact_delay_seconds 0.16f
#define k_pivot_effect_delay_seconds 0.1f
#define k_animation_seconds_per_frame 0.033333335f
#define k_footstep_scale_per_unit 0.007874016f
#define k_footstep_probe_height 0.1f
#define k_idle_transition_delay_seconds 0.1f
#define k_lean_rate 4.0f
#define k_lean_return_rate 6.0f
#define k_melee_weapon_range 2.0f
#define k_melee_range 1.2f
#define k_inverse_melee_range 0.8333333f
#define k_melee_close_yaw 0.87266463f
#define k_melee_far_yaw 0.2617994f
#define k_melee_max_pitch 0.5235988f
#define k_melee_compare_yaw_distance 0.6f

enum
{
	k_vehicle_weapon_idle_seconds = 4,
	_animation_control_preserve_ground_bit = 4
};

// Returns the duration of a movement tick in seconds.
PRIVATE inline real biped_tick_length()
{
	return g_game_time_globals->seconds_per_tick;
}

// The globals tag, a record of game settings, has the share of the speed that a fully stunned player loses. The second
// counts for jumps here and for turning the view in player_control_gamepad_input.cpp.
struct s_biped_player_information
{
	byte unknown00[0x78];
	real walking_stun_penalty;
	real turn_and_jump_stun_penalty;
};
CHECK_OFFSET(s_biped_player_information, walking_stun_penalty, 0x78);
CHECK_OFFSET(s_biped_player_information, turn_and_jump_stun_penalty, 0x7c);

// A scenario placement needs a valid palette entry with a biped tag to create a biped.
// The biped type supplies both block offsets and the placement stride to scenario creation.
struct s_biped_scenario
{
	byte unknown00[0x60];
	s_scenario_block placements;
	s_scenario_block palette;
};
CHECK_OFFSET(s_biped_scenario, placements, 0x60);
CHECK_OFFSET(s_biped_scenario, palette, 0x68);

// A geometry instance places a mesh in the level. Its shape points to the mesh's collision
// tree, a binary space partition (BSP).
struct s_biped_instance_collision
{
	byte unknown00[0xc];
	s_bsp3d *bsp;
};
CHECK_OFFSET(s_biped_instance_collision, bsp, 0xc);

// Indices into s_biped::idle_transition_state. They stay one array to match the original's code.
enum
{
	_idle_request_ticks = 0,
	_last_requested_movement_class = 1,
	k_idle_transition_state_bytes = 2
};

// A live biped as the object table stores it: the common object fields, the unit fields that this file uses,
// the biped's own state and, from physics_mode on, its character physics.
// The biped uses platform_index for contact this tick or last tick.
// The animation state and control blocks follow the fixed fields at offsets measured from the biped.
// Character physics calls take the address of physics_mode as the start of their record.
// The object table needs the full size, so the storage that depends on physics_mode is spelled out here.
// s_biped_record (unit_record.h) is the shorter shared view. It ends after the first dword of that storage.
// unit_eye_position.cpp reads the lunge crouch bit as a bit field and is_fast_lunge as a bool.
struct s_biped : s_object_common_datum
{
	long actor_index;
	byte unknown130[0x134 - 0x130];
	dword unit_flags;
	byte unknown138[0x13c - 0x138];
	long player_index;
	byte unknown140[0x148 - 0x140];
	dword control_flags;
	byte unknown14c[0x150 - 0x14c];
	vector3f facing_goal;
	vector3f aiming_goal;
	vector3f aiming_direction;
	byte unknown174[0x180 - 0x174];
	vector3f looking_goal;
	vector3f looking_direction;
	byte unknown198[0x1b0 - 0x198];
	vector3f control;
	t_whole_byte aiming_mode; /* a recorded animation puts any value here */
	byte unknown1bd[0x1fc - 0x1bd];
	short seat_index;
	byte unknown1fe[0x212 - 0x1fe];
	char primary_weapon_slot;
	byte unknown213[0x2c4 - 0x213];
	real crouch;
	byte unknown2c8[0x2e4 - 0x2c8];
	real stun_strength;
	byte unknown2e8[0x33e - 0x2e8];
	short animation_control_offset;
	byte unknown340[0x348 - 0x340];
	word biped_flags;
	byte animation_movement_class;
	/* _ragdoll_inactive, _ragdoll_active, or _ragdoll_frozen for one at rest that keeps its pose (unit_record.h) */
	union /* one field, read as two types to match the original's code */
	{
		byte ragdoll_mode;
		char signed_ragdoll_mode;
	};
	short landing_kind;
	byte landing_ticks;
	byte landing_duration_ticks;
	long ground_probe_time;
	long ground_surface_index;
	long ground_sector_index;
	long ground_instance_index;
	long ground_object_index;
	long ground_bsp_key;
	point3f last_ground_position;
	vector3f contact_normal;
	point3f ground_hit_position;
	long last_fall_dialogue_time;
	long melee_target_index;
	long bump_object_index;
	byte bump_ticks;
	char airborne_ticks; // Counts loss of support, or starts at the threshold on a forced launch.
	byte slipping_ticks;
	byte pivot_effect_ticks;
	char jump_ticks; // Ticks since takeoff, capped at 127. A walker briefly skips its ground search.
	byte biped_stun_ticks;
	byte jump_hold_ticks;
	byte footstep_scale;
	real bank_angle;
	real torso_lean_fraction;
	byte idle_transition_state[k_idle_transition_state_bytes];
	char lunge_height_steps;
	byte long_fall_ticks;
	byte unknown3ac[0x3c8 - 0x3ac];
	bool has_camera_offset;
	byte unknown3c9[3];
	point3f camera_head_offset;
	long character_definition_index;
	byte physics_mode;
	byte lunge_countdown; /* Ticks left to ignore impacts when the other component index differs from NONE. */
	byte unknown3de[2];
	long physics_object_index;
	// Walking physics remembers a support and confirms it on a repeated contact.
	long carrier_object_index;
	long settled_carrier_index;
	// Physics mode selects the contents of this union. Walking keeps the surface and landing speed.
	union
	{
		long flight_recovery_ticks;
		s_biped_ragdoll_state fallen;
		struct
		{
			long lunge_ticks_left;
			byte unknown3f0[0x3f8 - 0x3f0];
			byte is_fast_lunge;
			byte is_lunge_active;
			byte unknown3fa[0x434 - 0x3fa];
			real lunge_distance_limit;
			byte unknown438[0x444 - 0x438];
			vector3f lunge_initial_aim;
		};
		struct
		{
			byte unknown3ec[0x408 - 0x3ec];
			long support_component_index;
			byte unknown40c[0x44c - 0x40c];
			short ground_material_index;
			byte unknown44e[2];
			vector3f ground_normal;
			real landing_velocity;
		};
	};
	byte unknown460[4];
};
CHECK_SIZE(s_biped, 0x464);
CHECK_OFFSET(s_biped, platform_index, 0xb8);
CHECK_OFFSET(s_biped, rigid_body_flags, 0xc0);
CHECK_OFFSET(s_biped, biped_flags, 0x348);
CHECK_OFFSET(s_biped, airborne_ticks, 0x399);
CHECK_OFFSET(s_biped, jump_ticks, 0x39c);
CHECK_OFFSET(s_biped, idle_transition_state, 0x3a8);
CHECK_OFFSET(s_biped, physics_mode, 0x3dc);
CHECK_OFFSET(s_biped, lunge_countdown, 0x3dd);
CHECK_OFFSET(s_biped, carrier_object_index, 0x3e4);
CHECK_OFFSET(s_biped, settled_carrier_index, 0x3e8);
CHECK_OFFSET(s_biped, has_camera_offset, 0x3c8);
CHECK_OFFSET(s_biped, camera_head_offset, 0x3cc);
CHECK_OFFSET(s_biped, fallen, 0x3ec);
CHECK_OFFSET(s_biped, flight_recovery_ticks, 0x3ec);
CHECK_OFFSET(s_biped, lunge_ticks_left, 0x3ec);
CHECK_OFFSET(s_biped, is_fast_lunge, 0x3f8);
CHECK_OFFSET(s_biped, support_component_index, 0x408);
CHECK_OFFSET(s_biped, lunge_distance_limit, 0x434);
CHECK_OFFSET(s_biped, lunge_initial_aim, 0x444);
// A walker stores its ground material where a fallen biped records the hit tick.
CHECK_OFFSET(s_biped, fallen.hit_time, 0x44c);
CHECK_OFFSET(s_biped, ground_material_index, 0x44c);
CHECK_OFFSET(s_biped, ground_normal, 0x450);
CHECK_OFFSET(s_biped, landing_velocity, 0x45c);

struct s_biped_header
{
	byte unknown00[3];
	byte type;
	byte unknown04[4];
	union
	{
		s_biped *biped;
		s_biped_record *record; // Includes the unit fields and both widths of the biped flags.
		s_vehicle_record *vehicle;
		s_object_common_datum *object;
	};
};
CHECK_SIZE(s_biped_header, sizeof(s_object_header_datum));
CHECK_OFFSET(s_biped_header, vehicle, offsetof(s_object_header_datum, object));

#define BIPED_HEADER_AT(index) (((s_biped_header *)g_object_headers->data)[(index) & k_object_pool_index_mask])
#define BIPED_GET(index) (BIPED_HEADER_AT(index).biped)
#define OBJECT_DEFINITION_BYTES(object) (g_tag_instances[(object)->definition_index & k_tag_index_mask].bytes)
/* the same definition with its type (object_tag_definitions.h): that of a biped, of a unit (such as the
   vehicle a biped rides) or of any object */
#define BIPED_DEFINITION(biped) ((s_biped_definition *)OBJECT_DEFINITION_BYTES(biped))
#define UNIT_DEFINITION(unit) ((s_unit_definition *)OBJECT_DEFINITION_BYTES(unit))
#define OBJECT_DEFINITION(object) ((s_object_definition *)OBJECT_DEFINITION_BYTES(object))

/* Applies the unit settings at the end of the scenario placement to an existing biped. */
// @retail 0xdc4a0
void __stdcall biped_place(long biped_object_index, byte const *placement)
{
	unit_apply_placement(biped_object_index, &((s_scenario_unit_placement const *)placement)->unit);
}

/* Gives a new biped the same clean state as one whose physics is detached and always returns true. */
// @retail 0xdc540
bool __stdcall biped_on_create(long biped_object_index, long placement, long out_of_memory_address)
{
	biped_on_physics_detached(biped_object_index);
	return true;
}

/* Classifies animation sets by how they move the biped. A set names an action such as a step.
   Idle and turns share one class, steps and both airborne sets share another, and all other sets form the third. */
// @retail 0xdd300
char biped_animation_get_movement_class(long animation_set)
{
	char movement_class = _movement_other;

	switch (animation_set)
	{
	case _animation_turn_right:
	case _animation_turn_left:
	case _animation_idle:
		movement_class = _movement_idle_or_turn;
		break;
	case _animation_airborne:
	case _animation_move_back:
	case _animation_move_left:
	case _animation_move_forward:
	case _animation_move_right:
	case _animation_death_airborne:
		movement_class = _movement_step_or_airborne;
		break;
	}
	return movement_class;
}

// Returns this tick's change in crouch, positive while crouching and negative while standing up.
// A command script can override the speed. A fast lunge can bring the biped to full crouch at once.
// @retail 0xdd7d0
real biped_get_crouch_change(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	real speed = definition->biped.crouch_transition_velocity;
	real change;

	if (biped->actor_index != NONE &&
		actor_get(biped->actor_index)->first_command_script_index != NONE)
	{
		command_script_get_crouch_speed(biped->actor_index, &speed);
	}
	change = g_game_time_globals->seconds_per_tick * speed;
	if (TEST_FIELD_BIT((biped->unit_flags >> _unit_crouching_bit) & 1))
	{
		real remaining = 1.0f - biped->crouch;

		if (change > remaining)
		{
			change = remaining;
		}
	}
	else
	{
		change = 0.0f - (change > biped->crouch ? biped->crouch : change);
	}
	if (biped->physics_mode == _biped_physics_lunge && biped->is_fast_lunge &&
		(TEST_FIELD_BIT((biped->biped_flags >> _biped_lunge_crouch_bit) & 1)))
	{
		change = 1.0f - biped->crouch;
		if (!(1.0f > change))
		{
			change = 1.0f;
		}
	}
	return change;
}

/* Converts a nonzero crouch change to vertical speed for an airborne capsule or one crouched
   by a fast lunge. Returns true when it writes the speed. Otherwise it leaves the output alone.
   biped_apply_physics_movement adds the speed. biped_late_update recomputes and subtracts it after physics. */
// @retail 0xdd8e0
bool __stdcall biped_crouch_get_vertical_speed(long biped_object_index, real *crouch_vertical_speed)
{
	s_biped_definition *definition = BIPED_DEFINITION(BIPED_GET(biped_object_index));
	real change = biped_get_crouch_change(biped_object_index);
	bool result = false;

	if (!TEST_FIELD_BIT((definition->biped.physics.flags >> _biped_sphere_bit) & 1) &&
		(biped_is_airborne(biped_object_index) || biped_is_lunge_crouched(biped_object_index)) && change != 0.0f)
	{
		*crouch_vertical_speed = (definition->biped.physics.height_standing - definition->biped.physics.height_crouching) *
			g_game_time_globals->ticks_per_second * change;
		result = true;
	}
	return result;
}

/* Returns true if the cached ground is a two-sided structure surface.
   Such surfaces need a fresh probe on later ticks unless the biped is flying. */
// @retail 0xddf60
bool biped_ground_is_uncacheable(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	bool result = false;

	if (biped->ground_instance_index == NONE && biped->ground_surface_index != NONE && biped->ground_object_index == NONE)
	{
		result = g_structure_collision_bsp->surfaces[biped->ground_surface_index].flags & k_surface_two_sided_flag;
	}
	return result;
}

/* Returns true if the biped needs to wake or stay awake because it lunges, moves by animation,
   receives movement input, is airborne or rides a moving surface. For a fallen body only surface
   motion counts. An active or frozen ragdoll always returns false. */
// @retail 0xddfb0
bool biped_has_reason_to_wake(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	bool on_moving_surface = false;

	if (!biped->ragdoll_mode)
	{
		if (biped->physlib_component_index != NONE)
		{
			s_physlib_component *component = physlib_component_get(biped->physlib_component_index);

			if (component->rigid_bodies.data[0 /* character root */].surface_velocity_mode &&
				!(TEST_FIELD_BIT((component->flags >> _component_ignores_surface_velocity_bit) & 1)))
			{
				on_moving_surface = true;
			}
		}
		if (biped->physics_mode == _biped_physics_lunge)
		{
			return true;
		}
		if (biped->physics_mode == _biped_physics_fallen)
		{
			return on_moving_surface;
		}
		if (!(k_real_epsilon > (real)fabs(biped->control.i * biped->control.i + biped->control.j * biped->control.j +
			biped->control.k * biped->control.k)))
		{
			return true;
		}
		long mode = biped->physics_mode;

		if (mode == _biped_physics_animation || mode == _biped_physics_vertical_animation || biped_is_airborne(biped_object_index))
		{
			return true;
		}
	}
	return on_moving_surface;
}

// Fills the input for the contact test from the biped's position, facing, controls, platform and physics mode.
// A walker uses body facing or aim, as in biped_build_movement_input, to test whether forward input
// pulls it away from a surface.
// @retail 0xdd0d0
void __stdcall biped_build_contact_input(long biped_object_index, s_biped_physics_input *input, bool jumped)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	// A held death pose requests no new ground search if _animation_control_preserve_ground_bit is set. That bit has no
	// field of its own, so both are read from the word that also holds s_unit_animation_control::holds_death_pose.
	word const *animation_flags = (word const *)((byte *)biped + biped->animation_control_offset);
	transform4x3f matrix;
	vector3f facing;

	object_compute_world_transform(biped_object_index, &matrix);
	if (field_bit_test(definition->unit.flags, _unit_definition_face_body_bit))
	{
		facing = matrix.forward;
	}
	else
	{
		facing = BIPED_GET(biped_object_index)->aiming_direction;
	}

	// The contact input uses the platform from this tick or the last. The physics state supplies
	// its own support history separately.
	character_physics_initialize_contact_input(input, (s_character_motion_header *)&biped->physics_mode,
		(long)&definition->biped.physics, biped->physlib_component_index,
		field_bit_test(biped->rigid_body_flags, _carried_by_platform_bit) ||
			field_bit_test(biped->rigid_body_flags, _was_carried_by_platform_bit) ? biped->platform_index : NONE,
		field_bit_test(biped->rigid_body_flags, _object_physics_at_rest_bit), biped_is_airborne(biped_object_index),
		field_bit_test(*animation_flags, _unit_death_pose_bit) &&
			field_bit_test(*animation_flags, _animation_control_preserve_ground_bit),
		k_jump_contact_delay_seconds > biped->jump_ticks * g_game_time_globals->seconds_per_tick, jumped,
		&matrix.position, &facing.xyz, &biped->control.xyz);

	// A walker can reuse its previous support. Animation tracking needs the
	// main body's position in addition to the object's world position.
	switch (biped->physics_mode)
	{
	case _biped_physics_walking:
		input->valid = true;
		input->support_component_index = biped->support_component_index;
		break;
	case _biped_physics_flying:
	case _biped_physics_lunge:
		input->valid = true;
		break;
	case _biped_physics_fallen:
		input->ragdoll_active_or_frozen = biped->ragdoll_mode != _ragdoll_inactive;
		input->valid = true;
		break;
	case _biped_physics_animation:
	case _biped_physics_vertical_animation:
	{
		s_physlib_component *component = physlib_component_get(biped->physlib_component_index);
		point3f position;

		physlib_component_rigid_body_position_get(physlib_component_main_rigid_body_index_get(component), component,
			&position);
		input->position = position;
		input->valid = true;
		break;
	}
	default:
		__assume(0);
	}
}

/* Updates camera_head_offset, the target offset from the biped's root node for the player's camera.
   The target follows the model's camera marker, or the head, or the root itself if neither exists.
   The camera keeps the target at least the exclusion distance ahead of the root.
   Camera pitch and the definition's movement settings determine how far the eye moves toward that target.
   The offset runs along the horizontal axes of the clamped aim and world up.
   The first one is taken at once. After that it moves at most 0.01 units per tick on each axis.
   It stays fixed during an action or offhand overlay, an animation layered over the base pose. */
// @retail 0xde190
void biped_camera_update_offset(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->player_index != NONE && !unit_animation_overlay_is_playing(biped_object_index))
	{
		transform4x3f const *root_node = object_node_matrix(object_get(biped_object_index), 0);
		s_object_marker marker;
		vector3f offset;
		vector3f aim;
		vector2f forward;
		vector2f left;
		point3f local;

		if (!object_find_markers(biped_object_index, _marker_camera_offset, &marker, 1, false))
		{
			object_find_markers(biped_object_index, _marker_head, &marker, 1, false);
		}
		offset.i = marker.matrix.position.x - root_node->position.x;
		offset.j = marker.matrix.position.y - root_node->position.y;
		offset.k = marker.matrix.position.z - root_node->position.z;
		aim = biped->aiming_direction;
		unit_clamp_aim_direction(biped_object_index, &aim, /* looking */ false);
		biped_camera_get_horizontal_axes(&aim, &biped->up, &forward, &left);
		local.x = forward.j * offset.j + forward.i * offset.i;
		local.y = left.j * offset.j + left.i * offset.i;
		local.z = offset.k;
		if (biped->has_camera_offset)
		{
			for (long component = 0; component < (long)NUMBEROF(local.n); ++component)
			{
				real *current = &biped->camera_head_offset.n[component];
				real difference = local.n[component] - *current;
				if (difference < -k_camera_offset_max_step)
					difference = -k_camera_offset_max_step;
				else if (difference > k_camera_offset_max_step)
					difference = k_camera_offset_max_step;
				biped->camera_head_offset.n[component] += difference;
			}
		}
		else
		{
			biped->camera_head_offset = local;
			biped->has_camera_offset = true;
		}
	}
}

/* Resets movement, landing, stun, crouch, melee target and ground contact and restores default physics.
   A jump_ticks of k_max_biped_counter stands for a jump long ago. */
// @retail 0xde4c0
void __stdcall biped_on_physics_detached(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	s_biped *current;

	biped->biped_flags = 0;
	biped->animation_movement_class = _movement_idle_or_turn;
	biped->ragdoll_mode = _ragdoll_inactive;
	biped->landing_ticks = 0;
	biped->landing_duration_ticks = 0;
	biped->landing_kind = NONE;
	biped->last_fall_dialogue_time = NONE;
	biped->melee_target_index = NONE;
	biped->bump_object_index = NONE;
	biped->bump_ticks = 0;
	biped->airborne_ticks = 0;
	biped->slipping_ticks = 0;
	biped->pivot_effect_ticks = 0;
	biped->jump_ticks = k_max_biped_counter;
	biped->biped_stun_ticks = 0;
	biped->jump_hold_ticks = 0;
	biped->crouch = 0.0f;
	biped->bank_angle = 0.0f;
	biped->torso_lean_fraction = 0.0f;
	object_get_world_position(biped_object_index, &biped->last_ground_position);
	// The ground cache uses a fresh lookup after the world position query.
	current = BIPED_GET(biped_object_index);
	current->ground_surface_index = NONE;
	current->ground_sector_index = NONE;
	current->ground_instance_index = NONE;
	current->ground_object_index = NONE;
	current->ground_bsp_key = NONE;
	current->ground_probe_time = NONE;
	word_flags_set(&biped->biped_flags, _biped_copy_definition_bit,
		TEST_FIELD_BIT((definition->biped.flags >> _biped_definition_copy_to_biped_flags_bit) & 1));
	biped->character_definition_index = NONE;
	biped->physics_object_index = biped_object_index;
	biped->physics_mode = _biped_physics_none;
	biped->carrier_object_index = NONE;
	biped->settled_carrier_index = NONE;
	biped_restore_default_physics(biped_object_index);
}

bool __stdcall biped_can_see_melee_target(long biped_object_index, long target_index);

// Starts a melee lunge at the given target or clears the target for NONE.
// A player needs a clear view for a normal lunge at another biped. A fast lunge can force a crouch.
// Once the lunge starts, the target can only be cleared.
// @retail 0xdee60
void biped_set_melee_target(long biped_object_index, long target_index, bool fast_lunge)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (target_index != NONE)
	{
		if (biped->physics_mode != _biped_physics_lunge)
		{
			biped->biped_flags &= ~k_biped_lunge_crouch;
			biped->lunge_height_steps = 0;
			if (fast_lunge || biped->player_index == NONE || biped_can_see_melee_target(biped_object_index, target_index))
			{
				biped->melee_target_index = target_index;
				character_physics_set_mode(&biped->physics_mode, _biped_physics_lunge);
				biped->is_fast_lunge = fast_lunge;
				biped->lunge_initial_aim = biped->aiming_direction;
				if (fast_lunge && !TEST_FIELD_BIT((biped->unit_flags >> _unit_crouching_bit) & 1))
				{
					biped->biped_flags |= k_biped_lunge_crouch;
				}
			}
			else
			{
				biped->melee_target_index = NONE;
			}
		}
	}
	else
	{
		biped->melee_target_index = NONE;
	}
}

void __stdcall biped_request_vehicle_airborne_dialogue(long biped_object_index);
void biped_check_fatal_descent(long biped_object_index);
bool __stdcall biped_update_stun_recovery(long biped_object_index);
bool __stdcall biped_update_facing(long biped_object_index, long *animation_request);
void __stdcall biped_build_movement_input(long biped_object_index, s_biped_movement_input *movement_input);
bool __stdcall biped_apply_physics_movement(long biped_object_index, long *animation_request,
	s_biped_movement_input *movement_input);
bool __stdcall biped_update_ragdoll(long biped_object_index);
bool __stdcall biped_update_ragdoll_animation(long biped_object_index, long *animation_request,
	s_biped_movement_input *movement_input);
void __stdcall biped_manage_fall_and_tumble(long biped_object_index, long *animation_request);
void __stdcall biped_advance_touchdown_recovery(long biped_object_index, long *animation_request);
void biped_play_skid_effect(long biped_object_index);
void biped_play_pivot_effect(long biped_object_index);

// Bits of vitality_flags. body_depleted marks a dead biped throughout this file.
// The common object exposes that bit too. Fatal falls also test immunity in the same word.
struct s_biped_vitality_flags
{
	word : 1;
	word : 1;
	word body_depleted : 1;
	word : 4;
	word is_invulnerable : 1;
};

// Updates movement and animation each tick and returns true to keep the biped awake.
// Riders follow their controlling parent. Others turn, move and choose an animation using the previous contact test.
// A fatal fall can mark a nonplayer biped for deletion.
// Without a physics component the tick does nothing and returns false.
// @retail 0xdd360
bool __stdcall biped_tick_movement_and_animation(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	long parent_index = object_get_controlling_parent(biped->parent_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(biped);
	bool keep_awake = false;
	// The first two words request a mode and a set. The last holds the idle and crouch bytes.
	long animation_request[k_animation_request_words];

	if (biped->physlib_component_index != NONE)
	{
		memset(animation_request, 0, sizeof(animation_request));
		animation_request[k_animation_request_mode_word] = _string_id_current;
		animation_request[k_animation_request_set_word] = _animation_idle;
		keep_awake = biped_update_stun_recovery(biped_object_index);

		// Riders follow their parent. An overturned vehicle can force a delayed exit.
		if (parent_index != NONE)
		{
			s_biped_header *header = &BIPED_HEADER_AT(parent_index);
			long parent_type = header->type;

			if (parent_type == _object_kind_vehicle)
			{
				s_vehicle_record *vehicle = header->vehicle;

				biped_request_vehicle_airborne_dialogue(biped_object_index);
				if (g_current_game->simulation_mode != _simulation_distributed_client)
				{
					biped_check_fatal_descent(biped_object_index);
				}
				if (g_current_game->simulation_mode != _simulation_distributed_client && vehicle->inverted_contact_ticks > 0)
				{
					long delay = real_to_long(g_game_time_globals->ticks_per_second * k_inverted_exit_delay_seconds);

					// The seat can shorten or extend the wait before a forced exit.
					if (biped->seat_index != NONE)
					{
						s_unit_definition *parent_unit_tag = UNIT_DEFINITION(BIPED_HEADER_AT(biped->parent_index).vehicle);
						s_unit_seat_definition *seat = (s_unit_seat_definition *)parent_unit_tag->unit.seats.address +
							biped->seat_index;

						if (seat->inverted_exit_delay > 0.0f)
						{
							delay = game_time_seconds_to_ticks(seat->inverted_exit_delay);
						}
					}
					if (vehicle->inverted_contact_ticks > delay)
					{
						unit_request_by_type(biped_object_index, _unit_request_vehicle_exit_immediate);
					}
				}
				keep_awake = true;
			}
			else if (parent_type == _object_kind_biped)
			{
				animation_request[k_animation_request_set_word] = TEST_FIELD_BIT(header->object->body_depleted) ?
					_animation_on_dead_biped : _animation_on_live_biped;
				keep_awake = true;
			}
		}
		else
		{
			s_biped_movement_input movement_input;

			// Walkers normally turn in the horizontal plane.
			if (TEST_FIELD_BIT(biped->body_depleted) ||
				(biped->physics_mode != _biped_physics_flying &&
					!(TEST_FIELD_BIT((definition->biped.physics.flags >> _biped_align_to_surface_bit) & 1))))
			{
				biped->facing_goal.k = 0.0f;
				if (vector3f_normalize_get_length(&biped->facing_goal) == 0.0f)
				{
					biped->facing_goal = *g_real_math_forward3d;
				}
			}

			// Discard small control inputs before steering.
			biped->animation_movement_class = biped_animation_get_movement_class(state->current_set);
			if (k_movement_input_threshold * k_movement_input_threshold > length_sq3f(&biped->control))
			{
				biped->control = *g_real_math_zero_vector3d;
			}

			// Count ticks without support so biped_is_airborne can delay the fall animation across brief gaps.
			if (TEST_FIELD_BIT(biped->biped_flags & k_biped_airborne_flag))
			{
				if (biped->airborne_ticks < k_max_biped_counter)
				{
					biped->airborne_ticks++;
				}
				keep_awake = true;
			}
			else
			{
				biped->airborne_ticks = 0;
			}
			if (TEST_FIELD_BIT((biped->biped_flags >> _biped_slipping_bit) & 1))
			{
				if ((char)biped->slipping_ticks < k_max_biped_counter)
				{
					biped->slipping_ticks++;
				}
				keep_awake = true;
			}
			else
			{
				biped->slipping_ticks = 0;
			}
			movement_input.animation_graph_index = NONE;
			movement_input.animation_index = NONE;

			// Steer first so the movement request uses the new facing.
			keep_awake |= biped_update_facing(biped_object_index, animation_request);
			biped_build_movement_input(biped_object_index, &movement_input);
			character_physics_update_orientation(&biped->physics_mode, &biped->forward, &biped->up, &movement_input);
			keep_awake |= biped_apply_physics_movement(biped_object_index, animation_request, &movement_input);

			// A landing takes precedence over a skid until recovery ends.
			switch (biped->physics_mode)
			{
			case _biped_physics_walking:
				if (biped_is_airborne(biped_object_index))
				{
					biped_manage_fall_and_tumble(biped_object_index, animation_request);
				}
				else if (biped->landing_kind != NONE)
				{
					biped_advance_touchdown_recovery(biped_object_index, animation_request);
				}
				else if (TEST_FIELD_BIT((biped->biped_flags >> _biped_slipping_bit) & 1))
				{
					biped_play_skid_effect(biped_object_index);
				}
				keep_awake = true;
				break;
			case _biped_physics_fallen:
				keep_awake |= biped_update_ragdoll(biped_object_index);
				keep_awake |= biped_update_ragdoll_animation(biped_object_index, animation_request, &movement_input);
				break;
			}
			biped_play_pivot_effect(biped_object_index);
		}
		biped_camera_update_offset(biped_object_index);

		// An unfinished base animation keeps a resting dead body awake unless frozen.
		if (TEST_FIELD_BIT(biped->body_depleted) &&
			(biped->motion_state_flags & k_motion_at_rest))
		{
			if (unit_animation_base_is_unfinished(biped_object_index))
			{
				object_request_late_update(biped_object_index);
				keep_awake = true;
			}
			else
			{
				biped->biped_flags &= ~(long)k_biped_ground_state;
			}
		}
		else
		{
			biped->last_active_time = g_game_time_globals->game_time;
			object_request_late_update(biped_object_index);
			// The biped is fetched again to match the original's code.
			biped = BIPED_GET(biped_object_index);
			keep_awake = true;
			if (biped->replication_entity_index != NONE)
			{
				simulation_entity_mark_changed(biped->replication_entity_index, k_biped_orientation_changed);
			}
		}

		// Advance active actions before the animation channels.
		bool action_still_updating = unit_action_advance_active_requests(biped_object_index);

		keep_awake |= unit_animation_advance_channels(biped_object_index, animation_request) | action_still_updating;
	}
	return keep_awake;
}

// This view of s_damage_event uses a plain short for the material index to match the original's code.
// The caller sets it to NONE before damage_event_initialize sets it again.
// The macro gives the view the name s_damage_event, so that the damage functions take it as it is.
#define s_biped_damage_event_view s_damage_event
struct s_biped_damage_event_view
{
	long definition_index;
	dword flags;
	s_damage_owner owner;
	byte unknown14[0x7c - 0x14];
	short material_index;
	byte unknown7e[0x84 - 0x7e];
	t_whole_byte damage_kind; /* Six low bits for damage kind, two for modifier.
	                                Here true means _damage_fatal_fall for falls and kill volumes. */
	byte unused_after_damage_kind[0x88 - 0x85];
};
#undef s_biped_damage_event_view

CHECK_SIZE(s_damage_event, 0x88);
CHECK_OFFSET(s_damage_event, owner, 8);
CHECK_OFFSET(s_damage_event, material_index, 0x7c);
CHECK_OFFSET(s_damage_event, damage_kind, 0x84);

void biped_check_long_fall(long biped_object_index);
bool biped_update_jump_control(long biped_object_index);
void biped_begin_landing_recovery(long biped_object_index, real impact_speed);
void __stdcall biped_track_touching_object(long biped_object_index, long object_index, void *body_velocity);

#define BIPED_SURFACE_UNCACHEABLE(bsp, surface) ((bsp)->surfaces[surface].flags & k_surface_two_sided_flag)

/* Updates crouch, jumping and ground contact after physics and checks kill volumes.
   Ground can be the level's own mesh, a mesh placed in the level (a geometry instance) or an object.
   For a two-sided instance surface, only the instance index is saved. The external force flag always clears. */
// The order of the ground tests and stores is written this way to match the original's code.
// @retail 0xdd990
void __stdcall biped_late_update(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->physlib_component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(biped->physlib_component_index);
		s_object_common_datum *root = BIPED_HEADER_AT(object_get_root(biped_object_index)).object;
		real crouch_change = biped_get_crouch_change(biped_object_index);
		real crouch_vertical_speed;
		bool jumped;

		// Kill volumes use fatal falling damage. Distributed clients skip the damage.
		biped_check_long_fall(biped_object_index);
		if (!(root->motion_state_flags & k_motion_at_rest) &&
			kill_volume_is_object_inside(biped_object_index))
		{
			word_flags_set(&biped->biped_flags, _biped_fatal_fall_checked_bit, true);
			if (g_current_game->simulation_mode != _simulation_distributed_client)
			{
				s_damage_event damage;

				damage.material_index = NONE;
				damage_event_initialize(&damage, ((s_falling_damage_settings *)g_globals_tag->falling_damage)->fatal_fall_damage_index);
				// The console stores this damage kind as a bool. True gives 1 (_damage_fatal_fall).
				damage.damage_kind = true;
				damage.flags |= k_damage_kill_outright;
				object_get_damage_owner(biped_object_index, &damage.owner);
				damage_apply_to_object(&damage, biped_object_index, NONE, NONE, NONE, NULL);
			}
		}

		// Undo the vertical speed correction for the change in capsule height.
		if (biped_crouch_get_vertical_speed(biped_object_index, &crouch_vertical_speed))
		{
			vector3f velocity;

			object_root_read_velocities(biped_object_index, &velocity, NULL);
			velocity.k -= crouch_vertical_speed;
			object_store_velocities(biped_object_index, &velocity, NULL, false);
			physlib_object_set_velocity(biped_object_index, &velocity, NULL, /* force */ true);
			/* Added in this order to match the original's code. */
			real speed_squared = velocity.i * velocity.i + velocity.k * velocity.k;

			speed_squared += velocity.j * velocity.j;
			if (speed_squared > k_real_epsilon)
			{
				object_set_physics_at_rest(biped_object_index, false);
				object_wake_with_parents(biped_object_index);
				object_request_late_update(biped_object_index);
			}
		}
		biped->crouch = PIN(crouch_change + biped->crouch, 0.0f, 1.0f);

		// Refresh ground information after a jump, with active bodies or with physics off.
		word_flags_set(&biped->biped_flags, _biped_movement_applied_bit, false);
		jumped = biped_update_jump_control(biped_object_index);
		if (physlib_component_any_rigid_body_active(component) || jumped ||
			!(TEST_FIELD_BIT((biped->rigid_body_flags >> _unit_physics_active_bit) & 1)))
		{
			word_flags_set(&biped->biped_flags, _biped_valid_contact_bit, false);
			object_get_world_position(biped_object_index, &biped->last_ground_position);
			if (!(TEST_FIELD_BIT((biped->rigid_body_flags >> _object_physics_at_rest_bit) & 1)))
			{
				biped->ground_surface_index = NONE;
				biped->ground_sector_index = NONE;
				biped->ground_instance_index = NONE;
				biped->ground_object_index = NONE;
				biped->ground_bsp_key = NONE;
			}

			// A platform can move a fallen body even while it is out of the physics world.
			if ((biped->parent_index == NONE && (TEST_FIELD_BIT((biped->rigid_body_flags >> _unit_physics_active_bit) & 1))) ||
				(biped->physics_mode == _biped_physics_fallen && biped->fallen.platform_node_index != NONE))
			{
				s_biped_physics_input input;
				s_biped_physics_result result;
				long contact_index;

				biped_build_contact_input(biped_object_index, &input, jumped);
				character_physics_update_contacts(&biped->physics_mode, &result, &input);
				contact_index = result.contact_index;
				if (!(biped->motion_state_flags & k_motion_at_rest) && contact_index != NONE &&
					PIN(contact_index, 0, component->contacts.size) == contact_index)
				{
					// This first contact lookup uses a byte stride. Indexing the array here changes the generated code.
					s_physlib_component_contact *entry =
						(s_physlib_component_contact *)((byte *)component->contacts.data +
						contact_index * (long)sizeof(s_physlib_component_contact));
					dword key = entry->shape_key;
					// A two-sided instance still counts as support even when its surface cannot be cached.
					bool ground_source_found = false;

					// The shape key identifies a level surface, a geometry instance or a scenery permutation
					// (one version of a model part). The BSP key selects the collision mesh.
					if (key != NONE)
					{
						long index = key & k_level_key_index_mask;
						long surface_or_region_permutation =
							(key >> k_level_key_part_shift) & k_level_key_part_mask;

						switch (key >> k_level_key_kind_shift)
						{
						case _level_key_kind_structure_surface:
							biped->ground_instance_index = NONE;
							biped->ground_surface_index = index;
							biped->ground_object_index = NONE;
							biped->ground_bsp_key = NONE;
							biped->ground_sector_index = NONE;
							ground_source_found = true;
							break;
						case _level_key_kind_instance_surface:
						{
							s_structure_bsp_tag *structure = g_loaded_level_section;
							s_structure_geometry_instance *instance = &structure->instances[index];
							s_structure_instance_definition *definition = &structure->instance_definitions[instance->definition_index];
							s_bsp3d *bsp = ((s_biped_instance_collision *)definition->shape_storage)->bsp;

							if (!BIPED_SURFACE_UNCACHEABLE(bsp, surface_or_region_permutation))
							{
								biped->ground_instance_index = index;
								biped->ground_surface_index = surface_or_region_permutation;
								biped->ground_object_index = NONE;
								biped->ground_bsp_key = NONE;
								biped->ground_sector_index = NONE;
							}
							else
							{
								biped->ground_instance_index = index;
							}
							ground_source_found = true;
							break;
						}
						case _level_key_kind_collision_scenery:
						{
							long object_index = g_physlib_scenery_map[index];

							if (object_index != NONE &&
								(TEST_FIELD_BIT((BIPED_HEADER_AT(object_index).object->object_flags >> _object_supports_ground_query_bit) & 1)))
							{
								s_object_common_datum *object = BIPED_HEADER_AT(object_index).object;
								s_model_tag_view *model =
									(s_model_tag_view *)g_tag_instances[OBJECT_DEFINITION(object)->model.tag_index & k_tag_index_mask].bytes;

								// For scenery, the middle bits pack a 5-bit model region and an 8-bit permutation.
								// Their collision indices form the high two bytes of the BSP key.
								// The permutation is loaded as an unsigned byte before conversion to char.
								// Read the region byte before sign extension to keep the BSP key calculation in order.
								s_model_region_mapping *region =
									&model->region_mappings[surface_or_region_permutation & k_scenery_key_region_mask];
								long permutation = (char)*(byte *)&region->permutations[
									(surface_or_region_permutation >> k_scenery_key_permutation_shift) &
									k_scenery_key_permutation_mask].collision_index;
								dword bsp_key = (((char)((byte *)region)[offsetof(s_model_region_mapping, collision_index)]
									<< k_bsp_region_shift) | (permutation & k_scenery_key_permutation_mask))
									<< k_bsp_pair_shift;
								s_collision_model_lookup lookup;
								s_collision_model_lookup *lookup_pointer = &lookup;

								if (lookup_pointer->initialize(object_index))
								{
									s_bsp3d *bsp = collision_model_object_resolve_bsp_key(lookup_pointer, bsp_key);

									if (!BIPED_SURFACE_UNCACHEABLE(bsp, entry->surface_index))
									{
										biped->ground_instance_index = NONE;
										biped->ground_object_index = object_index;
										biped->ground_surface_index = entry->surface_index;
										biped->ground_bsp_key = bsp_key;
										biped->ground_sector_index = NONE;
										ground_source_found = true;
									}
								}
							}
							break;
						}
						}
					}

					// Even without a surface, keep a supporting object that allows ground queries.
					if (!ground_source_found && entry->object_index_b != NONE &&
						(TEST_FIELD_BIT((BIPED_HEADER_AT(entry->object_index_b).object->object_flags >> _object_supports_ground_query_bit) & 1)))
					{
						biped->ground_instance_index = NONE;
						biped->ground_object_index = entry->object_index_b;
						biped->ground_surface_index = NONE;
						biped->ground_bsp_key = NONE;
						biped->ground_sector_index = NONE;
					}
				}

				// A recent impact adds to the walker's platform-relative approach speed.
				if (biped->physics_mode == _biped_physics_walking && (result.low_flags & k_contact_landed))
				{
					real impact_speed = biped->landing_velocity;

					if (physlib_component_last_impact_is_recent(component))
					{
						impact_speed = component->recent_impact_speed + impact_speed;
					}
					biped_begin_landing_recovery(biped_object_index, impact_speed);
				}

				// A later probe can start above the hit and trace against its normal.
				if (contact_index != NONE)
				{
					s_physlib_component_contact *entry = &component->contacts.data[contact_index];

					biped->ground_hit_position = entry->position;
					biped->contact_normal = entry->normal;
					vector3f_normalize_or_default(&biped->contact_normal, g_real_math_up3d);
					word_flags_set(&biped->biped_flags, _biped_valid_contact_bit, true);
					biped->last_ground_position = biped->ground_hit_position;
				}

				// The AI contact can be a different object from the ground surface.
				// Save the airborne result for the next movement tick.
				biped_track_touching_object(biped_object_index, result.touching_object_index,
					&component->rigid_bodies.data[0 /* character root */].linear_velocity);
				word_flags_set(&biped->biped_flags, _biped_airborne_bit, (result.low_flags & k_contact_airborne) != 0);
			}
		}
	}
	word_flags_set(&biped->biped_flags, _biped_external_force_bit, false);
}

real biped_get_speed_scale(long biped_object_index);
void __stdcall biped_measure_melee_target(long biped_object_index, long target_index, vector3f *aim_direction, point3f *measurement);
void biped_get_animation_motion(long biped_object_index, point3f *position, vector3f *velocity);

/* Raises eye from the biped's origin to its eyes: up by the scaled eye height for the supplied crouch fraction,
   then toward the head by the offset that belongs to the camera's pitch.
   Walls limit that offset. One trace goes back 0.25 units, or 90 percent of the way to a hit. From there a second
   goes one unit toward the head, and the eye stays at least 0.05 units short of what it hits. */
PRIVATE __forceinline void biped_eye_raise(long biped_object_index, s_biped *self, s_biped_definition *self_definition, real crouch,
	point3f *eye)
{
	point3f head;
	vector3f forward;
	vector3f up;
	vector3f direction;
	s_collision_test_result collision;

	{
		// This separate copy of the point stands to match the original's code.
		point3f scratch;

		real_point3d_set(&scratch, eye->x, eye->y, eye->z);
	}
	eye->z += ((1.0f - crouch) * self_definition->biped.standing_camera_height +
		self_definition->biped.crouching_camera_height * crouch) *
		self->scale;
	head = *eye;
	collision.material_type = NONE;
	forward = self->aiming_direction;
	vector3f_get_up_for_forward(&forward, &up);
	biped_camera_apply_pitch_offset(biped_object_index, &head, &forward, &up);
	vector3d_from_points3d(eye, &head, &direction);
	if (vector3f_normalize_get_length(&direction) > 0.0f)
	{
		vector3f back;
		point3f start;

		vector3f_scale(&direction, -k_eye_trace_backstep, &back);
		if (collision_trace_line(k_collision_eye_position_mask, eye, &back, NONE, NONE, &collision))
		{
			real t = collision.t * k_eye_trace_fraction;

			vector3f_add_scaled((vector3f const *)eye, &back, t, (vector3f *)&start);
		}
		else
		{
			start = collision.point;
		}
		if (collision_trace_line(k_collision_eye_position_mask, &start, &direction, NONE, NONE,
			&collision))
		{
			vector3f to_hit;
			vector3f to_head;

			vector3d_from_points3d(&start, &collision.point, &to_hit);
			vector3d_from_points3d(&start, &head, &to_head);
			if (dot3f(&to_hit, &direction) < dot3f(&to_head, &direction) + k_eye_clearance)
			{
				eye->x = collision.point.x - direction.i * k_eye_clearance;
				eye->y = collision.point.y - direction.j * k_eye_clearance;
				eye->z = collision.point.z - direction.k * k_eye_clearance;
			}
			else
			{
				*eye = head;
			}
		}
		else
		{
			*eye = head;
		}
	}
}

/* Writes the point that the biped aims from. mode is an e_aim_origin_mode: its eyes now, its eyes if it stood or
   crouched at origin, or origin plus the three offsets (e_aim_origin_offset).
   _aim_origin_current uses standing eye height during a fast lunge that forces the biped to crouch
   (biped_is_lunge_crouched). */
PRIVATE __forceinline void biped_eye_point(point3f *point, long biped_object_index, short mode, point3f const *origin,
	vector3f const *forward, real const *offsets)
{
	s_biped *self = BIPED_GET(biped_object_index);
	s_biped_definition *self_definition = BIPED_DEFINITION(self);
	real crouch;

	if (mode == _aim_origin_current)
	{
		object_get_world_position(biped_object_index, point);
	}
	else
	{
		*point = *origin;
	}
	if (mode == _aim_origin_weapon_offset)
	{
		vector3f side;

		vector3f_assign(&side, 0.0f - forward->j, forward->i, 0.0f);
		vector3f_add_scaled((vector3f const *)point, forward, offsets[_aim_origin_offset_forward], (vector3f *)point);
		vector3f_add_scaled((vector3f const *)point, &side, offsets[_aim_origin_offset_left], (vector3f *)point);
		point->z = offsets[_aim_origin_offset_up] + point->z;
		return;
	}
	switch (mode)
	{
	case _aim_origin_standing:
		crouch = 0.0f;
		break;
	case _aim_origin_crouching:
		crouch = 1.0f;
		break;
	default:
		crouch = biped_is_lunge_crouched(biped_object_index) ? 0.0f : self->crouch;
		break;
	}
	biped_eye_raise(biped_object_index, self, self_definition, crouch, point);
}

/* Builds movement input for the current physics mode. A hard landing sets the speed scale to zero.
   Otherwise _biped_definition_spread_speed_bit lets bipeds of one type move at different speeds.
   With this bit set and aiming_mode at _unit_aim_default, 1 plus the difficulty modifier times
   (unsigned object index modulo 137) / 137 replaces the walking and stun adjustments. */
// @retail 0xdc5c0
void __stdcall biped_build_movement_input(long biped_object_index, s_biped_movement_input *movement_input)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	// Separate tag lookups for the unit and biped fields match the original's code.
	s_biped_definition *unit_tag = BIPED_DEFINITION(biped);
	s_biped_struct_definition *biped_record = &BIPED_DEFINITION(biped)->biped;
	long component_index = biped->physlib_component_index;
	s_physlib_component *component = physlib_component_get(component_index);
	// The mode setters use a view that groups the two animation indices.
	s_character_physics_motion_input *movement_fields = (s_character_physics_motion_input *)movement_input;
	// The saved offsets locate the two animation blocks within this biped.
	short control_offset = biped->animation_control_offset;
	s_unit_animation_control const *animation_control = (s_unit_animation_control const *)((byte *)biped + control_offset);
	short state_offset = biped->animation_state_offset;
	s_animation_state *state = (s_animation_state *)((byte *)biped + state_offset);
	long animation_set = state->current_set;
	bool scripted_animation = animation_set == _animation_scripted;
	long standing_shape = 0;
	real boost;
	point3f position;
	real speed_scale = 1.0f;
	vector3f velocity;
	vector3f facing;

	// Take the velocity from physics unless the body is fixed.
	object_get_world_position(biped_object_index, &position);

	c_physlib_rigid_body_view *rigid_body = physlib_component_rigid_body_get(0 /* character root */, component);
	bool fixed = rigid_body->m_fixed;

	if (!fixed)
	{
		c_physlib_body_motion_state *motion = rigid_body->m_motion;

		vector3f_assign(&velocity, motion->m_linear_velocity(0), motion->m_linear_velocity(1), motion->m_linear_velocity(2));
	}
	else
	{
		velocity = *g_real_math_zero_vector3d;
	}

	dword unit_flags = unit_tag->unit.flags;

	// Use the body heading for units that move independently of aim.
	if (field_bit_test(unit_flags, _unit_definition_face_body_bit))
	{
		facing = biped->forward;
	}
	else
	{
		unit_get_aim_direction(biped_object_index, &facing);
	}

	// A hard landing sets the speed scale to zero. Ordinary walking can lose speed to stun.
	if (biped->landing_kind == _landing_hard)
	{
		speed_scale = 0.0f;
	}
	else
	{
		byte mode = biped->physics_mode;

		if (mode == _biped_physics_walking && field_bit_test(biped_record->physics.flags,
			_biped_movement_player_speeds_bit) && !scripted_animation)
		{
			s_biped_player_information const *settings = (s_biped_player_information const *)g_globals_tag->player_information;
			real walking_speed = biped_get_speed_scale(biped_object_index);
			real penalty = biped->stun_strength * settings->walking_stun_penalty;

			speed_scale = (1.0f - penalty) * walking_speed;
		}

		dword biped_flags = biped_record->flags;

		// Zero is _unit_aim_default.
		if (field_bit_test(biped_flags, _biped_definition_spread_speed_bit) && !biped->aiming_mode)
		{
			real spread = game_get_campaign_modifier(k_speed_spread_modifier);
			dword phase = (dword)biped_object_index % k_speed_spread_phases;

			speed_scale = spread * (phase * k_speed_spread_step) + 1.0f;
		}
	}
	// Request the standing shape on release. Movement physics checks clearance.
	if (!(biped->control_flags & k_control_crouch) && field_bit_test(biped->unit_flags, _unit_crouching_bit))
	{
		long pill_count = biped_record->physics.pill_shapes.count;
		long address;

		// The first capsule or the first sphere's placement is the standing shape.
		// Taking the member addresses through typed pointers changes the generated code.
		if (pill_count)
		{
			long pill_shapes = (long)biped_record->physics.pill_shapes.address;

			address = pill_shapes + (long)offsetof(s_physics_capsule_element, capsule);
		}
		else
		{
			long sphere_shapes = (long)biped_record->physics.sphere_shapes.address;

			address = sphere_shapes + (long)offsetof(s_physics_transformed_sphere, placement);
		}
		standing_shape = address;
	}
	if (biped->control_flags & k_unit_boost_button)
	{
		boost = unit_get_boost_fraction(biped_object_index) * (unit_tag->unit.boost.boost_peak_power - 1.0f) + 1.0f;
	}
	else
	{
		boost = 1.0f;
	}

	// Pass the body velocity here. Walking physics accounts for platform motion.
	// The second read of current_set matches the original's code.
	long turn_animation_set = state->current_set;
	bool turning = turn_animation_set == _animation_turn_left || turn_animation_set == _animation_turn_right;
	s_character_physics_component *physics = (s_character_physics_component *)&biped->physics_mode;

	character_physics_initialize_movement_input(movement_input, physics, state, speed_scale, biped->physlib_component_index,
		biped_object_index, &biped_record->physics, _collision_layer_biped,
		field_bit_test(biped->rigid_body_flags, _unit_physics_active_bit), turning,
		TEST_FIELD_BIT((biped->control_flags >> _control_tight_turn_bit) & 1),
		// field_bit_test reads animation_control->holds_death_pose from the whole word to match the original's code.
		field_bit_test(*(word const *)animation_control, _unit_death_pose_bit),
		field_bit_test(biped->rigid_body_flags, _object_physics_at_rest_bit), biped_is_airborne(biped_object_index),
		field_bit_test(biped->biped_flags, _biped_slipping_bit), biped->biped_stun_ticks != 0, physics_gravity_get(), boost,
		&biped->control, &position, &biped->forward, &biped->up, &biped->facing_goal, &facing, &velocity, standing_shape);

	byte physics_mode = biped->physics_mode;

	// Supply the additional information required by the active physics mode.
	switch (physics_mode)
	{
	case _biped_physics_walking:
	{
		bool after_script = state->current_mode == _animation_mode_after_script;
		real stun = (real)biped->biped_stun_ticks;
		real crouch = biped->crouch;
		real tick_length = g_game_time_globals->seconds_per_tick;
		real recovery_time = definition->biped.stun_recovery_time;
		real rate = tick_length / recovery_time;
		real stun_fraction = rate * stun;
		bool external_force = field_bit_test(biped->biped_flags, _biped_external_force_bit);

		character_physics_set_walking_input(movement_input, physics, scripted_animation, after_script, external_force,
			stun_fraction, crouch);
		break;
	}
	case _biped_physics_flying:
	{
		real crouch = biped->crouch;
		real bank_angle = biped->bank_angle;

		character_physics_set_flight_input(movement_input, bank_angle, biped_object_index, crouch);
		break;
	}
	case _biped_physics_fallen:
	{
		bool keeps_small_shape = biped->ragdoll_mode != _ragdoll_inactive;

		// The 1 lets the fallen body change to a larger sphere (can_expand_shape). A ragdoll keeps the small one.
		character_physics_set_ragdoll_input(physics, movement_fields, 1, keeps_small_shape);
		break;
	}
	case _biped_physics_lunge:
	{
		point3f target_position = position;
		bool has_target = false;
		real distance = 0.0f;
		vector3f target_velocity = *g_real_math_zero_vector3d;

		// Aim at the target itself. Use its root for velocity and the horizontal gap between the two physics
		// components.
		if (biped->melee_target_index != NONE)
		{
			long target_index = biped->melee_target_index;
			long root_index = object_get_root(target_index);
			s_object_common_datum *root = BIPED_HEADER_AT(root_index).object;
			long root_component_index = root->physlib_component_index;
			bool has_component = root_component_index != NONE;

			if (has_component)
			{
				point3f nearest_a;
				point3f nearest_b;

				object_get_world_position(biped->melee_target_index, &target_position);
				object_root_read_velocities(root_index, &target_velocity, NULL);

				bool found_closest_points = physlib_components_find_closest_points(biped->physlib_component_index, root->physlib_component_index,
					&nearest_a, &nearest_b, &distance);

				if (found_closest_points)
				{
					// The lunge discards the measured yaw, pitch and gap. It uses the horizontal
					// gap between the nearest points.
					point3f unused_measurement;
					real dx;
					real dy;
					long melee_target_index = biped->melee_target_index;

					biped_measure_melee_target(biped_object_index, melee_target_index, &biped->lunge_initial_aim, &unused_measurement);
					dx = nearest_b.x - nearest_a.x;
					dy = nearest_b.y - nearest_a.y;

					real squared_length = dx * dx;

					squared_length += dy * dy;

					real length = (real)sqrt(squared_length);
					real separation = length > 0.0f ? length : 0.0f;

					distance = separation;
					has_target = true;
				}

				s_object_header_view *header = object_header_get(biped->melee_target_index);

				// Against a flying biped, change the height of the target point. The original mixes two scales here,
				// so the height is right only if the attacker stands at height zero (docs/notes/original_faults.md).
				// It compares the lower center's world z plus max(radius, height / 2)
				// with the attacker's eye height relative to its origin.
				if (((1 << header->type) & k_object_biped_flag) &&
					// written out to match the original's code
					((s_biped *)object_get(biped->melee_target_index))->physics_mode == _biped_physics_flying)
				{
					point3f eye;
					real radius;
					real height;
					point3f center;

					biped_eye_point(&eye, biped_object_index, _aim_origin_current, NULL, NULL, NULL);

					long melee_target_index = biped->melee_target_index;

					biped_get_collision_capsule(melee_target_index, &center, &height, &radius);

					real extent = radius * 2.0f;

					if (!(extent > height))
					{
						extent = height;
					}

					real half_extent = extent * 0.5f;
					real center_height = center.z;
					real reference_height = half_extent + center_height;
					real attacker_origin_z = movement_input->position.z;
					real eye_z = eye.z;
					real eye_height = eye_z - attacker_origin_z;
					real correction = reference_height - eye_height;

					target_position.z -= correction;
				}
			}
		}

		bool lunge_active = biped->is_lunge_active;

		// With no usable initial target, allow only a short step straight ahead.
		if (!has_target && !lunge_active)
		{
			biped->lunge_distance_limit = k_untargeted_lunge_distance;
			distance = k_untargeted_lunge_distance;
			target_velocity = *g_real_math_zero_vector3d;
			vector3f_add_scaled((vector3f const *)&position, &facing, k_untargeted_lunge_distance, (vector3f *)&target_position);
			has_target = true;
		}
		character_physics_set_lunge_target(movement_fields, has_target, &target_position, &target_velocity.xyz, distance);
		break;
	}
	case _biped_physics_animation:
	case _biped_physics_vertical_animation:
	{
		point3f body;
		vector3f animation_velocity;

		state = UNIT_ANIMATION_STATE(biped);

		biped_get_animation_motion(biped_object_index, &position, &animation_velocity);
		physlib_component_rigid_body_position_get(0 /* character root */, component, &body);
		// The second argument is unused. The last carries the animation velocity.
		character_physics_set_tracking_input(movement_fields, (s_character_physics_component *)&animation_velocity,
			state->current_animation_get(), &body, &position, &animation_velocity.xyz);
		break;
	}
	default:
		__assume(0);
	}
}

/* Requests a push and optional spin from a hit unless the definition blocks damage impulses.
   Living bipeds get half the push. Only flyers and surface-aligned bipeds get extra spin while alive.
   Hits above 1.4 mark the biped airborne, free fallen bodies from their platforms and ragdolls,
   and can spin the dead. Weaker hits give fallen bodies no push. */
// @retail 0xde620
void __stdcall biped_apply_damage_impulse(long biped_object_index, vector3f const *impulse)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);

	if (!(TEST_FIELD_BIT((definition->unit.flags >> _unit_definition_block_impulses_and_idle_turns_bit) & 1)))
	{
		bool strong = impulse->i * impulse->i + impulse->j * impulse->j + impulse->k *
			impulse->k > k_strong_damage_impulse * k_strong_damage_impulse;
		bool request_spin = false;
		vector3f velocity = *impulse;
		vector3f spin = *g_real_math_zero_vector3d;

		// Halve the push for a living biped.
		if (!(TEST_FIELD_BIT(biped->body_depleted)))
		{
			vector3f_scale(&velocity, 0.5f, &velocity);
		}
		word_flags_set(&biped->biped_flags, _biped_slipping_bit, true);
		if ((TEST_FIELD_BIT(biped->body_depleted)) ||
			(TEST_FIELD_BIT((definition->biped.physics.flags >> _biped_align_to_surface_bit) & 1)) ||
			biped->physics_mode == _biped_physics_flying)
		{
			vector3f axis;
			real magnitude;
			real spin_fraction;
			real angle;

			// A vertical hit can request spin with a zero axis.
			cross3f(g_real_math_up3d, &velocity, &axis);
			vector3f_normalize_get_length(&axis);
			magnitude = (real)sqrt(velocity.i * velocity.i + velocity.k * velocity.k + velocity.j * velocity.j);
			spin_fraction = (real)random_next(&g_random_seeds->deterministic_seed) * k_biped_random_fraction;
			/* Written this way to match the original's code. */
			spin.i = axis.i * (angle = spin_fraction * magnitude * k_impulse_spin_angle);
			spin.j = axis.j * angle;
			spin.k = axis.k * angle;
			request_spin = strong || !(TEST_FIELD_BIT(biped->body_depleted));
			if (!request_spin)
			{
				goto apply;
			}
		}

		// A strong impulse can dislodge a fallen body from its platform.
		if (strong)
		{
			biped_mark_airborne(biped_object_index);
			if (biped->physics_mode == _biped_physics_fallen)
			{
				s_biped_ragdoll_state *ragdoll = &biped->fallen;

				ragdoll->contact_ticks = 0;
				ragdoll->grounded_ticks = 0;
				biped_ragdoll_detach_platform(ragdoll, biped_object_index);
				biped_exit_ragdoll(biped_object_index, true);
			}
		}
apply:
		// Weak hits leave the linear velocity of a fallen body alone.
		bool request_push = biped->physics_mode != _biped_physics_fallen || strong;
		if (request_push || request_spin)
		{
			point3f position;

			object_get_world_position(biped_object_index, &position);
			object_apply_impulse(biped_object_index, NONE, &position, request_push ? &velocity : NULL,
				request_spin ? &spin : NULL);
		}

		// A strong hit can turn an unattached nonplayer biped along the horizontal push.
		if (biped->parent_index == NONE && biped->player_index == NONE)
		{
			byte mode_byte = biped->physics_mode;
			long mode = mode_byte;

			if (mode != _biped_physics_animation && mode != _biped_physics_vertical_animation && !biped->ragdoll_mode &&
				(strong || mode_byte != _biped_physics_fallen) &&
				impulse->j * impulse->j + impulse->k * impulse->k + impulse->i * impulse->i > k_strong_damage_impulse *
					k_strong_damage_impulse)
			{
				vector3f away = *impulse;

				away.k = 0.0f;
				if (vector3f_normalize_get_length(&away) > 0.0f)
				{
					object_set_position_and_axes(biped_object_index, NULL, &away, g_real_math_up3d, NULL, false);
				}
			}
		}
	}
}

/* Returns true if the biped can see its melee target. Other object types always count as seen.
   For a biped, one clear trace from the attacker's eye suffices. Test the bounds center for
   a centered biped, otherwise three points along its height. */
// @retail 0xde9d0
bool __stdcall biped_can_see_melee_target(long biped_object_index, long target_index)
{
	bool result = true;
	// Taking the address keeps the caller's index on the stack.
	long const *self_reference = &biped_object_index;
	long self_index = *self_reference;
	s_biped_header *header = &BIPED_HEADER_AT(target_index);

	if ((1 << header->type) & k_object_biped_flag)
	{
		s_object_common_datum *target = header->object;
		s_biped_definition *target_definition = BIPED_DEFINITION(target);
		point3f center;
		point3f eye;
		real height;
		long count;
		long i;

		// Test the center or three heights along the target's capsule.
		if (target_definition->biped.physics.flags & k_biped_centered_shape)
		{
			center = target->bounds_center;
			count = 1;
			height = 0.0f;
		}
		else
		{
			real radius;

			// The capsule writes the radius, but the sight test takes it from the definition.
			biped_get_collision_capsule(target_index, &center, &height, &radius);
			height += target_definition->biped.physics.radius;
			center.z -= target_definition->biped.physics.radius * 0.5f;
			count = k_melee_height_samples;
		}
		// One clear sightline from the attacker's eye is enough.
		biped_eye_point(&eye, self_index, _aim_origin_current, NULL, NULL, NULL);
		result = false;

		for (i = 0; i < count; i++)
		{
			s_collision_test_result collision;
			vector3f vector;

			collision.material_type = NONE;
			vector3d_from_points3d(&eye, &center, &vector);
			if (!collision_trace_line(k_collision_pathfinding_mask, &eye, &vector, self_index, target_index,
				&collision))
			{
				result = true;
				break;
			}
			if (count > 1)
			{
				center.z += height / (real)(count - 1);
			}
		}
	}
	return result;
}

/* Marks an external force for this tick and returns the address of the biped's state flags.
   A phantom can supply the force. It is a volume that pushes or turns bodies inside it
   without generating contacts. */
// @retail 0xdef30
word *biped_mark_external_force(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	biped->biped_flags |= k_biped_external_force;
	return &biped->biped_flags;
}

// The fields belong to s_biped_definition::biped.physics (s_biped_movement).
#define BIPED_PHYSICS_FIELD(bytes, type, field) (*(type *)((bytes) + (long)offsetof(s_biped_definition, biped.physics.field)))

// Writes the collision capsule's lower sphere center, distance between centers and radius in world units.
// Crouching shortens the capsule. A sphere has zero height.
// A centered shape has its origin at the lower center.
// @retail 0xdf5f0
void __stdcall biped_get_collision_capsule(long object_index, point3f *center, real *height, real *radius)
{
	s_biped *biped = BIPED_GET(object_index);
	byte *definition = OBJECT_DEFINITION_BYTES(biped);

	object_get_world_position(object_index, center);

	// This test uses byte addresses to match the original's code when inlined into the melee trace.
	if (!(BIPED_PHYSICS_FIELD(definition, dword, flags) & k_biped_centered_shape))
	{
		center->z += BIPED_PHYSICS_FIELD(definition, real, radius);
	}
	if (TEST_FIELD_BIT((BIPED_PHYSICS_FIELD(definition, dword, flags) >> _biped_sphere_bit) & 1))
	{
		*height = 0.0f;
		*radius = BIPED_PHYSICS_FIELD(definition, real, radius);
	}
	else
	{
		// The distance between sphere centers is the interpolated full height less two radii.
		*height = (BIPED_PHYSICS_FIELD(definition, real, height_crouching) -
			BIPED_PHYSICS_FIELD(definition, real, height_standing)) * biped->crouch +
			BIPED_PHYSICS_FIELD(definition, real, height_standing) -
			BIPED_PHYSICS_FIELD(definition, real, radius) * 2.0f;
		*radius = BIPED_PHYSICS_FIELD(definition, real, radius);
	}
}

#undef BIPED_PHYSICS_FIELD

// Returns the walking speed multiplier, including the player's sprint bonus.
// Rest subtracts from sprint time. After the delay the bonus grows along a square root curve.
// A positive sprint fraction sets the sprint flag.
// @retail 0xdfa60
real biped_get_speed_scale(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	real speed = 1.0f;

	if (biped->player_index != NONE)
	{
		real sprint = 0.0f;
		// The sprint and rest counters share these settings.
		s_player_look_settings *globals = (s_player_look_settings *)g_globals_tag->player_control_bytes;
		s_player_datum *player = PLAYER_DATUM_AT(biped->player_index);
		long delay = real_to_long(g_game_time_globals->ticks_per_second * globals->sprint_delay);
		long duration = real_to_long(g_game_time_globals->ticks_per_second * globals->sprint_duration);
		long used = real_to_long(player->sprint_rest_ticks * globals->sprint_rest_scale);
		long remaining = player->sprint_ticks - used;

		speed = player->speed_scale;
		if (remaining > delay)
		{
			real fraction = (real)(remaining - delay) / (real)(duration - 1);

			sprint = curve_evaluate_transition(PIN(fraction, 0.0f, 1.0f), _transition_curve_square_root);
			if (sprint > 0.0f)
			{
				biped->biped_flags |= (long)k_biped_sprinting;
			}
		}
		speed = (globals->sprint_speed - 1.0f) * sprint + speed;
	}
	return speed;
}

/* Clears the saved surface and probe time so the next ground query can search again. */
// @retail 0xdfd70
void biped_clear_ground_cache(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	biped->ground_surface_index = NONE;
	biped->ground_sector_index = NONE;
	biped->ground_instance_index = NONE;
	biped->ground_object_index = NONE;
	biped->ground_bsp_key = NONE;
	biped->ground_probe_time = NONE;
}

/* Writes the point from which the biped aims. mode is an e_aim_origin_mode: the current eye, the standing or
   crouching eye at origin, or offsets from origin. The work is in biped_eye_point. */
// @retail 0xdef60
void __stdcall biped_get_aim_origin(point3f *point, long biped_object_index, short mode, point3f const *origin,
	vector3f const *forward, real const *offsets)
{
	biped_eye_point(point, biped_object_index, mode, origin, forward, offsets);
}

/* Writes the bottom point, axis and radius of the capsule used for aim assistance.
   The axis runs from the pelvis node to the head node. For a sphere, the bottom point is their midpoint
   and the axis is zero. If either node is missing, the axis covers the upper half of the collision
   capsule's axis. The radius is always the definition's autoaim width. */
// @retail 0xdf6c0
void __stdcall biped_get_autoaim_capsule(point3f *bottom, vector3f *axis, long biped_object_index, real *radius)
{
	// This form stands to match the original's code.
	s_biped_definition *definition = BIPED_DEFINITION(((s_biped *)object_get(biped_object_index)));

	if (definition->biped.pelvis_node_index != NONE && definition->biped.head_node_index != NONE)
	{
		transform4x3f const *first_node = object_node_matrix(object_get(biped_object_index), definition->biped.pelvis_node_index);
		transform4x3f const *second_node = object_node_matrix(object_get(biped_object_index), definition->biped.head_node_index);

		if (TEST_FIELD_BIT((definition->biped.physics.flags >> _biped_sphere_bit) & 1))
		{
			point3f const *second_point = &second_node->position;
			point3f const *first_point = &first_node->position;

			bottom->x = (first_point->x + second_point->x) * 0.5f;
			bottom->y = (first_point->y + second_point->y) * 0.5f;
			bottom->z = (first_point->z + second_point->z) * 0.5f;
			*axis = *g_real_math_zero_vector3d;
		}
		else
		{
			*bottom = first_node->position;
			vector3d_from_points3d(&first_node->position, &second_node->position, axis);
		}
		*radius = definition->biped.autoaim_width;
	}
	else
	{
		real height;
		real capsule_radius;
		real half;

		biped_get_collision_capsule(biped_object_index, bottom, &height, &capsule_radius);
		half = height * 0.5f;
		bottom->z += half;
		axis->i = g_real_math_up3d->i * half;
		axis->j = g_real_math_up3d->j * half;
		axis->k = g_real_math_up3d->k * half;
		*radius = definition->biped.autoaim_width;
	}
}

/* collision_trace_object_list takes this view of s_collision_test_result. The other traces
   take the same bytes as the full result. The probe reads bsp_key as signed and the normal
   from plane.n. */
struct s_biped_ground_collision
{
	long type;
	real t;
	point3f point;
	s_location start_location;
	s_location end_location;
	short material_type;
	byte unknown26[2];
	vector3f normal;
	real plane_distance;
	long fog_plane_index;
	long geometry_instance_index;
	long struck_object_index;
	short region_index;
	short node_index;
	long bsp_key;
	long leaf_index;
	long surface_index;
	long plane_index;
	byte surface_flags;
	byte breakable_index;
	short bsp_material_index;
};
CHECK_SIZE(s_biped_ground_collision, sizeof(s_collision_test_result));
CHECK_OFFSET(s_biped_ground_collision, normal, offsetof(s_collision_test_result, plane.n));
CHECK_OFFSET(s_biped_ground_collision, bsp_key, offsetof(s_collision_test_result, bsp_key));
CHECK_OFFSET(s_biped_ground_collision, leaf_index, offsetof(s_collision_test_result, leaf_index));
CHECK_OFFSET(s_biped_ground_collision, bsp_material_index, offsetof(s_collision_test_result, bsp_material_index));

/* Probes for ground along the given direction and returns true on a hit. Starts just behind the
   supplied point or the biped's origin. Tries the preferred instance, then the preferred object,
   then the world. Only object hits give a valid BSP key. A miss leaves all outputs alone. */
// @retail 0xdf880
bool __stdcall biped_probe_ground(point3f const *point, vector3f const *direction, long preferred_instance_index,
	long biped_object_index, long preferred_object_index, real length, point3f *hit_point, vector3f *normal,
	long *surface_index, long *instance_index, long *support_index, long *bsp_key)
{
	s_biped_ground_collision collision;
	point3f start;
	vector3f vector;
	bool hit;

	if (point)
	{
		start = *point;
	}
	else
	{
		object_get_world_position(biped_object_index, &start);
	}
	start.x -= direction->i * k_ground_probe_backstep;
	start.y -= direction->j * k_ground_probe_backstep;
	start.z -= direction->k * k_ground_probe_backstep;
	vector.i = direction->i * length;
	vector.j = direction->j * length;
	vector.k = direction->k * length;
	collision.material_type = NONE;

	// A cached two-sided level surface limits the fallback to the level mesh.
	// It tests entry into solid space and crossings between leaves marked for two-sided surfaces.
	if (preferred_instance_index != NONE &&
		collision_trace_single_instance(k_collision_pathfinding_mask, (s_collision_test_result *)&collision,
			preferred_instance_index, &start, &vector))
	{
		hit = true;
	}
	else if (preferred_object_index != NONE && collision_trace_object_list(k_collision_pathfinding_mask, &collision,
		preferred_object_index, &start, &vector, NONE, NONE))
	{
		hit = true;
	}
	else if (biped_ground_is_uncacheable(biped_object_index))
	{
		hit = collision_trace_line((k_collision_level_flag | k_collision_entering_solid_flag), &start, &vector, NONE, NONE,
			(s_collision_test_result *)&collision);
	}
	else
	{
		hit = collision_trace_line(k_collision_pathfinding_mask, &start, &vector, NONE, NONE, (s_collision_test_result *)&collision);
	}

	// A missed ground probe leaves all requested outputs untouched.
	if (hit)
	{
		if (surface_index)
		{
			*surface_index = collision.surface_index;
		}
		if (support_index)
		{
			*support_index = collision.struck_object_index;
		}
		if (bsp_key)
		{
			*bsp_key = collision.bsp_key;
		}
		if (hit_point)
		{
			*hit_point = collision.point;
		}
		if (normal)
		{
			*normal = collision.normal;
		}
		if (instance_index)
		{
			*instance_index = collision.geometry_instance_index;
		}
	}
	return hit;
}

/* Looks for the surface supporting the biped, trying the previous instance or object first.
   Probes in the actor's chosen direction, against the facing during vertical animation, against the last
   contact normal or straight down. A miss leaves the point alone and sets all four indices to NONE. */
// @retail 0xdfba0
void __stdcall biped_find_support_surface(long biped_object_index, long preferred_object_index,
	long preferred_instance_index, point3f *point, long *surface_index,
	long *instance_index, long *support_index, long *bsp_key)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	point3f start = biped->last_ground_position;
	vector3f direction;

	if (biped->actor_index == NONE || !actor_get_support_probe_direction(biped->actor_index, &start, &direction))
	{
		if (biped->physics_mode == _biped_physics_vertical_animation)
		{
			direction.i = biped->forward.i * -1.0f;
			direction.j = biped->forward.j * -1.0f;
			direction.k = biped->forward.k * -1.0f;
		}
		else
		{
			if (TEST_FIELD_BIT((biped->biped_flags >> _biped_valid_contact_bit) & 1))
			{
				direction.i = biped->contact_normal.i * -1.0f;
				direction.j = biped->contact_normal.j * -1.0f;
				direction.k = biped->contact_normal.k * -1.0f;
				start = biped->ground_hit_position;
			}
			else
			{
				direction = *g_real_math_down3d;
			}
			start.x += g_real_math_up3d->i * k_support_probe_lift;
			start.y += g_real_math_up3d->j * k_support_probe_lift;
			start.z += g_real_math_up3d->k * k_support_probe_lift;
		}
	}
	if (!biped_probe_ground(&start, &direction, preferred_instance_index, biped_object_index, preferred_object_index,
		k_support_probe_length, point, NULL, surface_index, instance_index, support_index, bsp_key))
	{
		*surface_index = NONE;
		*support_index = NONE;
		*bsp_key = NONE;
		*instance_index = NONE;
	}
}

/* Writes the requested ground surface, pathfinding sector, point, object and collision model key.
   Missing or uncacheable surfaces trigger a probe at most once per tick unless the cache is cleared.
   Flight clears the indices and requires a point buffer. The final write replaces the world position
   with last_ground_position. */
// @retail 0xdfdb0
void biped_get_ground_location(long biped_object_index, long *surface, long *sector_index, point3f *point, long *ground_object_index,
	long *bsp_key)
{
	// A flyer never reuses a cached ground surface.
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->physics_mode == _biped_physics_flying)
	{
		biped->ground_surface_index = NONE;
		biped->ground_sector_index = NONE;
		biped->ground_instance_index = NONE;
		biped->ground_object_index = NONE;
		biped->ground_bsp_key = NONE;
		object_get_world_position(biped_object_index, point);
	}
	else
	{
		if (biped->ground_surface_index != NONE && !biped_ground_is_uncacheable(biped_object_index))
		{
			bool object_valid = true;
			if (biped->ground_object_index != NONE)
				object_valid = object_try_get(biped->ground_object_index, NONE) != NULL;
			if (!object_valid)
				biped_clear_ground_cache(biped_object_index);
		}
		else if (g_game_time_globals->game_time > biped->ground_probe_time)
		{
			// Wait until the next tick to probe again unless the cache is cleared.
			point3f ground = biped->last_ground_position;

			biped->ground_probe_time = g_game_time_globals->game_time;
			if (biped->ground_object_index != NONE && !object_try_get(biped->ground_object_index, NONE))
			{
				biped->ground_object_index = NONE;
			}
			biped_find_support_surface(biped_object_index, biped->ground_object_index, biped->ground_instance_index,
				&ground, &biped->ground_surface_index,
				&biped->ground_instance_index, &biped->ground_object_index, &biped->ground_bsp_key);
			biped->ground_sector_index = NONE;
			if (biped->ground_surface_index != NONE)
			{
				biped->last_ground_position = ground;
			}
		}

		// Map the contact to a pathfinding sector only when a surface is available.
		if (biped->ground_sector_index == NONE)
		{
			if (biped->ground_surface_index != NONE)
			{
				biped->ground_sector_index = pathfinding_find_contact_sector(biped->ground_instance_index,
					biped->ground_surface_index, biped->ground_object_index, biped->ground_bsp_key,
					&biped->last_ground_position);
			}
			else
			{
				biped->ground_sector_index = NONE;
			}
		}
	}

	if (point)
	{
		// The saved ground position also replaces the world position read during flight.
		*point = biped->last_ground_position;
	}
	if (surface)
	{
		*surface = biped->ground_surface_index;
	}
	if (ground_object_index)
	{
		*ground_object_index = biped->ground_object_index;
	}
	if (bsp_key)
	{
		*bsp_key = biped->ground_bsp_key;
	}
	if (sector_index)
	{
		*sector_index = biped->ground_sector_index;
	}
}

/* Sets the exiting biped upright and airborne and seeks a clear spot near it, then near
   the vehicle. Both searches may go downward. For a player leaving a root vehicle, only
   the first pass requires a clear ray from its center of mass. With physics off, the biped
   goes straight to the vehicle's bounds center. */
// @retail 0xe0070
void biped_place_after_vehicle_exit(long biped_object_index, long vehicle_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	// The search follows parts added by the model variant. An ordinary attachment ends it.
	long controlling_parent_index = object_get_controlling_parent(vehicle_index);
	long attempt;
	bool success = false;

	if (controlling_parent_index != NONE &&
		((1 << BIPED_HEADER_AT(controlling_parent_index).type) & k_object_vehicle_flag))
	{
		vehicle_index = controlling_parent_index;
	}
	biped->forward.k = 0.0f;
	if (vector3f_normalize_get_length(&biped->forward) == 0.0f)
	{
		biped->forward = *g_real_math_forward3d;
	}
	biped->up = *g_real_math_up3d;
	biped_mark_airborne(biped_object_index);
	for (attempt = vehicle_index == NONE; !success && attempt < k_exit_placement_attempts; attempt++)
	{
		long path_source_index = attempt == 0 ? vehicle_index : NONE;
		point3f center;
		real height;
		real radius;

		biped_get_collision_capsule(biped_object_index, &center, &height, &radius);
		success = object_move_to_clear_spot(biped_object_index, path_source_index, NULL, NULL, 0,
			radius * 2.0f, k_exit_allow_downward);
		if (!success)
		{
			s_object_common_datum *vehicle = BIPED_HEADER_AT(vehicle_index).object;
			point3f point = vehicle->bounds_center;
			real vehicle_radius = vehicle->bounds_radius;

			success = object_move_to_clear_spot(biped_object_index, path_source_index, &point, NULL, 0,
				vehicle_radius, k_exit_allow_downward);
		}
	}
}

/* Ends the forced crouch after a fast lunge. Tries to stand at the full height offset,
   then steps back toward zero, excluding zero. On success lunge_height_steps holds the
   signed count of positions tried. On failure ordinary crouching takes over. */
// @retail 0xe0c70
void biped_restore_height_after_lunge(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);

	s_physlib_component *component;
	long rigid_body = NONE;
	long signed_test_count;

	if (BIPED_GET(biped_object_index)->lunge_height_steps && biped->physlib_component_index != NONE)
	{
		component = physlib_component_get(biped->physlib_component_index);
		rigid_body = physlib_component_main_rigid_body_index_get(component);
	}
	// The first capsule is the standing shape, as in biped_build_movement_input.
	if (rigid_body != NONE &&
		component->physlib_component_adjust_body_height(rigid_body, _collision_layer_biped,
			(long)definition->biped.physics.pill_shapes.address + (long)offsetof(s_physics_capsule_element, capsule),
			biped_tick_length() * k_lunge_height_speed, biped->lunge_height_steps, &signed_test_count))
	{
		biped->lunge_height_steps = signed_test_count;
		word_flags_set(&biped->biped_flags, _biped_lunge_crouch_bit, false);
		word_flags_set(&biped->biped_flags, _biped_lunge_height_started_bit, false);
		physlib_object_rebuild_component(biped_object_index, 0);
	}
	else
	{
		bit_vector_set(&biped->unit_flags, _unit_crouching_bit, true);
	}
	word_flags_set(&biped->biped_flags, _biped_lunge_crouch_bit, false);
	word_flags_set(&biped->biped_flags, _biped_lunge_height_started_bit, false);
}

/* Writes the signed height offset during or after a forced lunge crouch and returns true
   if any steps remain. Otherwise it returns false and leaves the output alone.
   Kept out of line to match the original's code. */
__declspec(noinline) bool __stdcall biped_get_lunge_height_offset(long biped_object_index, real *height_offset);

/* Writes the signed height offset from the physics body to the biped in world units and returns true
   if any steps remain. With no steps, it returns false and leaves the output alone.
   After a forced crouch ends, the offset shrinks by one step per movement tick. */
// @retail 0xe0d70
bool __stdcall biped_get_lunge_height_offset(long biped_object_index, real *height_offset)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	bool result = false;

	if (biped->lunge_height_steps)
	{
		*height_offset = (real)(char)biped->lunge_height_steps * (g_game_time_globals->seconds_per_tick * k_lunge_height_speed);
		result = true;
	}
	return result;
}

/* Scales angle limits and friction for ragdoll joints and limited hinges.
   The biped's index sets the initial scale between two and three. It falls to one
   over 1.25 seconds and stays at one without a start time. */
// @retail 0xe0e00
void biped_ragdoll_scale_joints(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->physics_mode == _biped_physics_fallen && biped->physlib_component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(biped->physlib_component_index);

		if (TEST_FIELD_BIT((component->flags >> _component_uses_physics_model_bit) & 1))
		{
			real scales[k_ragdoll_joint_scale_count];
			real scale;
			long i;

			// These are the amounts added to the normal scale of one before the joints settle.
			scales[0] = 2.0f;
			scales[1] = 1.0f;
			scales[2] = 1.333f;
			scales[3] = 1.666f;
			scale = (1.0f - biped_ragdoll_get_settle_fraction(&biped->fallen)) *
				scales[biped_object_index & ((long)NUMBEROF(scales) - 1)] + 1.0f;
			// The joint loop reads the constraint count by byte offset to match the original's code.
			for (i = 0; i < *(long *)((byte *)component + (long)offsetof(s_physlib_component, constraints.size)); i++)
			{
				physlib_component_scale_joint_limits(component, i, scale);
			}
		}
	}
}

/* Returns the vertical offset of the ragdoll's nodes from its bodies.
   It starts at -0.125 units and reaches zero after 0.15 seconds. It is zero without an active ragdoll. */
// @retail 0xe1670
real biped_ragdoll_get_node_offset(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	real result = 0.0f;

	if (biped->ragdoll_mode == _ragdoll_active && biped->physics_mode == _biped_physics_fallen)
	{
		result = biped_ragdoll_node_offset_weight(&biped->fallen) * -k_ragdoll_root_lift;
	}
	return result;
}

bool __stdcall biped_ragdoll_place_bodies(long biped_object_index, point3f const *point, real radius);

/* Tries to move the bodies of an active ragdoll out of solid geometry.
   Starts with the body for node zero and follows the joints outward.
   A child moves when its parent moves, even if the child is already clear. */
// @retail 0xe1a80
void biped_ragdoll_refresh_placement(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->ragdoll_mode == _ragdoll_active && biped->physlib_component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(biped->physlib_component_index);
		long rigid_body = physlib_component_main_rigid_body_index_get(component);

		if ((TEST_FIELD_BIT((component->flags >> _component_uses_physics_model_bit) & 1)) && rigid_body != NONE)
		{
			real radius = component->physlib_component_body_radius_get(rigid_body);
			point3f const *position = &physlib_component_rigid_body_get(rigid_body, component)->m_motion->m_center_of_mass;
			point3f point;
			real_point3d_set(&point, position->x, position->y, position->z);

			biped_ragdoll_place_bodies(biped_object_index, &point, radius);
		}
	}
}

bool __stdcall biped_ragdoll_place_body(long biped_object_index, point3f const *point, real radius, long rigid_body_index,
	long constraint_index, long parent_body_index, bool parent_moved);
bool __stdcall biped_ragdoll_place_linked_bodies(long biped_object_index, point3f const *point, real radius,
	bool *unused_list, dword *visited, long rigid_body_index, bool parent_moved);

/* Places the ragdoll around the sphere center and returns true if the search can run from the root.
   The search works outward and uses one visited bit per body. With 1 to 32 bodies and a valid root
   it returns true even if nothing moves. */
// @retail 0xe1b60
bool __stdcall biped_ragdoll_place_bodies(long biped_object_index, point3f const *point, real radius)
{
	s_node_component_bodies list;
	long count;
	dword visited[1];

	physlib_component_map_node_bodies(biped_object_index, &list);
	count = physlib_component_get(BIPED_GET(biped_object_index)->physlib_component_index)->rigid_bodies.size;
	memset(visited, 0, sizeof(visited));
	bool result = false;
	if (PIN(count, 1, k_max_ragdoll_bodies) == count && list.node_count > 0)
	{
		long root = list.bodies[0];

		if (PIN(root, 0, count - 1) == root)
		{
			bool root_moved = biped_ragdoll_place_body(biped_object_index, point, radius, root, NONE, NONE,
				/* parent_moved */ false);
			visited[root >> k_bit_vector_dword_shift] |= 1 << (root & k_bit_vector_dword_mask);
			/* The list's address goes to a parameter that biped_ragdoll_place_linked_bodies only hands on. */
			result = biped_ragdoll_place_linked_bodies(biped_object_index, point, radius, (bool *)&list, visited, root,
				root_moved);
		}
	}
	return result;
}

/* Sets or clears k_object_keeps_node_orientations if the object stores orientations.
   Before clearing a set flag, requests a rebuild from the node matrices. */
static inline void biped_orientation_flag_set(long biped_object_index, bool preserve)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped_object_index != NONE && biped->orientations_offset != NONE)
	{
		if (preserve)
		{
			biped->object_flags |= k_object_keeps_node_orientations;
		}
		else
		{
			if (TEST_FIELD_BIT((biped->object_flags >> _object_keeps_node_orientations_bit) & 1))
			{
				object_orientations_from_matrices(biped_object_index, 0);
			}
			biped->object_flags &= ~k_object_keeps_node_orientations;
		}
	}
}

/* Rebuilds the ragdoll around the collision sphere and returns true if placement can run from
   the root body, even if no body moves. After saving the sphere center, it raises the biped and
   its nodes 0.125 units if _biped_ragdoll_delayed_bit is set. It ignores unused_delayed. */
// @retail 0xe16b0
bool __stdcall biped_activate_ragdoll(long biped_object_index, bool unused_delayed)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);

	// The dead sphere supplies a center and radius for placing the ragdoll.
	// Indexing the array directly changes the generated code, so the stride stays in bytes.
	s_physics_transformed_sphere *sphere = (s_physics_transformed_sphere *)((byte *)definition->biped.physics.dead_sphere_shapes.address +
		biped->fallen.sphere_shape_index * (long)sizeof(s_physics_transformed_sphere));
	s_physlib_component *component = physlib_component_get(biped->physlib_component_index);
	real radius = sphere->sphere.radius;
	bool was_physics_active = (biped->rigid_body_flags >> _unit_physics_active_bit) & 1;
	bool result = false;
	point3f point;

	if (was_physics_active)
	{
		object_physics_remove_from_world(biped_object_index);
	}
	object_get_world_position(biped_object_index, &point);
	// Only x, y and z of the four-component translation move the center.
	point.x += ((point3f *)&sphere->placement.transform[k_physlib_transform_translation_column])->x;
	point.y += ((point3f *)&sphere->placement.transform[k_physlib_transform_translation_column])->y;
	point.z += ((point3f *)&sphere->placement.transform[k_physlib_transform_translation_column])->z;
	if (TEST_FIELD_BIT((biped->biped_flags >> _biped_ragdoll_delayed_bit) & 1))
	{
		// Raise a delayed ragdoll and its pose together, keeping the original sphere center.
		s_biped *object = BIPED_GET(biped_object_index);
		dword node_count = object->node_matrices_size / sizeof(transform4x3f);
		transform4x3f *nodes = (transform4x3f *)((byte *)object + object->node_matrices_offset);

		biped->position.z += k_ragdoll_root_lift;
		for (; (long)node_count > 0; node_count--, nodes++)
		{
			nodes->position.z += k_ragdoll_root_lift;
		}
	}
	physlib_object_rebuild_component(biped_object_index, 0);
	if (TEST_FIELD_BIT((component->flags >> _component_uses_physics_model_bit) & 1))
	{
		result = biped_ragdoll_place_bodies(biped_object_index, &point, radius);
	}
	if (was_physics_active)
	{
		s_biped *current = BIPED_GET(biped_object_index);

		if (current->physlib_component_index != NONE)
		{
			physlib_component_add_to_world(physlib_component_get(current->physlib_component_index));
		}

		// Restore the physics active flag even without a component.
		current->rigid_body_flags |= (long)k_physlib_active;
	}

	// Start the fallen physics timer and keep the stored pose only if placement ran.
	if (result)
	{
		if (biped->physics_mode == _biped_physics_fallen)
		{
			biped->fallen.start_time = g_game_time_globals->game_time;
			biped_ragdoll_scale_joints(biped_object_index);
		}
		if (biped_object_index != NONE)
		{
			s_biped *object = BIPED_GET(biped_object_index);

			if (object->orientations_offset != NONE)
			{
				object->object_flags |= k_object_keeps_node_orientations;
			}
		}
	}
	return result;
}

/* Ends the ragdoll and rebuilds physics. A stored pose requests a 0.267-second blend
   into the airborne death animation unless a longer blend remains.
   The original clears ragdoll_mode before testing it with place, so the code to find
   a clear spot and turn the biped along its slide never runs. */
// @retail 0xe18d0
void __stdcall biped_exit_ragdoll(long biped_object_index, bool place)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	byte *ragdoll_state = &biped->ragdoll_mode;
	bool was_active_ragdoll = *ragdoll_state == _ragdoll_active;
	bool preserve_pose = (biped->object_flags >> _object_keeps_node_orientations_bit) & 1;

	if (preserve_pose)
	{
		real blend = k_ragdoll_blend_seconds;

		biped_orientation_flag_set(biped_object_index, false);
		object_blend_node_orientations(biped_object_index, blend);
		unit_animation_base_change(biped_object_index, _string_id_current, _string_id_current, _string_id_current,
			_animation_death_airborne, 0.0f, false, k_death_animation_flags);
	}
	*ragdoll_state = _ragdoll_inactive;
	biped->biped_flags &= k_biped_clear_ragdoll_flags;
	object_set_physics_at_rest(biped_object_index, false);
	physlib_object_rebuild_component(biped_object_index, 0);
	if (place && *ragdoll_state)
	{
		point3f center;
		real height;
		real radius;
		vector3f velocity;

		biped_get_collision_capsule(biped_object_index, &center, &height, &radius);
		object_move_to_clear_spot(biped_object_index, NONE, NULL, NULL, 0, radius * 2.0f, /* allow_downward */ false);
		object_root_read_velocities(biped_object_index, &velocity, NULL);
		if (velocity.j * velocity.j + velocity.i * velocity.i + velocity.k * velocity.k > k_ragdoll_exit_speed_squared)
		{
			vector3f facing;

			facing = velocity;
			facing.k = 0.0f;
			if (vector3f_normalize_get_length(&facing) != 0.0f)
			{
				object_set_position_and_axes(biped_object_index, NULL, &facing, g_real_math_up3d, NULL, false);
			}
		}
	}
	if (was_active_ragdoll)
	{
		g_current_game->active_ragdoll_count--;
	}
}

/* Two switches. With g_biped_ragdoll_freeze_disabled a ragdoll starts with its physics marked as at rest and
   is never put to rest in its pose; with g_biped_ragdoll_disabled no ragdoll starts. */
byte g_biped_ragdoll_freeze_disabled;
byte g_biped_ragdoll_disabled;

// Returns the body's center of mass in world space.
PRIVATE inline point3f *biped_rigid_body_position(s_physlib_component *component, long rigid_body_index)
{
	return &component->rigid_bodies.data[rigid_body_index].rigid_body->m_motion->m_center_of_mass;
}

/* Updates the ragdoll and returns true to keep the biped awake. Before activation, the biped needs
   static ground without surface velocity, a physics model and a clear blocked flag.
   If airborne and not at rest, it also needs a qualifying contact history. It then
   returns true even if animation or the ragdoll limit delays activation. Active ragdolls check for
   bodies inside solids every 0.3 seconds and return true even as they freeze.
   Frozen ones return false even as they wake. */
// @retail 0xe0ef0
bool __stdcall biped_update_ragdoll(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	bool result = false;

	switch (biped->signed_ragdoll_mode)
	{
	case _ragdoll_inactive:
	{
		s_biped_ragdoll_state *ragdoll = &biped->fallen;
		s_model_tag_view *model;

		// Wait for stable contact or a ragdoll start approved by the contact history.
		if (!(ragdoll->is_on_static_ground && !ragdoll->has_surface_velocity && (!biped_is_airborne(biped_object_index) ||
			(biped->motion_state_flags & k_motion_at_rest))) &&
			!biped_ragdoll_can_start(ragdoll))
		{
			break;
		}
		model = (s_model_tag_view *)g_tag_instances[BIPED_DEFINITION(biped)->object.model.tag_index & k_tag_index_mask].bytes;
		if (model->physics_model_index == NONE || field_bit_test(biped->biped_flags, _biped_ragdoll_blocked_bit))
		{
			break;
		}
		result = true;
		if (!g_biped_ragdoll_disabled)
		{
			// Check the ragdoll budget and animation events before changing the body.
			if (!field_bit_test(BIPED_DEFINITION(biped)->biped.flags, _biped_definition_disable_ragdoll_bit))
			{
				bool ragdoll_priority = field_bit_test(biped->unit_flags, _unit_hit_lethal_region_bit) &&
					!field_bit_test(biped->biped_flags, _biped_ragdoll_delayed_bit);

				if (game_can_start_ragdoll(!ragdoll_priority))
				{
					long primary = unit_animation_get_event_phase(biped_object_index, true);
					long secondary = unit_animation_get_event_phase(biped_object_index, false);

					if (field_bit_test(biped->unit_flags, _unit_hit_lethal_region_bit) ||
						(primary != _before_animation_event && secondary != _before_animation_event))
					{
						biped->ragdoll_mode = _ragdoll_active;
						object_set_physics_at_rest(biped_object_index, false);
						if (g_biped_ragdoll_freeze_disabled)
						{
							biped->rigid_body_flags |= (long)k_object_physics_at_rest;
						}
						if (biped_activate_ragdoll(biped_object_index, field_bit_test(biped->biped_flags,
							_biped_ragdoll_delayed_bit)))
						{
							g_current_game->active_ragdoll_count++;
							if (biped->physlib_component_index != NONE)
							{
								s_physlib_component *component = physlib_component_get(biped->physlib_component_index);
								vector3f direction;
								long hit_node_index;
								long hit_body;
								bool pushed = false;

								// A recent hit can give each movable body equal lift and a push perpendicular to the
								// line from the center of mass to the hit body.
								if (field_bit_test(component->flags, _component_uses_physics_model_bit) &&
									biped_ragdoll_has_recent_hit(ragdoll, &direction, &hit_node_index) &&
									(hit_body = physlib_component_find_node_body(biped_object_index, hit_node_index)) != NONE)
								{
									s_biped_definition *definition = BIPED_DEFINITION(biped);
									real strength = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
										k_ragdoll_min_hit_push, k_ragdoll_max_hit_push);
									real lift = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
										k_ragdoll_min_lift, k_ragdoll_max_lift);
									point3f center = *g_real_math_origin3d;
									point3f const *hit_position = biped_rigid_body_position(component, hit_body);
									point3f hit;
									vector3f hit_axis;
									real total = 0.0f;
									long i;

									real_point3d_set(&hit, hit_position->x, hit_position->y, hit_position->z);
									// Weight each position by the integer part of the body mass, at least one.
									for (i = 0; i < component->rigid_bodies.size; i++)
									{
										long mass = (long)physlib_component_rigid_body_mass_get(i, component);
										point3f const *position = biped_rigid_body_position(component, i);
										vector3f weighted;

										vector3f_scale((vector3f const *)position, mass, &weighted);
										vector3f_add(&weighted, (vector3f const *)&center, (vector3f *)&center);
										total += mass;
									}

									real scale = 1.0f / total;

									center.x *= scale;
									center.y *= scale;
									center.z *= scale;
									vector3d_from_points3d(&center, &hit, &hit_axis);
									if (vector3f_normalize_get_length(&hit_axis) > k_ragdoll_min_hit_distance)
									{
										vector3f projected;

										vector3f_scale(&hit_axis, dot3f(&direction, &hit_axis), &projected);
										vector3d_from_points3d(&projected.xyz, &direction.xyz, &direction);
										if (vector3f_normalize_get_length(&direction) != 0.0f)
										{
											vector3f_scale_in_place(&direction,
												MIN(definition->biped.headshot_acceleration_scale,
												k_ragdoll_hit_scale_limit) * strength);

											// The farthest projection on the hit side sets the scale for every body.
											real farthest_projection = 0.0f;

											for (i = 0; i < component->rigid_bodies.size; i++)
											{
												point3f const *position = biped_rigid_body_position(component, i);
												vector3f offset;

												vector3d_from_points3d(&center, position, &offset);

												real signed_projection = dot3f(&offset, &hit_axis);

												if (!(farthest_projection > signed_projection))
												{
													farthest_projection = signed_projection;
												}
											}

											// Scale the push by signed distance along the axis from the center to the
											// hit body.
											for (i = 0; i < component->rigid_bodies.size; i++)
											{
												point3f const *position = biped_rigid_body_position(component, i);
												vector3f offset;
												vector3f velocity_change;

												vector3d_from_points3d(&center, position, &offset);

												real signed_projection = dot3f(&offset, &hit_axis);
												real inverse_farthest_projection = 1.0f / farthest_projection;
												// The sideways push reverses across the center.
												real side_scale =
													(0.0f > signed_projection ? k_ragdoll_opposite_side_scale : 1.0f) *
													inverse_farthest_projection * signed_projection;

												if (i == hit_body)
												{
													side_scale *= k_ragdoll_hit_body_multiplier;
												}
												vector3f_scale(&direction, side_scale, &velocity_change);
												velocity_change.k += lift;
												component->rigid_body_linear_velocity_change(i, &velocity_change);
											}
											pushed = true;
										}
									}
								}
								// Without a usable hit, try to push the main body down.
								if (!pushed && component->rigid_bodies.size > 0)
								{
									vector3f velocity_change;

									vector3f_scale(g_real_math_down3d, k_ragdoll_push_down, &velocity_change);
									component->rigid_body_linear_velocity_change(
										physlib_component_main_body_index(component), &velocity_change);
								}
							}
							word_flags_set(&biped->biped_flags, _biped_ragdoll_failed_bit, false);
						}
						else
						{
							biped->ragdoll_mode = _ragdoll_inactive;
							word_flags_set(&biped->biped_flags, _biped_ragdoll_failed_bit, true);
						}
					}
				}
				else
				{
					word_flags_set(&biped->biped_flags, _biped_ragdoll_delayed_bit, true);
				}
			}
		}
		else
		{
			word_flags_set(&biped->biped_flags, _biped_ragdoll_failed_bit, true);
		}
		break;
	}
	case _ragdoll_active:

		// Freeze the resting pose or refresh the joints if the ragdoll stays active.
		if (!g_biped_ragdoll_freeze_disabled && (biped->motion_state_flags & k_motion_at_rest))
		{
			biped_orientation_flag_set(biped_object_index, true);
			biped->ragdoll_mode = _ragdoll_frozen;
			object_change_velocities_and_wake(biped_object_index, g_real_math_zero_vector3d, g_real_math_zero_vector3d);
			physlib_object_rebuild_component(biped_object_index, 0);
			g_current_game->active_ragdoll_count--;
		}
		else
		{
			// Stagger the placement checks by object slot.
			if ((g_game_time_globals->game_time + (biped_object_index & k_object_pool_index_mask)) %
				real_to_long(g_game_time_globals->ticks_per_second * k_ragdoll_reposition_seconds) == 0)
			{
				biped_ragdoll_refresh_placement(biped_object_index);
			}
			biped_ragdoll_scale_joints(biped_object_index);
		}
		result = true;
		break;
	default:
		if (!(biped->motion_state_flags & k_motion_at_rest))
		{
			biped_exit_ragdoll(biped_object_index, true);
		}
		break;
	}
	return result;
}

bool biped_melee_target_is_reachable(vector3f const *measurement, bool melee_weapon);

/* Rotates the direction about the axis using the supplied sine and cosine.
   The axis must have unit length and the direction must be perpendicular to it. */
PRIVATE inline void biped_rotate(vector3f *direction, vector3f const *axis, real sine, real cosine)
{
	vector3f cross;

	cross3f(axis, direction, &cross);
	direction->i = direction->i * cosine + cross.i * sine;
	direction->j = direction->j * cosine + cross.j * sine;
	direction->k = direction->k * cosine + cross.k * sine;
}

/* Turns the biped toward its facing goal or, in a lunge, turns its aim toward the target.
   Returns true to keep the biped awake. That is so in every mode except fallen physics, even without a turn.
   A fallen biped does not turn. A flyer steers after it recovers. Vertical animation and the
   animation mode _unit_mode_ignores_facing skip the ordinary turn toward the facing goal.
   Step and airborne animations use moving turn speed. The definition can select it for all
   animations. Otherwise idle and turn animations can request a turn in place by changing
   the requested set. Tight turns use a separate threshold.
   A lunge steers aim toward a target within reach of both the initial and current aim.
   Yaw and, for fast lunges, pitch change by at most 1.5 turns per second each.
   The new aim sets the aiming and facing goals and the look direction and goal.
   During the lunge the body's forward axis stays put. */
// @retail 0xe01d0
bool __stdcall biped_update_facing(long biped_object_index, long *animation_request)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	short state_offset = biped->animation_state_offset;
	s_animation_state *state = (s_animation_state *)((byte *)biped + state_offset);
	s_biped_struct_definition *biped_data = &definition->biped;
	bool result = false;
	real sine;
	real cosine;

	if (biped->physics_mode != _biped_physics_fallen)
	{
		result = true;
		if (biped->physics_mode != _biped_physics_lunge)
		{
			// Let a recovering flyer right itself before steering resumes.
			if (biped->physics_mode == _biped_physics_flying)
			{
				if (biped->flight_recovery_ticks <= 0)
				{
					real flight_turn_cosine = (biped->control_flags & k_control_tight_turn) ? k_tight_turn_cosine :
						biped_data->cosine_stationary_turning_threshold;

					character_physics_steer_flight(biped_object_index, &biped_data->physics.flying_physics, &biped->facing_goal,
						&biped->control, flight_turn_cosine, &biped->bank_angle);
				}
				else
				{
					biped->bank_angle = 0.0f;
				}
			}
			else if (biped->physics_mode != _biped_physics_vertical_animation)
			{
				long mode_name = state->current_mode;
				bool skip_idle_turn = false;

				if (mode_name != _unit_mode_ignores_facing)
				{
					if (mode_name == _unit_mode_skip_idle_turn)
					{
						skip_idle_turn = true;
					}

					bool aligned = field_bit_test(biped_data->physics.flags, _biped_align_to_surface_bit);
					vector3f direction;
					real side;
					real facing;

					// Turn about the biped's up axis if surface-aligned, otherwise about world up.
					if (aligned)
					{
						vector3f const *goal = &biped->facing_goal;
						vector3f across;

						cross3f(&biped->up, goal, &across);
						cross3f(&across, &biped->up, &direction);
						if (vector3f_normalize_get_length(&direction) == 0.0f)
						{
							direction = biped->forward;
						}
						side = triple_product3f(&direction, &biped->forward, &biped->up);
						facing = dot3f(&biped->forward, &direction);
					}
					else
					{
						direction = biped->facing_goal;
						direction.k = 0.0f;
						if (normalize2d(&direction.xy) == 0.0f)
						{
							direction = biped->forward;
						}
						// The planar products take the first two components as a vector.
						side = cross_product2d((vector2f *)&direction, (vector2f *)&biped->forward);
						facing = dot_product2d((vector2f *)&biped->forward, (vector2f *)&direction);
					}

					bool right = side > 0.0f;

					if (facing < -k_reverse_turn_cosine)
					{
						if (state->current_set == _animation_turn_right)
						{
							right = true;
						}
						else if (state->current_set == _animation_turn_left)
						{
							right = false;
						}
					}

					// An idle or turning biped can request a turn in place instead of rotating immediately.
					if (biped->animation_movement_class != _movement_step_or_airborne &&
						!(biped_data->flags & k_biped_use_moving_turn_speed))
					{
						if (biped->animation_movement_class == _movement_idle_or_turn && !skip_idle_turn &&
							!TEST_FIELD_BIT((biped->unit_flags >> _unit_suppress_idle_turn_bit) & 1))
						{
							real threshold = k_tight_turn_cosine;

							if (!((biped->control_flags >> _control_tight_turn_bit) & 1))
							{
								threshold = definition->biped.cosine_stationary_turning_threshold + k_real_epsilon;
							}
							if (facing <= threshold && !field_bit_test(definition->unit.flags,
								_unit_definition_block_impulses_and_idle_turns_bit))
							{
								animation_request[k_animation_request_set_word] =
									right ? _animation_turn_right : _animation_turn_left;
							}
						}
					}
					else
					{
						real angle = biped_tick_length() * biped_data->moving_turning_speed;
						vector3f turned = biped->forward;
						real overshoot;

						cosine = (real)cos(angle);
						sine = (real)sin(angle);
						if (right)
						{
							sine = -sine;
						}
						if (aligned)
						{
							vector3f const *up = &biped->up;

							rotate_direction(&turned, &biped->up, sine, cosine);
							overshoot = triple_product3f(&direction, &turned, up);
						}
						else
						{
							rotate2d(&turned.xy, sine, cosine);
							overshoot = cross_product2d((vector2f *)&direction, (vector2f *)&turned);
						}

						// Stop on the goal if the turn would pass it.
						if (right ? overshoot < 0.0f : overshoot > 0.0f)
						{
							if (aligned)
							{
								vector3f across;

								cross3f(&biped->up, &direction, &across);
								if (vector3f_normalize_get_length(&across) > 0.0f)
								{
									cross3f(&across, &biped->up, &turned);
								}
							}
							else
							{
								vector3f_assign(&turned, direction.i, direction.j, 0.0f);
								biped->up = *g_real_math_up3d;
							}
							vector3f_normalize_get_length(&turned);
						}

						// A sharp turn or steep tilt can trigger a correction to the stored player pose.
						if (biped->player_index != NONE && object_stores_pose(biped_object_index) &&
							dot_product2d((vector2f *)&biped->forward, (vector2f *)&turned) < k_pose_turn_cosine)
						{
							transform4x3f rotation;
							rigid_transform_scaled orientation;

							matrix4x3_rotation_between_vectors(&rotation, &turned, &biped->forward);
							orientation_from_matrix4x3(&rotation, &orientation);

							// Both pose records store rotation, position and scale in the same order.
							real_quaternion_transform *current =
								(real_quaternion_transform *)((byte *)biped + biped->orientations_offset);
							real_quaternion_transform *previous =
								(real_quaternion_transform *)((byte *)biped + biped->previous_orientations_offset);

							if ((long)((dword)biped->previous_orientations_size / sizeof(rigid_transform_scaled)) > 0)
							{
								quaternion_transform_multiply((real_quaternion_transform *)&orientation, current, current);
								quaternion_transform_multiply((real_quaternion_transform *)&orientation, previous, previous);
							}
						}
						biped->forward = turned;
					}
				}
			}
		}
	}

	// Limit the aim correction during a lunge. Only fast lunges can also change pitch.
	if (biped->melee_target_index != NONE && biped->physics_mode == _biped_physics_lunge)
	{
		real limit = biped_tick_length() * k_lunge_turn_radians_per_second;
		vector3f initial_aim_measurement;

		biped_measure_melee_target(biped_object_index, biped->melee_target_index, &biped->lunge_initial_aim,
			&initial_aim_measurement.xyz);
		if (biped_melee_target_is_reachable(&initial_aim_measurement, weapon_is_melee_weapon(
			unit_action_pool_hand_weapon_get(g_object_headers, biped_object_index, _unit_hand_primary))))
		{
			vector3f current_aim_measurement;

			biped_measure_melee_target(biped_object_index, biped->melee_target_index, &biped->aiming_direction,
				&current_aim_measurement.xyz);
			if (biped_melee_target_is_reachable(&current_aim_measurement, weapon_is_melee_weapon(
				unit_inventory_weapon_index(biped_object_index, BIPED_GET(biped_object_index)->primary_weapon_slot))))
			{
				real yaw = PIN(current_aim_measurement.i, -limit, limit);
				vector3f axis;

				vector3f_get_up_for_forward(&biped->aiming_direction, &axis);
				sine = (real)sin(yaw);

				real yaw_cosine = (real)cos(yaw);

				biped_rotate(&biped->aiming_direction, &axis, sine, yaw_cosine);
				if (biped->is_fast_lunge)
				{
					real pitch = PIN(current_aim_measurement.j, -limit, limit);
					vector3f *heading = &biped->aiming_direction;

					sine = (real)sin(pitch);
					cosine = (real)cos(pitch);
					heading->i = heading->i * cosine + axis.i * sine;
					heading->j = heading->j * cosine + axis.j * sine;
					heading->k = heading->k * cosine + axis.k * sine;
				}
				biped->aiming_goal = biped->aiming_direction;
				biped->looking_direction = biped->aiming_direction;
				biped->looking_goal = biped->aiming_direction;
				biped->facing_goal = biped->aiming_direction;
				word_flags_set(&biped->biped_flags, _biped_turned_in_lunge_bit, true);
			}
		}
		result = true;
	}
	return result;
}

/* Transforms a point from the rigid body's local coordinates to world coordinates. */
PRIVATE inline void biped_matrix_transform(transform4x3f const *matrix, point3f const *point, point3f *result)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;

	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	result->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	result->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	result->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

/* Places one ragdoll body if its parent moved or its center of mass lies inside solid geometry. Returns true if it
   writes the transform. The root goes below point by the sphere radius less clearance. A child follows its joint and
   can turn toward point to escape solid geometry. physlib_constraint_pivots_get uses the first body's pivot for both
   ends of ragdoll, hinge and ball-and-socket joints. This can misplace the child when the pivots differ.
   Other joints use the origin. */
// @retail 0xe1c40
bool __stdcall biped_ragdoll_place_body(long biped_object_index, point3f const *point, real radius, long rigid_body_index,
	long constraint_index, long parent_body_index, bool parent_moved)
{
	s_physlib_component *component = physlib_component_get(BIPED_GET(biped_object_index)->physlib_component_index);
	point3f const *position = biped_rigid_body_position(component, rigid_body_index);
	point3f center_of_mass;
	transform4x3f matrix;
	bool result = false;

	real_point3d_set(&center_of_mass, position->x, position->y, position->z);
	physlib_component_rigid_body_matrix_get(rigid_body_index, component, &matrix);
	// The solid test reads only the origin at the start of a ray.
	if (parent_moved || collision_point_is_inside_solid((k_collision_geometry_and_objects_mask | k_collision_scenery_flag),
		(s_vehicle_ray const *)&center_of_mass, biped_object_index, NONE))
	{
		// Test the path to the parent pivot before aligning the child pivot.
		if (parent_body_index != NONE)
		{
			transform4x3f parent;
			point3f pivot_a;
			point3f pivot_b;
			point3f const *parent_pivot;
			point3f const *child_pivot;
			point3f world_pivot;
			point3f child_world;
			vector3f offset;
			point3f target;
			point3f placed;
			vector3f delta;
			long body_a;
			long body_b;
			real distance;
			s_collision_test_result collision;

			collision.material_type = NONE;
			physlib_component_rigid_body_matrix_get(parent_body_index, component, &parent);
			physlib_constraint_pivots_get(&component->constraints.data[constraint_index], &pivot_a, &pivot_b);
			physlib_component_constraint_body_indices_get(component, constraint_index, &body_a, &body_b);
			parent_pivot = body_a == parent_body_index ? &pivot_a : &pivot_b;
			child_pivot = body_a == parent_body_index ? &pivot_b : &pivot_a;
			biped_matrix_transform(&parent, parent_pivot, &world_pivot);
			biped_matrix_transform(&matrix, child_pivot, &child_world);
			vector3d_from_points3d(point, &world_pivot, &offset);
			distance = magnitude3d(&offset);
			real limit = radius - k_ragdoll_clearance;
			bool within = limit > distance;

			target = world_pivot;
			// Only trace to pivots at or beyond the inner radius. A clear trace leaves the pivot in place.
			if (!within)
			{
				if (collision_trace_line((k_collision_geometry_and_objects_mask | k_collision_scenery_flag), point, &offset,
					biped_object_index, NONE, &collision))
				{
					real t = collision.t;

					if (limit > t * distance)
					{
						target.x = offset.i * t + point->x;
						target.y = offset.j * t + point->y;
						target.z = offset.k * t + point->z;
					}
					else
					{
						target.x = offset.i * (t - k_ragdoll_clearance / distance) + point->x;
						t -= k_ragdoll_clearance / distance;
						target.y = offset.j * t + point->y;
						target.z = offset.k * t + point->z;
					}
				}
			}

			// Move the body with the pivot. If still embedded, try turning it toward the center.
			placed.x = (target.x - child_world.x) + center_of_mass.x;
			placed.y = (target.y - child_world.y) + center_of_mass.y;
			placed.z = (target.z - child_world.z) + center_of_mass.z;
			delta.i = placed.x - target.x;
			delta.j = placed.y - target.y;
			delta.k = placed.z - target.z;
			if (delta.k * delta.k + delta.j * delta.j + delta.i * delta.i > k_minimum_pivot_distance * k_minimum_pivot_distance &&
				collision_point_is_inside_solid((k_collision_geometry_and_objects_mask | k_collision_scenery_flag),
					(s_vehicle_ray const *)&placed, biped_object_index, NONE))
			{
				vector3f back;
				vector3f direction = delta;

				back.i = (offset.i * -1.0f);
				back.j = (offset.j * -1.0f);
				back.k = (offset.k * -1.0f);
				if (vector3f_normalize_get_length(&back) != 0.0f && vector3f_normalize_get_length(&direction) != 0.0f)
				{
					transform4x3f rotation;

					matrix4x3_rotation_between_vectors(&rotation, &direction, &back);
					matrix3x3_concatenate(&rotation.rotation, &matrix.rotation, &matrix.rotation);
					vector3f_normalize_get_length(&matrix.forward);
					vector3f_normalize_get_length(&matrix.left);
					vector3f_normalize_get_length(&matrix.up);
				}
			}
			vector3f rotated_pivot;

			/* Only the turned axes carry the pivot, without the matrix's scale and position. */
			matrix3x3_rotate_vector(&matrix.rotation, (vector3f const *)child_pivot, &rotated_pivot);
			matrix.position.x = target.x - rotated_pivot.i;
			matrix.position.y = target.y - rotated_pivot.j;
			matrix.position.z = target.z - rotated_pivot.k;
			physlib_component_rigid_body_matrix_set(rigid_body_index, component, &matrix);
		}
		else
		{
			vector3f shift;

			// The body keeps the same offset between its transform origin and its center of mass.
			shift.i = center_of_mass.x - matrix.position.x;
			shift.j = center_of_mass.y - matrix.position.y;
			shift.k = center_of_mass.z - matrix.position.z;
			center_of_mass = *point;
			center_of_mass.z -= radius - k_ragdoll_clearance;
			matrix.position.x = center_of_mass.x - shift.i;
			matrix.position.y = center_of_mass.y - shift.j;
			matrix.position.z = center_of_mass.z - shift.k;
			physlib_component_rigid_body_matrix_set(rigid_body_index, component, &matrix);
		}
		result = true;
	}
	return result;
}

/* Tries to place linked ragdoll bodies depth first and always returns true.
   The search continues through bodies that stay in place. */
// @retail 0xe23e0
bool __stdcall biped_ragdoll_place_linked_bodies(long biped_object_index, point3f const *point, real radius,
	bool *unused_list, dword *visited, long rigid_body_index, bool parent_moved)
{
	s_physlib_component *component = physlib_component_get(BIPED_GET(biped_object_index)->physlib_component_index);
	long i;

	for (i = 0; i < component->constraints.size; i++)
	{
		long first_body;
		long second_body;
		long other = NONE;

		physlib_component_constraint_body_indices_get(component, i, &first_body, &second_body);
		if (first_body == rigid_body_index)
		{
			other = second_body;
		}
		if (second_body == rigid_body_index)
		{
			other = first_body;
		}
		if (other != NONE &&
			!(visited[other >> k_bit_vector_dword_shift] & (1 << (other & k_bit_vector_dword_mask))))
		{
			bool placed = biped_ragdoll_place_body(biped_object_index, point, radius, other, i, rigid_body_index, parent_moved);

			visited[other >> k_bit_vector_dword_shift] |= 1 << (other & k_bit_vector_dword_mask);
			biped_ragdoll_place_linked_bodies(biped_object_index, point, radius, unused_list, visited, other, placed);
		}
	}
	return true;
}

/* Counts down the stun and returns true for each tick consumed, including the last.
   On the last tick, living fallen bipeds with _biped_definition_fall_when_stunned_bit
   regain default physics. Those returning to flight start to right themselves. */
// @retail 0xe2d80
bool __stdcall biped_update_stun_recovery(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	bool result = false;

	// Restore the default movement mode when a stunned biped can stand again.
	if (biped->biped_stun_ticks > 0 && biped->physics_mode == _biped_physics_fallen &&
		(TEST_FIELD_BIT((definition->biped.flags >> _biped_definition_fall_when_stunned_bit) & 1)) &&
		!TEST_FIELD_BIT(biped->body_depleted) && biped->biped_stun_ticks == 1)
	{
		biped_restore_default_physics(biped_object_index);
		unit_animation_base_change(biped_object_index, _string_id_default, _string_id_current, _string_id_current,
			_string_id_default, 0.0f, false, k_animation_set_tries_default_set_flag);
		if (biped_object_index != NONE)
		{
			s_biped *current = BIPED_GET(biped_object_index);

			if (current->orientations_offset != NONE)
			{
				if (TEST_FIELD_BIT((current->object_flags >> _object_keeps_node_orientations_bit) & 1))
				{
					object_orientations_from_matrices(biped_object_index, 0);
				}
				current->object_flags &= ~k_object_keeps_node_orientations;
			}
		}
		if (biped->physics_mode == _biped_physics_flying)
		{
			// The recovery record starts at the timer and includes the angular velocity that follows it.
			character_physics_start_flight_recovery((s_character_flight_recovery *)&biped->flight_recovery_ticks);
		}
	}
	if (biped->biped_stun_ticks > 0)
	{
		biped->biped_stun_ticks--;
		result = true;
	}
	return result;
}

/* Chooses the movement animation unless the biped is landing hard. Selects flying mode
   if available or vertical mode for vertical animation. An idle request with a direction
   selects the matching set and passes on permission to interrupt the current set with idle. */
// @retail 0xe2e90
void __stdcall biped_choose_movement_animation(long biped_object_index, long *mode_name, long *set_name, long direction,
	byte may_interrupt, byte *may_interrupt_out)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	// A hard landing takes precedence over movement.
	if (biped->landing_kind != _landing_hard)
	{
		switch (biped->physics_mode)
		{
		case _biped_physics_flying:
			if (animation_can_request_mode((byte *)biped + biped->animation_state_offset,
				_animation_mode_flying))
			{
				*mode_name = _animation_mode_flying;
			}
			break;
		case _biped_physics_vertical_animation:
			*mode_name = _animation_mode_vertical;
			break;
		}
		// Only an idle request can yield to a directional animation.
		// Directions 6 through 9 have their own animations, but no physics mode requests them.
		if (*set_name == _animation_idle)
		{
			switch (direction)
			{
			case _movement_direction_idle:
				*set_name = _animation_idle;
				break;
			case _movement_direction_right:
				*set_name = _animation_move_right;
				break;
			case _movement_direction_left:
				*set_name = _animation_move_left;
				break;
			case _movement_direction_forward:
				*set_name = _animation_move_forward;
				break;
			case _movement_direction_back:
				*set_name = _animation_move_back;
				break;
			case _movement_direction_unknown_6:
				*set_name = _animation_move_direction_6;
				break;
			case _movement_direction_unknown_7:
				*set_name = _animation_move_direction_7;
				break;
			case _movement_direction_unknown_8:
				*set_name = _animation_move_direction_8;
				break;
			case _movement_direction_unknown_9:
				*set_name = _animation_move_direction_9;
				break;
			case _movement_direction_up:
				*set_name = _animation_move_up;
				break;
			case _movement_direction_down:
				*set_name = _animation_move_down;
				break;
			}
			// Pass along whether idle may interrupt the current animation.
			if (direction)
			{
				*may_interrupt_out = may_interrupt;
			}
		}
	}
}

/* Starts a stun for the recovery time rounded to ticks, capped at 255, and requests dialogue.
   If the definition calls for a fall, a stun over one tick switches the biped to fallen
   physics. Only a change of mode adds a random bonus below half the initial tick count
   rounded down. The timer byte can wrap. */
// @retail 0xe3f00
void biped_start_stun(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);

	biped->biped_stun_ticks = (byte)MIN(real_to_long(g_game_time_globals->ticks_per_second *
		definition->biped.stun_recovery_time), k_max_stun_ticks);
	unit_dialogue_request_entry(NONE, _dialogue_stunned, biped_object_index, k_biped_dialogue_priority, NULL);
	if (biped->biped_stun_ticks > 1 && TEST_FIELD_BIT((definition->biped.flags >> _biped_definition_fall_when_stunned_bit) & 1) &&
		biped->physics_mode != _biped_physics_fallen)
	{
		if ((biped->biped_stun_ticks >> 1) > 0)
		{
			short range = biped->biped_stun_ticks >> 1;

			biped->biped_stun_ticks += (byte)random_index(&g_random_seeds->deterministic_seed, range);
		}
		object_set_physics_at_rest(biped_object_index, false);
		character_physics_set_mode(&biped->physics_mode, _biped_physics_fallen);
	}
}

// Returns true while the stun timer has ticks left.
// @retail 0xe4020
bool biped_is_stunned(long biped_object_index)
{
	return BIPED_GET(biped_object_index)->biped_stun_ticks > 0;
}

// Ends landing recovery and clears its elapsed time and duration.
// @retail 0xe4300
void biped_clear_landing(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	biped->landing_kind = NONE;
	biped->landing_ticks = 0;
	biped->landing_duration_ticks = 0;
}

/* Lets a fallen body go when the platform that carries it is removed, and ends its ragdoll. */
// @retail 0xe4c10
void biped_on_platform_removed(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->physics_mode == _biped_physics_fallen)
	{
		s_biped_ragdoll_state *ragdoll = &biped->fallen;

		ragdoll->contact_ticks = 0;
		ragdoll->grounded_ticks = 0;
		biped_ragdoll_detach_platform(ragdoll, biped_object_index);
		biped_exit_ragdoll(biped_object_index, true);
	}
}

// Reports contact to the AI. For players and recorded animations, repeated contact with
// the same object for over 0.1 seconds suspends reports. Gaps do not reset the count.
// During the hold, any contact restarts the wait for half a second without contact.
// @retail 0xe2fa0
void __stdcall biped_track_touching_object(long biped_object_index, long object_index, void *body_velocity)
{
	/* body_velocity goes unused. Its address is taken to match the original's code. */
	void *const *velocity_reference = &body_velocity;
	s_biped *biped = BIPED_GET(biped_object_index);
	// A negative signed count suppresses all contact reports.
	char ticks = (char)biped->bump_ticks;

	if (0 > ticks)
	{
		if (object_index == NONE)
		{
			biped->bump_ticks = ticks + 1;
		}
		else
		{
			biped->bump_ticks = (byte)-(char)real_to_long(g_game_time_globals->ticks_per_second * k_bump_reset_seconds);
		}
		return;
	}
	if (object_index != NONE && object_try_get(object_index, NONE))
	{
		ai_on_unit_contact(object_index, biped_object_index);
		if (biped->player_index != NONE || recorded_animation_playing(biped_object_index))
		{
			if (biped->bump_object_index != object_index)
			{
				biped->bump_object_index = object_index;
				biped->bump_ticks = 0;
			}
			else
			{
				biped->bump_ticks++;
				if ((char)biped->bump_ticks * g_game_time_globals->seconds_per_tick > k_bump_repeat_seconds)
				{
					biped->bump_ticks = (byte)-(char)real_to_long(g_game_time_globals->ticks_per_second * k_bump_reset_seconds);
				}
			}
		}
	}
}

/* Requests dialogue for an actor in a long fall. Counting starts after half a second airborne.
   A missed probe counts even while rising. A hit requires no rise and a predicted landing speed
   of at least 1.5 times the jump speed. After a second of consecutive qualifying ticks,
   the biped normally requests a line each tick. */
// @retail 0xe30c0
void biped_check_long_fall(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	s_animation_state *state = UNIT_ANIMATION_STATE(biped);
	bool long_fall = false;
	long count;

	if (!TEST_FIELD_BIT((biped->biped_flags >> _biped_external_force_bit) & 1) &&
		biped->physics_mode == _biped_physics_walking && !TEST_FIELD_BIT((biped->unit_flags >> _unit_fall_immune_bit) & 1) &&
		!TEST_FIELD_BIT((definition->biped.flags >> _biped_definition_fall_immune_bit) & 1) && biped->actor_index != NONE &&
		state->current_set != _animation_suppress_fall_dialogue &&
			biped->airborne_ticks > game_time_seconds_to_ticks(k_long_fall_min_airborne_seconds))
	{
		s_falling_damage_settings *fall_settings = (s_falling_damage_settings *)g_globals_tag->falling_damage;
		point3f ground;

		// A missed probe counts even while rising. A hit needs sufficient predicted landing speed and no rise.
		long_fall = true;
		if (biped_probe_ground(NULL, g_real_math_down3d, NONE, biped_object_index, NONE, k_long_fall_probe_length, &ground,
			NULL, NULL, NULL, NULL, NULL))
		{
			point3f position;
			vector3f velocity;

			object_get_world_position(biped_object_index, &position);
			object_root_read_velocities(biped_object_index, &velocity, NULL);
			if (velocity.k > 0.0f)
			{
				long_fall = false;
			}
			else
			{
				real jump = fall_settings->jump_speed;

				if (biped->actor_index != NONE)
				{
					jump = actor_get_jump_speed(biped->actor_index);
				}
				jump *= k_long_fall_jump_scale;
				if ((position.z - ground.z) * g_physics_globals->gravity * 2.0f + velocity.k * velocity.k < jump * jump)
				{
					long_fall = false;
				}
			}
		}
	}

	// Only consecutive qualifying ticks count toward the dialogue request.
	if (long_fall)
	{
		count = biped->long_fall_ticks + 1;
		if (count > k_max_long_fall_ticks)
		{
			count = k_max_long_fall_ticks;
		}
	}
	else
		count = 0;
	biped->long_fall_ticks = (byte)count;

	// The interval test applies only when the previous request was on tick one.
	if (biped->long_fall_ticks >= real_to_long((real)g_game_time_globals->ticks_per_second))
	{
		long last = biped->last_fall_dialogue_time;

		if (last - 1 != 0 || g_game_time_globals->ticks_per_second * k_fall_dialogue_interval_seconds +
			(real)last < (real)g_game_time_globals->game_time)
		{
			biped->last_fall_dialogue_time = g_game_time_globals->game_time;
			unit_dialogue_request_entry(NONE, _dialogue_long_fall, biped_object_index, k_biped_dialogue_priority, NULL);
		}
	}
}

// The action overlay lookup stays out of line to match the original's code.
__declspec(noinline) long unit_animation_get_overlay_name(long object_index);
void biped_update_tumble_rotation(long biped_object_index);

/* Requests a kill when a living walker without immunity falls too fast. Multiplayer skips the check.
   Descent excludes crouch and platform motion. For a rider without immunity, a vehicle that permits
   fall damage uses the root's full vertical velocity. Otherwise the vehicle prevents the speed test.
   Outside the level, walkers that exceed the fatal speed qualify for deletion even if dead or immune.
   Player bipeds and client copies are exempt from deletion. See players_late_update in player_lifecycle.cpp
   for the player's time outside the level. */
// @retail 0xe3700
void biped_check_fatal_descent(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_falling_damage_settings *fall_settings = (s_falling_damage_settings *)g_globals_tag->falling_damage;
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	bool immune = (TEST_FIELD_BIT((biped->unit_flags >> _unit_fall_immune_bit) & 1)) ||
		(TEST_FIELD_BIT((definition->biped.flags >> _biped_definition_fall_immune_bit) & 1)) ||
		TEST_FIELD_BIT(((s_biped_vitality_flags *)&biped->vitality_flags)->is_invulnerable);
	vector3f velocity;
	real falling;
	real crouch_vertical_speed;

	if (g_current_game->game_mode == _game_mode_multiplayer)
	{
		return;
	}
	object_root_read_velocities(biped_object_index, &velocity, NULL);
	// Remove the temporary crouch speed and the vertical motion of the platform.
	falling = velocity.k;
	if ((TEST_FIELD_BIT((biped->biped_flags >> _biped_movement_applied_bit) & 1)) &&
		biped_crouch_get_vertical_speed(biped_object_index, &crouch_vertical_speed))
	{
		falling -= crouch_vertical_speed;
	}
	if (object_get_platform_velocity(biped_object_index, &velocity, false))
	{
		falling -= velocity.k;
	}

	// A vehicle that permits fall damage uses the root's full vertical velocity.
	if (!immune && biped->parent_index != NONE)
	{
		s_object_common_datum *parent = BIPED_HEADER_AT(biped->parent_index).object;

		if ((1 << parent->object_type) & k_object_vehicle_flag)
		{
			if (!(TEST_FIELD_BIT((((s_vehicle_tag_definition *)OBJECT_DEFINITION_BYTES(parent))->flags >>
				_vehicle_rider_fall_damage_bit) & 1)))
			{
				return;
			}
			object_root_read_velocities(biped_object_index, &velocity, NULL);
			falling = velocity.k;
		}
	}

	// An out-of-bounds body can still need deletion even if it is already dead.
	if (biped->physics_mode == _biped_physics_walking && 0.0f - fall_settings->fatal_fall_speed > falling)
	{
		if (!immune && !TEST_FIELD_BIT(biped->body_depleted))
		{
			s_damage_event damage;

			word_flags_set(&biped->biped_flags, _biped_fatal_fall_checked_bit, true);
			if (biped->player_index != NONE)
			{
				camera_start_fall_spectator(biped_object_index);
			}
			damage.material_index = NONE;
			damage_event_initialize(&damage, fall_settings->fatal_fall_damage_index);
			// true is 1 (_damage_fatal_fall).
			damage.damage_kind = true;
			damage.flags |= k_damage_kill_outright;
			object_get_damage_owner(biped_object_index, &damage.owner);
			damage_apply_to_object(&damage, biped_object_index, NONE, NONE, NONE, NULL);
		}
		if (g_current_game->game_mode != _game_mode_multiplayer &&
			(TEST_FIELD_BIT((biped->object_flags >> _object_outside_structure_bit) & 1)) && biped->player_index == NONE &&
			!simulation_object_is_client_copy(biped_object_index))
		{
			object_request_deletion(biped_object_index);
		}
	}
}

/* Requests the rising or airborne animation and rotates tumbling bipeds.
   Except on distributed clients, checks for a fatal fall, which can mark the biped for deletion.
   Airborne and rising melee overlays add random spin even after they end. */
// @retail 0xe40d0
void __stdcall biped_manage_fall_and_tumble(long biped_object_index, long *animation_request)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	s_animation_state *state = UNIT_ANIMATION_STATE(biped);
	long animation_set;

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		biped_check_fatal_descent(biped_object_index);
	}
	if (TEST_FIELD_BIT((definition->biped.flags >> _biped_definition_tumble_bit) & 1))
	{
		long overlay_name = unit_animation_get_overlay_name(biped_object_index);

		if (overlay_name == _animation_melee_airborne || overlay_name == _animation_melee_rising)
		{
			real spin_fraction = (real)random_next(&g_random_seeds->deterministic_seed) * k_biped_random_fraction;
			real spin = spin_fraction * k_tumble_spin_range + k_tumble_min_spin;
			vector3f axis;
			bool axis_found = false;

			if (k_tumble_up_threshold > biped->up.k)
			{
				real cross_i = biped->up.j * g_real_math_up3d->k - g_real_math_up3d->j * biped->up.k;
				real cross_j = g_real_math_up3d->i * biped->up.k - biped->up.i * g_real_math_up3d->k;
				real cross_k = g_real_math_up3d->j * biped->up.i - biped->up.j * g_real_math_up3d->i;

				vector3f_assign(&axis, cross_i, cross_j, cross_k);
				axis_found = vector3f_normalize_get_length(&axis) > 0.0f;
			}
			if (!axis_found)
			{
				real angle_fraction = (real)random_next(&g_random_seeds->deterministic_seed) * k_biped_random_fraction;
				real angle = angle_fraction * k_unit_full_turn;

				vector3f_assign(&axis, (real)cos(angle), (real)sin(angle), 0.0f);
			}
			vector3f_add_scaled(&biped->angular_velocity, &axis, spin * g_game_time_globals->seconds_per_tick,
				&biped->angular_velocity);
		}
		biped_update_tumble_rotation(biped_object_index);
	}
	animation_set = state->current_set;
	if (animation_set == _animation_prepare_jump || animation_set == _animation_rising)
		animation_request[k_animation_request_set_word] = _animation_rising;
	else
		animation_request[k_animation_request_set_word] = _animation_airborne;
}

/* Sets the biped's up vector perpendicular to its facing and the supplied side vector.
   If their cross product is shorter than 0.0001, restores the default facing and up vectors. */
PRIVATE inline void biped_set_up_from_side(s_biped *biped, vector3f const *side)
{
	cross3f_staged(side, &biped->forward, &biped->up);
	if (vector3f_normalize_get_length(&biped->up) == 0.0f)
	{
		biped->forward = *g_real_math_forward3d;
		biped->up = *g_real_math_up3d;
	}
}

/* Rotates the biped by its angular velocity over one tick and keeps its facing and up vectors
   perpendicular to each other. */
// @retail 0xe3910
void biped_update_tumble_rotation(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	vector3f axis = biped->angular_velocity;
	real angle;
	real sine;
	real cosine;
	vector3f up;
	vector3f side;

	angle = normalize3d(&axis) * biped_tick_length();
	cosine = (real)cos(angle);
	sine = (real)sin(angle);
	rotate_direction(&biped->forward, &axis, sine, cosine);
	vector3f_normalize_get_length(&biped->forward);
	up = biped->up;
	rotate_direction(&up, &axis, sine, cosine);
	cross3f(&biped->forward, &up, &side);
	biped_set_up_from_side(biped, &side);
}

/* Requests dialogue for a rider after the vehicle spends over a second airborne and the rider
   goes over four seconds without weapon input. Requests are more than half a second apart.
   A missed downward probe triggers the fall line unless an 8-unit probe in the predicted flight direction
   hits a surface whose normal has a vertical component above 0.3. Otherwise turn rate and tilt distinguish
   a stable ride from a tumble. */
// @retail 0xe3380
void __stdcall biped_request_vehicle_airborne_dialogue(long biped_object_index)
{
	s_biped_record *biped = BIPED_HEADER_AT(biped_object_index).record;
	s_vehicle_record *vehicle = BIPED_HEADER_AT(biped->parent_index).vehicle;
	s_animation_state *state = UNIT_ANIMATION_STATE(biped);

	if ((TEST_FIELD_BIT((UNIT_DEFINITION(vehicle)->unit.flags >> _unit_definition_airborne_dialogue_bit) & 1)) &&
		biped->actor_index != NONE &&
		state->current_set != _animation_suppress_fall_dialogue)
	{
		long time = g_game_time_globals->game_time;
		long ticks = g_game_time_globals->ticks_per_second;

		if (time - biped->last_weapon_input_time > ticks * k_vehicle_weapon_idle_seconds &&
			vehicle->airborne_ticks > ticks &&
			(biped->last_fall_dialogue_time == NONE || ticks * k_fall_dialogue_interval_seconds +
				(real)biped->last_fall_dialogue_time < (real)time))
		{
			bool falling = false;

			// If the downward probe misses, try the flight direction predicted with two seconds of gravity.
			biped->last_fall_dialogue_time = time;
			if (!biped_probe_ground(NULL, g_real_math_down3d, NONE, biped_object_index, NONE, k_vehicle_fall_probe_length,
				NULL, NULL, NULL, NULL, NULL, NULL))
			{
				vector3f flight;

				falling = true;
				flight.i = vehicle->linear_velocity.i * k_vehicle_lookahead_seconds;
				flight.j = vehicle->linear_velocity.j * k_vehicle_lookahead_seconds;
				flight.k = vehicle->linear_velocity.k * k_vehicle_lookahead_seconds -
					physics_gravity_get() * k_vehicle_gravity_displacement_scale;
				if (vector3f_normalize_get_length(&flight) > 0.0f)
				{
					vector3f normal;

					if (biped_probe_ground(NULL, &flight, NONE, biped_object_index, NONE, k_vehicle_fall_probe_length, NULL,
						&normal, NULL, NULL, NULL,
						NULL) && normal.k > k_vehicle_ground_normal_min)
					{
						falling = false;
					}
				}
			}

			// If a landing looks possible, choose the line by tilt and spin.
			if (biped->actor_index != NONE)
			{
				if (falling)
				{
					ai_dialogue_request_actor_line(_dialogue_vehicle_fall, biped->actor_index, NULL, NONE, NONE);
				}
				else if (vehicle->up.k > k_vehicle_upright_threshold &&
					k_vehicle_turn_rate_threshold > magnitude3d(&vehicle->angular_velocity))
				{
					ai_dialogue_request_actor_line(_dialogue_vehicle_upright, biped->actor_index, NULL, NONE, NONE);
				}
				else
				{
					ai_dialogue_request_actor_line(_dialogue_vehicle_tumble, biped->actor_index, NULL, NONE, NONE);
				}
			}
		}
	}
}

/* Chooses a fallen biped's animation. Returns true to keep the biped awake.
   That is so for a pose blend attempt, an active ragdoll
   requesting grounded death, an airborne fall request or a stun that requests crouched idle.
   Marking a pose for reuse alone returns false. */
// @retail 0xe3c90
bool __stdcall biped_update_ragdoll_animation(long biped_object_index, long *animation_request,
	s_biped_movement_input *movement_input)
{
	// The generic header and the biped header share the same object slot.
	s_biped_header *header = (s_biped_header *)object_header_get(biped_object_index);
	s_biped *biped = header->biped;
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	s_animation_state *state = UNIT_ANIMATION_STATE(biped);
	bool result = false;

	// A stored pose allows a smooth transition into the airborne animation.
	if (biped_is_airborne(biped_object_index) && !(biped->motion_state_flags & k_motion_at_rest) &&
		TEST_FIELD_BIT((BIPED_GET(biped_object_index)->object_flags >> _object_keeps_node_orientations_bit) & 1))
	{
		real blend = k_ragdoll_blend_seconds;

		biped_orientation_flag_set(biped_object_index, false);
		object_blend_node_orientations(biped_object_index, blend);
		unit_animation_base_change(biped_object_index, _string_id_current, _string_id_current, _string_id_current,
			_animation_death_airborne, 0.0f, false, k_death_animation_flags);
		result = true;
	}
	else if ((state->channels[_animation_channel_base].graph_tag_index == NONE ||
		state->channels[_animation_channel_base].animation_id.index == NONE ||
		(state->channels[_animation_channel_base].status_flags & k_channel_is_at_end_mask)) &&
		!(TEST_FIELD_BIT((BIPED_GET(biped_object_index)->object_flags >> _object_keeps_node_orientations_bit) & 1)) &&
			state->current_set != _animation_death_airborne)
	{
		biped_orientation_flag_set(biped_object_index, true);
	}
	else if (biped->ragdoll_mode)
	{
		animation_request[k_animation_request_mode_word] = _string_id_current;
		animation_request[k_animation_request_set_word] = _animation_death_grounded;
		((byte *)animation_request)[k_animation_allow_idle_byte] = 0;
		((byte *)animation_request)[k_animation_crouched_byte] = 0;
		if (biped->ragdoll_mode == _ragdoll_active)
		{
			result = true;
		}
	}
	else
	{
		// Without a ragdoll, play the fall if available and let fallen physics orient the body when it ends.
		if (biped_is_airborne(biped_object_index) && unit_animation_has_action(biped_object_index, _string_id_current,
			_animation_death_airborne))
		{
			if (state->current_set == _animation_death_airborne)
			{
				biped_update_tumble_rotation(biped_object_index);
			}
			if (TEST_FIELD_BIT(state->flags & k_animation_state_is_frozen_flag))
			{
				state->flags &= ~k_animation_state_is_frozen_flag;
			}
			animation_request[k_animation_request_set_word] = _animation_death_airborne;
			result = true;
		}
		else
		{
			if (state->current_set == _animation_death_airborne)
			{
				biped->bank_angle = 0.0f;
				movement_input->bank_angle = 0.0f;
				character_physics_update_orientation(&biped->physics_mode, &biped->forward, &biped->up, movement_input);
			}
			animation_request[k_animation_request_set_word] = _animation_death_grounded;
		}

		// While the stun lasts, crouched idle can replace either death request.
		if (!(TEST_FIELD_BIT(biped->body_depleted)) &&
			(TEST_FIELD_BIT((definition->biped.flags >> _biped_definition_fall_when_stunned_bit) & 1)) &&
			BIPED_GET(biped_object_index)->biped_stun_ticks > 0)
		{
			animation_request[k_animation_request_mode_word] = _animation_mode_crouched;
			animation_request[k_animation_request_set_word] = _animation_idle;
			((byte *)animation_request)[k_animation_allow_idle_byte] = 1;
			((byte *)animation_request)[k_animation_crouched_byte] = 1;
			result = true;
		}
		else
		{
			((byte *)animation_request)[k_animation_crouched_byte] = 0;
		}
	}
	return result;
}

/* Starts landing recovery and uses the impact speed to choose its kind and duration.
   Below the soft threshold there is no new recovery unless an ejection sets the hard landing bit.
   unit_action_finish_forced_dismount sets that bit to request the maximum hard landing even
   below the thresholds. The counter holds up to 127 ticks. */
// @retail 0xe4330
void biped_begin_landing_recovery(long biped_object_index, real impact_speed)
{
	/* Soft landings subtract the soft threshold before division by the speed range.
	   Hard landings use the full speed without subtracting the hard threshold. */
	real severity = impact_speed;
	s_biped_record *biped = BIPED_HEADER_AT(biped_object_index).record;
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	real soft = definition->biped.minimum_soft_landing_velocity;
	real hard = definition->biped.minimum_hard_landing_velocity;
	real maximum = definition->biped.maximum_hard_landing_velocity;
	real range;
	real time;
	short kind;
	bool forced = TEST_FIELD_BIT((biped->biped_flags >> _biped_force_hard_landing_bit) & 1);
	/* Written this way to match the original's code. */
	bool const *forced_reference = &forced;

	if (!forced && soft > severity)
	{
		return;
	}
	// An ejection consumes its hard landing request on the first landing.
	if (forced)
	{
		severity = maximum;
		range = maximum - hard;
		time = definition->biped.maximum_hard_landing_time;
		biped->biped_flags_low &= ~k_biped_force_hard_landing;
		kind = _landing_hard;
	}
	else if (hard > severity)
	{
		range = hard - soft;
		time = definition->biped.maximum_soft_landing_time;
		severity -= soft;
		kind = _landing_soft;
	}
	else
	{
		range = maximum - hard;
		time = definition->biped.maximum_hard_landing_time;
		kind = _landing_hard;
	}

	// A duration that rounds to zero leaves the current recovery alone.
	if (range > 0.0f)
	{
		severity = PIN(severity / range, 0.0f, 1.0f);
		long ticks = real_to_long(g_game_time_globals->ticks_per_second * (time * severity));

		if (ticks > 0)
		{
			biped->landing_kind = kind;
			biped->landing_ticks = 0;
			biped->landing_duration_ticks = (byte)MIN(ticks, k_max_biped_counter);
		}
	}
}

/* Advances landing recovery and requests its animation. Walking can end soft recovery halfway
   through, rounded down to whole ticks. Outside cutscenes, the first tick requests the touchdown
   effect unless walking ends a longer recovery on that tick. */
// @retail 0xe4450
void __stdcall biped_advance_touchdown_recovery(long biped_object_index, long *animation_request)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	char ticks = (char)++biped->landing_ticks;
	char duration = (char)biped->landing_duration_ticks;
	// A one-tick recovery still needs the effect after the counter resets.
	bool one_tick_recovery = (ticks < duration ? duration : (ticks > 1 ? 1 : ticks)) == ticks;

	if (ticks >= duration)
	{
		biped_clear_landing(biped_object_index);
	}
	if (biped->landing_kind == _landing_soft &&
		(animation_request[k_animation_request_set_word] == _animation_move_forward ||
			animation_request[k_animation_request_set_word] == _animation_move_back ||
			animation_request[k_animation_request_set_word] == _animation_move_left ||
			animation_request[k_animation_request_set_word] == _animation_move_right) &&
		(char)biped->landing_ticks >= (char)biped->landing_duration_ticks >> 1)
	{
		biped_clear_landing(biped_object_index);
	}
	if (!cutscene_is_playing() && (biped->landing_ticks == 1 || one_tick_recovery))
	{
		biped_play_footstep_effect(biped_object_index, _material_effect_footstep_land, 1.0f, k_movement_contact_point);
	}
	if (biped->landing_kind != NONE)
	{
		s_animation_state *state = UNIT_ANIMATION_STATE(biped);

		// Start a landing attack after a rising jump or continue the current attack.
		if ((state->current_set == _animation_rising ||
			state->current_set == _animation_landing_attack) &&
			unit_animation_has_action(biped_object_index, _string_id_current, _animation_landing_attack))
		{
			animation_request[k_animation_request_set_word] = _animation_landing_attack;
			return;
		}
		if (biped->landing_kind == _landing_hard)
		{
			animation_request[k_animation_request_set_word] = _animation_landing_1;
		}
		else if (biped->landing_kind == _landing_soft)
		{
			animation_request[k_animation_request_set_word] = _animation_landing_0;
		}
	}
}

/* Requests the sliding effect if the biped has slipped for over 0.1 seconds and its root
   object now moves faster than 1 unit per second, including vertical motion. */
// @retail 0xe45e0
void biped_play_skid_effect(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if ((char)biped->slipping_ticks * g_game_time_globals->seconds_per_tick > k_skid_delay_seconds)
	{
		vector3f velocity;

		object_root_read_velocities(biped_object_index, &velocity, NULL);
		if (velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k > k_skid_speed_squared)
		{
			biped_play_footstep_effect(biped_object_index, _material_effect_footstep_slide, 1.0f, k_movement_contact_point);
		}
	}
}

/* Tries a held jump and returns true if the biped takes off.
   The attempt requires more than 0.16 seconds since takeoff, no hard landing and a false result from
   biped_is_airborne. Players have a 0.3-second window per press and must release after a successful jump. */
// @retail 0xe4680
bool biped_update_jump_control(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	bool jumping = (biped->control_flags >> _input_jump_bit) & 1;
	bool jumped = false;

	if (biped->jump_ticks < k_max_biped_counter)
	{
		biped->jump_ticks++;
	}
	if (jumping)
	{
		long delay = real_to_long(g_game_time_globals->ticks_per_second * k_jump_hold_seconds);

		if ((biped->player_index == NONE || (char)biped->jump_hold_ticks < delay) &&
			biped->jump_ticks * g_game_time_globals->seconds_per_tick > k_jump_contact_delay_seconds &&
			!biped_is_airborne(biped_object_index) && biped->landing_kind != _landing_hard &&
			biped_apply_takeoff_velocity(biped_object_index))
		{
			biped->jump_hold_ticks = (byte)delay;
			jumped = true;
		}
		if ((char)biped->jump_hold_ticks < k_max_biped_counter)
		{
			biped->jump_hold_ticks++;
		}
	}
	else
	{
		biped->jump_hold_ticks = 0;
	}
	return jumped;
}

/* Applies the jump velocity and returns true on takeoff. Raises the speed along the biped's
   up vector if it falls short of the jump speed relative to the platform.
   Stun weakens a player's jump. An actor can substitute a saved launch velocity. */
// @retail 0xe4770
bool __stdcall biped_apply_takeoff_velocity(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	s_animation_state *state = UNIT_ANIMATION_STATE(biped);
	real jump;
	vector3f platform_velocity;
	vector3f root_velocity;
	vector3f velocity;
	vector3f relative;
	bool has_platform_velocity;
	bool result = false;
	real up_speed;

	if (biped_is_airborne(biped_object_index) || biped->landing_kind == _landing_hard)
	{
		goto done;
	}

	// Measure the shortfall along the biped's up axis in the platform frame.
	jump = definition->biped.jump_velocity;
	has_platform_velocity = object_get_platform_velocity(biped_object_index, &platform_velocity, false);
	result = true;
	if (biped->player_index != NONE)
	{
		s_biped_player_information *player_settings = (s_biped_player_information *)g_globals_tag->player_information;

		jump = (1.0f - player_settings->turn_and_jump_stun_penalty * biped->stun_strength) * jump;
	}
	object_root_read_velocities(biped_object_index, &root_velocity, NULL);
	velocity = root_velocity;
	relative = root_velocity;
	if (has_platform_velocity)
	{
		relative.i -= platform_velocity.i;
		relative.j -= platform_velocity.j;
		relative.k -= platform_velocity.k;
	}
	up_speed = dot3f(&relative, &biped->up);
	if (jump > up_speed)
	{
		real kick = jump - up_speed;

		velocity.i += biped->up.i * kick;
		velocity.j += biped->up.j * kick;
		velocity.k += biped->up.k * kick;
	}

	// Adding platform motion again counts it twice unless the actor supplies a saved launch velocity.
	// actor_apply_jump_velocity always returns true.
	if (biped->actor_index != NONE)
	{
		long animation_set = state->current_set;

		result = actor_apply_jump_velocity(biped->actor_index, &velocity, animation_set == _animation_prepare_jump ||
			animation_set == _animation_rising);
		if (!result)
		{
			goto done;
		}
		if (has_platform_velocity)
		{
			velocity.i += platform_velocity.i;
			velocity.j += platform_velocity.j;
			velocity.k += platform_velocity.k;
		}
	}

	// Skip the airborne delay and start the separate delay before ground tests resume.
	biped_play_footstep_effect(biped_object_index, _material_effect_footstep_jump, 1.0f, k_movement_contact_point);
	biped_mark_airborne(biped_object_index);
	biped->jump_ticks = 0;
	object_store_velocities(biped_object_index, &velocity, NULL, false);
	// Apply the jump velocity even if the physics component is asleep.
	physlib_object_set_velocity(biped_object_index, &velocity, NULL, /* force */ true);
	if (velocity.k * velocity.k + velocity.j * velocity.j + velocity.i * velocity.i > k_real_epsilon)
	{
		object_set_physics_at_rest(biped_object_index, false);
		object_wake_with_parents(biped_object_index);
		object_request_late_update(biped_object_index);
	}
done:
	return result;
}

/* Puts a dying biped into fallen physics. Only on entry does it save a hit for the ragdoll,
   and only if the node index is not NONE and the direction pointer is not null.
   Before entry, an unattached airborne biped gets a lift if it rises faster than k_minimum_rising_speed
   and its crouching height exceeds twice its radius. The lift is at most twice the contact margin.
   Placing a biped dead freezes its pose and blocks a new ragdoll even if the death animation is missing. */
// @retail 0xe4a20
void __stdcall biped_on_death(long biped_object_index, long hit_node_index, point3f const *hit_direction, bool placed_dead)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->physics_mode != _biped_physics_fallen)
	{
		// Leave room for the fallen shape when the body is still rising.
		if (biped->parent_index == NONE && biped_is_airborne(biped_object_index))
		{
			vector3f velocity;

			object_root_read_velocities(biped_object_index, &velocity, NULL);
			if (g_real_math_up3d->k * velocity.k + g_real_math_up3d->j * velocity.j +
				g_real_math_up3d->i * velocity.i > k_minimum_rising_speed)
			{
				s_biped_definition *definition = BIPED_DEFINITION(biped);
				real room = definition->biped.physics.height_crouching - definition->biped.physics.radius * 2.0f;

				if (room > 0.0f)
				{
					real lift = room > g_physlib_contact_margin * 2.0f ? g_physlib_contact_margin * 2.0f : room;
					point3f position;

					object_get_world_position(biped_object_index, &position);
					position.z += lift;
					object_set_position_and_axes(biped_object_index, &position, NULL, NULL, NULL, false);
				}
			}
		}
		biped_set_death_physics(biped_object_index);
		if (hit_direction && hit_node_index != NONE)
		{
			// A later ragdoll can use a recent hit to distribute the impulse.
			biped->fallen.hit_node_index = hit_node_index;
			biped->fallen.hit_time = g_game_time_globals->game_time;
			biped->fallen.hit_direction.xyz = *hit_direction;
		}
	}
	if (placed_dead)
	{
		s_animation_state *state = UNIT_ANIMATION_STATE(biped);

		unit_animation_base_change(biped_object_index, _string_id_current, _string_id_current, _string_id_current,
			_animation_death_grounded, 0.0f, false, k_death_animation_flags);
		state->channels_finish();
		state->flags |= (long)k_animation_state_is_frozen_flag;
		state->pose_blend.duration_ticks = 0;
		state->pose_blend.progress_ticks = 0;
		state->pose_blend.blend_flags = 0;
		// The original sets the ragdoll block in the high byte alone.
		*((byte *)&biped->biped_flags + k_biped_flags_high_byte_offset) |= k_block_ragdoll_high_byte;
	}
}

/* Requests a pivot effect at the start of a turn or when the timer expires in idle or a turn.
   The last step or airborne tick starts the timer. After 0.1 seconds, footstep_scale sets the sound
   strength (127 is full). An earlier turn can request full strength even without a prior step.
   Either request clears footstep_scale, which even a silent footstep event can set. */
// @retail 0xe4c50
void biped_play_pivot_effect(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_animation_state *state;
	long animation_set;
	bool timed = false;

	// After steps or airborne motion, idle and turns advance the timer.
	switch ((char)biped->animation_movement_class)
	{
	case _movement_idle_or_turn:
		if ((char)biped->pivot_effect_ticks > 0)
		{
			biped->pivot_effect_ticks++;
			if ((char)biped->pivot_effect_ticks * g_game_time_globals->seconds_per_tick > k_pivot_effect_delay_seconds)
			{
				biped->pivot_effect_ticks = 0;
				timed = true;
			}
		}
		break;
	case _movement_step_or_airborne:
		biped->pivot_effect_ticks = 1;
		break;
	default:
		biped->pivot_effect_ticks = 0;
		break;
	}
	// A turn triggers on frame zero or without a valid base animation.
	if (!timed)
	{
		state = UNIT_ANIMATION_STATE(biped);
		animation_set = state->current_set;
		if (animation_set != _animation_turn_left && animation_set != _animation_turn_right)
		{
			return;
		}
		if (state->channels[_animation_channel_base].graph_tag_index != NONE &&
			state->channels[_animation_channel_base].animation_id.index != NONE &&
			state->channels[_animation_channel_base].frame_position * k_animation_seconds_per_frame != 0.0f)
		{
			return;
		}
	}
	// Only timed pivots use the sound scale saved by biped_on_footstep_event.
	{
		real scale = 1.0f;

		if (timed)
		{
			scale = (char)biped->footstep_scale * k_footstep_scale_per_unit;
			scale = PIN(scale, 0.0f, 1.0f);
		}
		biped_play_footstep_effect(biped_object_index, _material_effect_footstep_turn, scale, k_movement_contact_point);
		biped->footstep_scale = 0;
	}
}

// Returns the marker name stored at this index in the contact point list.
static inline long biped_contact_point_name(s_biped_definition const *definition, long index)
{
	return ((long *)definition->biped.contact_points.address)[index];
}

// Plays a walker's step, skid, pivot, jump or landing effect using the ground material.
// With active physics, a fog zone such as water supplies the material instead if it holds the point
// just above the biped's origin.
// With active physics, playback starts slightly along the ground normal from a contact marker or the origin.
// Otherwise an unattached walker probes downward from above its root. A hit supplies the material,
// but the effect plays just above the start of the probe. The scale affects only sound.
// @retail 0xe4d90
void __stdcall biped_play_footstep_effect(long biped_object_index, long effect, real scale, long contact_point_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);

	if (biped->physics_mode == _biped_physics_walking && definition->object.footstep_effects.tag_index != NONE)
	{
		point3f point;

		{
			s_object_marker foot;

			if (contact_point_index < definition->biped.contact_points.count &&
				object_find_markers(biped_object_index, biped_contact_point_name(definition, contact_point_index), &foot, 1, false))
			{
				point = foot.matrix.position;
			}
			else
			{
				object_get_world_position(biped_object_index, &point);
			}
		}

		// A fog material just above the origin overrides the ground material.
		if (field_bit_test(biped->rigid_body_flags, _unit_physics_active_bit))
		{
			c_surface_material_index material(biped->ground_material_index);
			c_surface_material_index fog_material;
			point3f probe;

			object_get_world_position(biped_object_index, &probe);
			probe.z = g_physlib_contact_margin + probe.z;
			s_location *location = &biped->location;
			if (location_point_is_submerged(location, &probe, &fog_material.m_index))
			{
				material = fog_material;
			}
			material_effects_play(definition->object.footstep_effects.tag_index, biped_object_index, effect,
				definition->object.impact_sound_size, material,
				&point, &biped->ground_normal, (long)g_real_math_down3d, location, scale);
		}
		else if (biped->parent_index == NONE)
		{
			s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->object.model.tag_index & k_tag_index_mask].bytes;
			long count = model->node_count;

			if (PIN(0, 0, count - 1) == 0)
			{
				vector3f down;
				s_collision_test_result collision;
				long i;

				point = object_node_transform(biped_object_index, 0)->position;
				collision.material_type = NONE;
				// The search result is unused. The probe always starts above the root.
				for (i = 0; i < count; i++)
				{
					if (model->nodes[i].name == _node_footstep_search)
					{
						break;
					}
				}
				vector3f_add_scaled((vector3f const *)&point, g_real_math_up3d, k_footstep_probe_height, (vector3f *)&point);
				down.i = g_real_math_down3d->i;
				down.j = g_real_math_down3d->j;
				down.k = g_real_math_down3d->k;
				if (collision_trace_line(k_collision_pathfinding_mask, &point, &down, NONE, NONE, &collision))
				{
					material_effects_play(definition->object.footstep_effects.tag_index, biped_object_index, effect,
						definition->object.impact_sound_size, c_surface_material_index(collision.material_type),
						&point, g_real_math_up3d, (long)g_real_math_down3d, &biped->location, scale);
				}
			}
		}
	}
}

/* Moves the biped for this tick and requests its movement animation. Also ends a finished lunge or
   animation mode, changes crouching and leans the torso. Running the movement step always returns true
   to keep the biped awake. Only a resting corpse with a frozen animation or a held death pose skips the step.
   For it the result is true only if biped_has_reason_to_wake returns true.
   Moves bodies outside the physics world directly. A step or airborne animation can delay idle
   by 0.1 seconds. Outside multiplayer, an uncrouched biped can lean fully in a quarter second. */
// @retail 0xe24f0
bool __stdcall biped_apply_physics_movement(long biped_object_index, long *animation_request,
	s_biped_movement_input *movement_input)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	s_unit_animation_control const *animation_control = (s_unit_animation_control const *)((byte *)biped + biped->animation_control_offset);
	s_animation_state *state = UNIT_ANIMATION_STATE(biped);
	s_biped_physics_move move;
	bool result;
	bool lunge_crouched;
	real crouch_change;

	// Wake if needed. A resting corpse can keep a frozen animation or held death pose.
	word_flags_set(&biped->biped_flags, _biped_sprinting_bit, false);
	result = false;
	if (biped_has_reason_to_wake(biped_object_index))
	{
		result = true;
		if (biped->motion_state_flags & k_motion_at_rest)
		{
			object_set_physics_at_rest(biped_object_index, false);
		}
	}
	// Test holds_death_pose with field_bit_test to match the original's code.
	if (!((biped->motion_state_flags & k_motion_at_rest) &&
		TEST_FIELD_BIT(biped->body_depleted) &&
		((state->flags & k_animation_state_is_frozen_flag) || (field_bit_test(*(word const *)animation_control, _unit_death_pose_bit)))))
	{
		character_physics_compute_move(&move, &biped->physics_mode, movement_input);
		biped->forward = move.forward;
		movement_input->forward = move.forward;
		biped->up = move.up;
		character_physics_update_orientation(&biped->physics_mode, &biped->forward, &biped->up, movement_input);

		// move.may_interrupt carries permission to interrupt the current animation with idle.
		biped_choose_movement_animation(biped_object_index,
			&animation_request[k_animation_request_mode_word], &animation_request[k_animation_request_set_word],
			move.direction, move.may_interrupt, &((byte *)animation_request)[k_animation_allow_idle_byte]);
		long const mode = biped->physics_mode;

		// Animation-driven movement can supply the new position directly.
		if ((mode == _biped_physics_animation || mode == _biped_physics_vertical_animation) && move.placed)
		{
			object_set_position_and_axes(biped_object_index, &move.placement, NULL, NULL, NULL, false);
		}

		// Remember the requested class even when a step or airborne animation delays idle.
		long const requested_set = animation_request[k_animation_request_set_word];
		if (animation_request[k_animation_request_set_word] == _animation_idle &&
			biped->animation_movement_class == _movement_step_or_airborne)
		{
			if (biped->idle_transition_state[_last_requested_movement_class])
			{
				biped->idle_transition_state[_idle_request_ticks] = 0;
			}
			else
			{
				biped->idle_transition_state[_idle_request_ticks]++;
			}
			if (k_idle_transition_delay_seconds >
				biped->idle_transition_state[_idle_request_ticks] * g_game_time_globals->seconds_per_tick)
			{
				animation_request[k_animation_request_set_word] = state->current_set;
				c_animation_in_graph animation_id = state->animation_get(_animation_idle, _string_id_current, _string_id_current);
				if (animation_id.valid())
				{
					state->animation_touch(animation_id);
				}
			}
		}
		biped->idle_transition_state[_last_requested_movement_class] = biped_animation_get_movement_class(requested_set);

		// Blend by input or speed. Only walkers measure speed relative to the ground.
		if (state->has_graph() && state->channels[_animation_channel_base].graph_tag_index != NONE &&
			state->channels[_animation_channel_base].animation_id.index != NONE && state->current_set != _animation_scripted &&
			(biped_object_index == NONE || !(BIPED_GET(biped_object_index)->awake_ticks > 0)))
		{
			if (bit_vector_test(&definition->biped.physics.flags, _biped_movement_player_speeds_bit))
			{
				vector3f velocity = move.velocity;
				transform4x3f frame;
				vector3f local;

				if (biped->physics_mode == _biped_physics_walking)
				{
					velocity.i -= move.ground_velocity.i;
					velocity.j -= move.ground_velocity.j;
					velocity.k -= move.ground_velocity.k;
				}
				matrix4x3_from_forward_and_up(&frame, &biped->forward, &biped->up);
				matrix4x3_unapply_vector(&frame, &velocity, &local);
				animation_blend_by_speed(state, biped_object_index, &local);
			}
			else
			{
				animation_blend_by_input(state, biped_object_index, &biped->control);
			}
		}

		// Lunge physics stays active through the damage frame of the melee attack.
		if (move.flags & k_move_end_mode)
		{
			switch (biped->physics_mode)
			{
			case _biped_physics_animation:
				unit_action_reset(biped_object_index);
			default:
				biped_restore_default_physics(biped_object_index);
				break;
			case _biped_physics_lunge:
			{
				// The unit view supplies actions_offset on the biped already in hand.
				// Looking up the header again would reload the object pointer after movement.
				s_unit_actions *actions = UNIT_ACTIONS_GET((s_unit_record *)biped);

				if (actions->melee_name != NONE && actions->melee_elapsed_ticks <= actions->melee_damage_ticks)
				{
					break;
				}
				if (biped_is_lunge_crouched(biped_object_index))
				{
					biped_restore_height_after_lunge(biped_object_index);
				}
				biped_restore_default_physics(biped_object_index);
				break;
			}
			}
		}
		if (biped->lunge_height_steps && !biped_is_lunge_crouched(biped_object_index))
		{
			biped->lunge_height_steps += 0 >= biped->lunge_height_steps ? 1 : -1;
		}
		{
			// Standing up needs clearance for the larger shape.
			bool crouched = bit_vector_test(&biped->unit_flags, _unit_crouching_bit);
			bool crouching = biped->control_flags & k_control_crouch;
			bool can_stand = bit_vector_test(&move.flags, _move_can_stand_bit);

			lunge_crouched = biped_is_lunge_crouched(biped_object_index);
			if (biped->physics_mode != _biped_physics_animation && !lunge_crouched)
			{
				if ((!crouched && crouching) || (crouched && !crouching && can_stand))
				{
					dword_flag_set(&biped->unit_flags, _unit_crouching_bit, crouching);
					physlib_object_rebuild_component(biped_object_index, 0);
				}
			}
		}

		// Set the offset once when a fast lunge forces a crouch and the ordinary crouch bit is clear.
		// The earlier step count update reduces it after the forced crouch ends.
		if (!(field_bit_test(biped->biped_flags, _biped_lunge_height_started_bit)) && lunge_crouched &&
			!(bit_vector_test(&biped->unit_flags, _unit_crouching_bit)))
		{
			long ticks = (long)((0.0f - (definition->biped.physics.height_standing - definition->biped.physics.height_crouching)) /
				(g_game_time_globals->seconds_per_tick * k_lunge_height_speed) + 0.5f);

			physlib_object_rebuild_component(biped_object_index, 0);
			word_flags_set(&biped->biped_flags, _biped_lunge_crouch_bit, true);
			biped->lunge_height_steps = (char)ticks;
			word_flags_set(&biped->biped_flags, _biped_lunge_height_started_bit, true);
		}
		// Extra vertical speed offsets the change in capsule height in the air or during a forced lunge crouch.
		// biped_late_update removes this extra speed after physics.
		crouch_change = biped_get_crouch_change(biped_object_index);
		((byte *)animation_request)[k_animation_crouched_byte] = bit_vector_test(&biped->unit_flags, _unit_crouching_bit);
		if (!(bit_vector_test(&definition->biped.physics.flags, _biped_sphere_bit)) &&
			(biped_is_airborne(biped_object_index) || lunge_crouched))
		{
			move.velocity.k += (definition->biped.physics.height_standing - definition->biped.physics.height_crouching) *
				g_game_time_globals->ticks_per_second *
				crouch_change;
		}
		word_flags_set(&biped->biped_flags, _biped_movement_applied_bit, true);
		word_flags_set(&biped->biped_flags, _biped_slipping_bit, move.flags & k_move_slipping);

		// Pass the computed velocity to physics for a body without a physics model.
		// The requested velocity helps decide whether to wake the body.
		if (field_bit_test(biped->rigid_body_flags, _unit_physics_active_bit))
		{
			s_physlib_component *component = physlib_component_get(biped->physlib_component_index);

			if (!(bit_vector_test(&component->flags, _component_uses_physics_model_bit)))
			{
				vector3f const *requested_velocity = &movement_input->velocity;
				bool has_movement_request = !biped->ragdoll_mode && length_sq3f(requested_velocity) > 0.0f;
				bool should_wake = biped_has_reason_to_wake(biped_object_index) || has_movement_request;

				object_velocities_store(biped_object_index, &move.velocity, NULL);
				physlib_object_set_velocity(biped_object_index, &move.velocity, NULL, should_wake);
			}
		}
		else
		{
			point3f position;

			vector3f_add_scaled((vector3f const *)&biped->position, &move.velocity, g_game_time_globals->seconds_per_tick,
				(vector3f *)&position);
			object_set_placement(biped_object_index, &position, NULL, NULL, NULL, /* update */ false, /* physics */ true,
				/* force */ false, /* keep_partition */ false);
			object_request_late_update(biped_object_index);
			object_velocities_store(biped_object_index, g_real_math_zero_vector3d, NULL);
			physlib_object_set_velocity(biped_object_index, g_real_math_zero_vector3d, NULL, false);
		}

		// Without valid lean input, the torso returns toward center.
		bool can_lean = biped->crouch == 0.0f && g_current_game->game_mode != _game_mode_multiplayer;

		if (can_lean && (biped->control_flags & k_control_lean_left))
		{
			biped->torso_lean_fraction -= g_game_time_globals->seconds_per_tick * k_lean_rate;
			if (biped->torso_lean_fraction <= -1.0f)
			{
				biped->torso_lean_fraction = -1.0f;
			}
		}
		else if (can_lean && (biped->control_flags & k_control_lean_right))
		{
			biped->torso_lean_fraction += g_game_time_globals->seconds_per_tick * k_lean_rate;
			if (biped->torso_lean_fraction >= 1.0f)
			{
				biped->torso_lean_fraction = 1.0f;
			}
		}
		else if (biped->torso_lean_fraction > 0.0f)
		{
			biped->torso_lean_fraction -= g_game_time_globals->seconds_per_tick * k_lean_return_rate;
			if (biped->torso_lean_fraction <= 0.0f)
			{
				biped->torso_lean_fraction = 0.0f;
			}
		}
		else if (0.0f > biped->torso_lean_fraction)
		{
			biped->torso_lean_fraction += g_game_time_globals->seconds_per_tick * k_lean_return_rate;
			if (biped->torso_lean_fraction >= 0.0f)
			{
				biped->torso_lean_fraction = 0.0f;
			}
		}
		result = true;
	}
	return result;
}

// This view of the biped definition exposes the flight bit in the physics flags.
struct s_biped_motion_definition
{
	byte before_physics[offsetof(s_biped_definition, biped.physics)];
	union
	{
		byte flags_byte;
		struct
		{
			dword : 4;
			dword flies_by_default : 1;
		};
	};
};

// Returns the biped's default physics mode, walking or flight as its definition specifies,
// or the physics of a fallen body if the biped is dead.
// @retail 0xe5980
long biped_get_default_physics_mode(long biped_index)
{
	s_biped *biped = BIPED_GET(biped_index);
	// The test of biped->body_depleted uses a pointer into the vitality word to match the original's code.
	s_biped_vitality_flags *flags =
		(s_biped_vitality_flags *)&biped->vitality_flags;

	if (TEST_FIELD_BIT(flags->body_depleted))
		return _biped_physics_fallen;

	s_biped_motion_definition *definition =
		(s_biped_motion_definition *)OBJECT_DEFINITION_BYTES(biped);

	return TEST_FIELD_BIT(definition->flies_by_default) ? _biped_physics_flying : _biped_physics_walking;
}

// The callback table ends where the base-to-derived chain begins.
enum
{
	k_biped_callback_count = (offsetof(s_object_type_definition, type_hierarchy) -
		offsetof(s_object_type_definition, callbacks_before_create)) / sizeof(void *)
};

struct s_biped_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *functions[k_biped_callback_count];
	void *type_hierarchy[k_object_type_hierarchy_size]; // Object, unit, biped, then NULL entries.
	s_object_type_definition *next;
};
CHECK_SIZE(s_biped_type_definition_view, sizeof(s_object_type_definition));
CHECK_OFFSET(s_biped_type_definition_view, type_hierarchy, offsetof(s_object_type_definition, type_hierarchy));
CHECK_OFFSET(s_biped_type_definition_view, next, offsetof(s_object_type_definition, next));

/* The object type of bipeds. The callbacks stand in the order of s_object_type_definition (object_dispatch.h),
   which says when each is called. The comments give their names there.
   NULL means that the biped type adds nothing to that event. */
s_biped_type_definition_view g_object_type_biped =
{
	"biped",
	_tag_code_biped,
	sizeof(s_biped),
	offsetof(s_biped_scenario, placements),
	offsetof(s_biped_scenario, palette),
	sizeof(s_scenario_unit_placement),
	{
		/* initialize, dispose, map_begin, map_end */
		(void *)callback_empty, (void *)callback_empty, (void *)callback_empty, (void *)callback_empty,
		/* on_structure_loaded, on_structure_unloading, adjust_placement, create */
		(void *)callback_ignore_argument, (void *)biped_on_bsp_unload, (void *)biped_offset_spawn_by_radius, (void *)biped_on_create,
		/* place, release_groups, finish_creation, remove_object */
		(void *)biped_place, NULL, NULL, (void *)biped_on_remove,
		/* update, late_update, test_cluster_visibility, query_function_value */
		(void *)biped_tick_movement_and_animation, (void *)biped_late_update, NULL, (void *)biped_query_function_value,
		/* attach_simulation_entity, detach_simulation_entity, on_object_removed, on_player_removed */
		NULL, NULL, (void *)biped_on_object_removed, NULL,
		/* unknown_callback_60, on_parent_destroyed, adjust_move, adjust_node_orientations */
		NULL, NULL, (void *)biped_stay_upright_on_move, NULL,
		/* adjust_root_matrix, adjust_node_matrices, on_physics_detached, on_sound_started */
		NULL, NULL, (void *)biped_on_physics_detached, NULL,
		/* callback_80 */
		(void *)callback_ignore_argument
	},
	{ &g_object_type_base, &g_object_type_unit, &g_object_type_biped }
};

// Rotates and scales the local animation velocity into world space.
PRIVATE inline void biped_animation_transform_velocity(transform4x3f const *matrix, vector3f *vector)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	if (matrix->scale != 1.0f)
	{
		x *= matrix->scale;
		y *= matrix->scale;
		z *= matrix->scale;
	}
	vector->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	vector->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	vector->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
}

// Moves the local animation position into world space, including the object's translation.
PRIVATE inline void biped_animation_transform_position(transform4x3f const *matrix, point3f *point)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;
	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	point->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	point->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	point->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

// Writes the position and velocity requested by the animation in world space.
// A missing required clip gives the biped's world position and zero velocity.
// A clip without position keys contributes zero displacement and velocity.
// @retail 0xe59e0
void biped_get_animation_motion(long biped_object_index, point3f *position, vector3f *velocity)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(biped);
	transform4x3f matrix;

	object_compute_world_transform(biped_object_index, &matrix);
	// The animation state supplies a displacement from the object's origin.
	if (state->velocity_get((vector3f *)position, velocity))
	{
		biped_animation_transform_position(&matrix, position);
		biped_animation_transform_velocity(&matrix, velocity);
	}
	else
	{
		*position = matrix.position;
		*velocity = *g_real_math_zero_vector3d;
	}
}

/* Tests the yaw, pitch and gap from biped_measure_melee_target for target selection and steering.
   For the sword's initial lunge request see player_perform_action_requests in player_lifecycle.cpp.
   The gap must be less than 1.2 units, or 2 with a melee weapon. The pitch must be within 30 degrees
   up or down. The yaw limit falls from 50 degrees at the biped to 15 at 1.2 units and reaches zero
   at about 1.7 units, so the last part of the longer range is never used. */
// @retail 0xe63b0
bool biped_melee_target_is_reachable(vector3f const *measurement, bool melee_weapon)
{
	real distance = measurement->k < 0.0f ? 0.0f : measurement->k;
	real range = k_melee_weapon_range;
	bool result = false;

	if (!melee_weapon)
	{
		range = k_melee_range;
	}

	if (distance < range)
	{
		// Even with a melee weapon, yaw uses the ordinary 1.2-unit range. The fraction can exceed one.
		real normal_range_fraction = distance * k_inverse_melee_range;
		real limit = (1.0f - normal_range_fraction) * k_melee_close_yaw +
			normal_range_fraction * k_melee_far_yaw;

		result = PIN(measurement->i, 0.0f - limit, limit) == measurement->i &&
			PIN(measurement->j, -k_melee_max_pitch, k_melee_max_pitch) == measurement->j;
	}
	return result;
}

/* Turns the direction into the frame's axes, in place, and gives its yaw (x) and pitch (y) there in
   radians. */
static __forceinline void direction_angles_in_frame(matrix3x3 const *frame, vector3f *direction, point3f *angles)
{
	vector3f world = *direction;
	direction->i = dot3f(&world, &frame->forward);
	direction->j = dot3f(&world, &frame->left);
	direction->k = dot3f(&world, &frame->up);
	angles->x = (real)atan2(direction->j, direction->i);
	angles->y = (real)atan2(direction->k, sqrt(direction->j * direction->j + direction->i * direction->i));
}

/* Measures yaw and pitch in radians from aim_direction to the target as seen from the eye.
   The result holds yaw in x and pitch in y. The z component is the eye-to-aim distance minus both radii, clamped to zero.
   At distances below 0.0001, yaw is half a turn and pitch and gap are zero. */
// @retail 0xe5d50
void __stdcall biped_measure_melee_target(long biped_object_index, long target_index, vector3f *aim_direction, point3f *measurement)
{
	point3f center;
	real height;
	real radius;
	point3f eye;
	point3f target;
	real target_height;
	real target_radius;
	point3f aim;
	vector3f direction;
	real distance;

	biped_get_collision_capsule(biped_object_index, &center, &height, &radius);

	biped_eye_point(&eye, biped_object_index, _aim_origin_current, NULL, NULL, NULL);

	// Use a biped's capsule or another target's closest point, falling back to its position.
	if ((1 << BIPED_HEADER_AT(target_index).type) & k_object_biped_flag)
	{
		biped_get_collision_capsule(target_index, &target, &target_height, &target_radius);
	}
	else
	{
		point3f nearest_a;
		point3f nearest_b;
		real gap;

		s_biped *self = BIPED_GET(biped_object_index);
		s_object_common_datum *other = BIPED_HEADER_AT(target_index).object;
		if (physlib_components_find_closest_points(self->physlib_component_index, other->physlib_component_index,
			&nearest_a, &nearest_b, &gap))
		{
			target = nearest_b;
		}
		else
		{
			object_get_world_position(target_index, &target);
		}
		target_height = 0.0f;
		target_radius = 0.0f;
	}
	// Clamp eye height to the capsule's center line or the chosen point.
	if (target.z > eye.z)
	{
		aim = target;
	}
	else if (eye.z > target.z + target_height)
	{
		aim = target;
		aim.z += target_height;
	}
	else
	{
		aim = target;
		aim.z = eye.z;
	}
	vector3d_from_points3d(&eye, &aim, &direction);
	distance = normalize3d(&direction);
	measurement->z = distance;
	if (distance == 0.0f)
	{
		measurement->y = 0.0f;
		measurement->x = k_unit_half_turn;
	}
	else
	{
		matrix3x3 frame;

		measurement->z = distance - (target_radius + radius);
		measurement->z = measurement->z < 0.0f ? 0.0f : measurement->z;

		// Express the line of sight in the attacker's aiming frame.
		frame.forward = *aim_direction;
		vector3f_get_up_for_forward(&frame.forward, &frame.up);
		cross3f_staged(&frame.up, &frame.forward, &frame.left);
		direction_angles_in_frame(&frame, &direction, measurement);
	}
}

/* Returns the preferred reachable melee target or NONE if neither is reachable.
   If both gaps are below 0.6 units, smaller absolute yaw wins. Otherwise the smaller gap wins.
   Ties keep the previous target. */
// @retail 0xe5bc0
long __stdcall biped_choose_melee_target(long unit_index, long object_index, long previous_index)
{
	long result = NONE;
	s_biped *unit = BIPED_GET(unit_index);
	bool melee_weapon = weapon_is_melee_weapon(unit_get_current_weapon(unit_index));

	if (previous_index == NONE)
	{
		vector3f measurement;

		biped_measure_melee_target(unit_index, object_index, &unit->aiming_direction, &measurement.xyz);
		if (biped_melee_target_is_reachable(&measurement, melee_weapon))
		{
			result = object_index;
		}
	}
	else
	{
		vector3f candidate;
		vector3f current;
		bool candidate_inside;
		bool current_inside;

		biped_measure_melee_target(unit_index, object_index, &unit->aiming_direction, &candidate.xyz);
		biped_measure_melee_target(unit_index, previous_index, &unit->aiming_direction, &current.xyz);
		candidate_inside = biped_melee_target_is_reachable(&candidate, melee_weapon);
		current_inside = biped_melee_target_is_reachable(&current, melee_weapon);

		// At close range prefer the target with the smaller absolute yaw.
		if (candidate_inside && current_inside)
		{
			if (candidate.k < k_melee_compare_yaw_distance && current.k < k_melee_compare_yaw_distance)
			{
				real candidate_yaw = candidate.i >= 0.0f ? candidate.i : 0.0f - candidate.i;
				real current_yaw = current.i >= 0.0f ? current.i : 0.0f - current.i;

				if (candidate_yaw < current_yaw)
				{
					result = object_index;
				}
				else
				{
					result = previous_index;
				}
			}
			else if (candidate.k < current.k)
			{
				result = object_index;
			}
			else
			{
				result = previous_index;
			}
		}
		else if (candidate_inside)
		{
			result = object_index;
		}
		else if (current_inside)
		{
			result = previous_index;
		}
	}
	return result;
}
