// @flags /O2 /arch:SSE /Gr
// Steers a biped along a path or in a requested direction by choosing a facing, walking axis and throttle.
// The biped can walk in a different direction from the one it faces.
// Start at actor_update_biped_movement below the record layouts. It checks arrival, handles poses
// and animations and decides whether the actor can walk. A retreat animation can require a new weapon.
// After it writes the walking controls, a perch approach, special path step or obstacle can change
// them before the actor attempts a pending jump.

#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "real_math_types.h"
#include "actor_path_movement.h"
#include "slot_handler.h"
#include "unit_requests.h"
#include "unit_request_ticks.h"
#include "ai_globals_definition.h"
#include "layout_checks.h"
#include "pathfinding_surfaces.h"
#include "path_sector_traces.h"
#include "actor_datum.h"
#include "collision_result.h"
#include "object_placement_data.h"
#include "object_markers.h"
#include "object_tag_definitions.h"
#include "path.h"
#include "axis_rotation.h"
#include "normalize3d.h"
#include "vector_magnitudes.h"
#include "vector_products.h"
#include <math.h>
#include <string.h>

#include "actor_biped_steering.h"
#include "character_tag_accessors.h"
#include "unit_animation_control.h"
#include "unit_actions.h"
#include "simulation_entity_create.h"
#include "object_attachment.h"
#include "actor_path_maneuvers.h"
#include "unit_animation_layers.h"
#include "unit_animation_access.h"
#include "unit_weapon_queries.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "unit_object_type.h"
#include "actor_aim_and_gaze.h"
#include "view_projection_and_weather.h"
#include "game_time_conversion.h"
#include "ai_path_locations.h"
#include "path_node_bindings.h"
#include "unit_facing_axes.h"
#include "actor_movement_goals.h"
#include "actor_path_settings.h"
#include "path_transitions.h"
#include "actor_unit_availability.h"
#include "ai_dialogue_requests.h"
#include "actor_state_and_controls.h"
#include "actor_behavior_formation.h"

enum
{
	k_movement_suppress_aim_flag = 2,
	k_movement_jump_to_goal_flag = 8,
	k_obstacle_transition_mask = k_path_marker_vault_mask | k_path_marker_climb_mask,
	k_minimum_obstacle_jump_bit = 1,
	_weave_second_half = 1,
	k_perch_memory_seconds = 4,
	k_goal_jump_interval_seconds = 3,
	k_flinch_dialogue_fallback = 0x10,
	k_flinch_dialogue_priority = 0xd,
	k_prepare_jump_dialogue = 0x5a
};

#define k_initial_facing_cosine 0.8660254f
#define k_biped_minimum_arrival_radius 0.05f
#define k_biped_default_arrival_radius 0.2f
#define k_animation_fire_delay_seconds 2.0f
#define k_animation_facing_cosine 0.98f
#define k_final_approach_distance 0.8f
#define k_weave_minimum_distance 0.8f
#define k_weave_full_distance 1.6f
#define k_weave_fade_rate 1.25f
#define k_weave_probe_distance 0.5f
#define k_weave_facing_cosine -0.2f
#define k_walking_axis_probe_distance 0.4f
#define k_blocked_facing_cosine 0.95f
#define k_jump_alignment_cosine 0.95
#define k_jump_transition_radii 1.5f
#define k_edge_jump_speed 0.75f
#define k_stopping_margin 0.05f
#define k_half_throttle 0.5f
#define k_obstacle_approach_radii 2.0f
#define k_goal_jump_minimum_distance 2.0f

// s_pathfinding_move_link_view in path_transitions.h describes a jump, climb or vertical move between sectors.
// A sector is a patch of the level's surface. Its flags tell whether it is walkable.
// The vertex table holds directions as well as points. The second vertex of a vertical move
// and the climb direction vertex of a climb are directions.
// The view reads the vertical mode and the climb direction vertex from the same unsigned word.
// Its two binding indices tell whether a jump starts and ends in the same coordinate frame.
// A binding attaches a path point to an object's node.
// For jumps, the flags, type mask and destination sector follow the four vertex
// indices of the takeoff and landing segments.
CHECK_OFFSET(s_pathfinding_move_link_view, jump_type_mask, 0xd);
CHECK_OFFSET(s_pathfinding_move_link_view, source_binding_index, 0x10);

// Keep the three request layouts flat so the compiler can write each payload directly.
// The action handlers read the vertical, positioned_pose and prepare_jump members of s_unit_request.
struct s_vertical_move_request
{
	long type;
	point3f point;
	point2f direction;
	bool is_immediate;
	byte unknown19[sizeof(s_unit_request) - 0x19];
};

struct s_obstacle_climb_request
{
	long type;
	point3f point;
	vector3f facing;
	byte unknown1c[sizeof(s_unit_request) - 0x1c];
};

struct s_prepare_jump_request
{
	long type;
	bool has_direction;
	byte unknown05[3];
	point2f direction;
	byte unknown10[sizeof(s_unit_request) - 0x10];
};

CHECK_SIZE(s_vertical_move_request, sizeof(s_unit_request));
CHECK_OFFSET(s_vertical_move_request, direction, offsetof(s_unit_request, vertical.facing));
CHECK_OFFSET(s_vertical_move_request, is_immediate, offsetof(s_unit_request, vertical.immediate));
CHECK_SIZE(s_obstacle_climb_request, sizeof(s_unit_request));
CHECK_OFFSET(s_obstacle_climb_request, facing, offsetof(s_unit_request, positioned_pose.facing));
CHECK_SIZE(s_prepare_jump_request, sizeof(s_unit_request));
CHECK_OFFSET(s_prepare_jump_request, direction, offsetof(s_unit_request, prepare_jump.facing));

/* The actor's pending jump starts at has_pending_jump in s_actor_view. */
struct s_actor_path_jump
{
	bool pending;
	bool uses_preparation_animation;
	bool has_direction;
	byte unknown03;
	point2f direction;
	real horizontal_jump_speed;
	real vertical_jump_speed;
};

struct s_actor_obstacle_target
{
	long object_index;
	short obstacle_action;
};

// A nested view of the first 0x818 bytes of s_actor_view. The fields are nested two to four levels deep to match the
// original's code.
struct s_movement_actor
{
	byte unknown000[0x4 - 0x0];
	struct
	{
		short behavior_class;
		byte unknown006[0x14 - 0x6];
		struct
		{
			byte unknown014[0x18 - 0x14];
			long unit_index;
			byte unknown01c[0x24 - 0x1c];
		} unit;
		byte unknown024[0x54 - 0x24];
		long character_index;
		byte unknown058[0x7c - 0x58];
	} identity; /* what the actor is */
	struct
	{
		byte unknown07c[0x86 - 0x7c];
		short alert_state;
		byte unknown088[0xa8 - 0x88];
	} state;
	byte unknown0a8[0x220 - 0xa8];
	struct
	{
		byte unknown220[0x224 - 0x220];
		struct
		{
			byte unknown224;
			bool is_pursuing_aggressively;
			bool has_handled_pursuit_action;
			byte unknown227[0x229 - 0x227];
			byte is_flying;
			byte unknown22a[0x230 - 0x22a];
		} pursuit_and_flight;
		byte unknown230[0x238 - 0x230];
	} requests; /* Aggressive pursuit, flinch suppression and flight status. */
	struct
	{
		point3f position;
		byte unknown244[0x264 - 0x244];
		struct
		{
			bool is_airborne;
			byte unknown265[0x267 - 0x265];
			byte is_passenger;
			struct
			{
				byte unknown268[0x26c - 0x268];
				long vehicle_index;
				byte unknown270[0x274 - 0x270];
				long weapon_holder_index;
				byte unknown278[0x27c - 0x278];
			} seat;
		} unit;
		s_location_view path_location;
		vector3f forward;
		byte unknown29c[0x2f0 - 0x29c];
	} input; /* what it perceives of itself and its unit */
	byte unknown2f0[0x3e0 - 0x2f0];
	struct
	{
		short firing_line_crouch_ticks;
		short firing_line_pause_ticks;
		byte unknown3e4[0x3e8 - 0x3e4];
	} timers;
	byte unknown3e8[0x444 - 0x3e8];
	struct
	{
		byte unknown444[0x449 - 0x444];
		bool should_crouch_at_rest;
		bool should_crouch_while_moving;
		byte unknown44b[0x44d - 0x44b];
		bool requests_precise_facing;
		byte unknown44e[0x450 - 0x44e];
	} output_flags;
	struct
	{
		byte unknown450[0x454 - 0x450];
		short axis_override;
		byte unknown456[0x464 - 0x456];
		s_actor_path_jump jump;
		byte unknown478[0x480 - 0x478];
		struct
		{
			byte unknown480;
			byte should_weave;
			byte unknown482;
			bool uses_half_throttle;
			byte unknown484[0x490 - 0x484];
		} throttle;
		byte unknown490[0x4a8 - 0x490];
		struct
		{
			byte unknown4a8[0x4ac - 0x4a8];
			short goal_type;
			bool can_pass_through;
			byte unknown4af[0x4c0 - 0x4af];
		} move;
		byte unknown4c0[0x4f8 - 0x4c0];
	} orders; /* what it was told to do */
	byte unknown4f8[0x500 - 0x4f8];
	struct
	{
		byte unknown500[0x504 - 0x500];
		struct
		{
			short route_status;
			byte unknown506[0x50c - 0x506];
			bool has_valid_path;
			byte unknown50d[0x538 - 0x50d];
			struct
			{
				byte unknown538;
				char path_count;
				char path_index;
				byte unknown53b;
				s_actor_point_entry path_entries[k_actor_path_step_count];
			} steps;
		} path;
		s_actor_obstacle_target obstacle;
		byte unknown5b4[0x5cc - 0x5b4];
		struct
		{
			byte unknown5cc[0x5d0 - 0x5cc];
			struct
			{
				bool is_moving;
				byte has_movement_aim;
				bool has_reached_waypoint;
				byte unknown5d3;
			} state;
			struct
			{
				byte unknown5d4[0x5d6 - 0x5d4];
				short movement_axis;
				byte unknown5d8[0x5f8 - 0x5d8];
				vector3f movement_aiming_direction;
			} direction;
			bool is_turning_in_place;
			byte unknown605[0x60c - 0x605];
		} movement;
		byte unknown60c[0x61c - 0x60c];
		struct
		{
			byte unknown61c[0x620 - 0x61c];
			short fire_inhibit_ticks;
			bool has_jump_velocity;
			byte unknown623;
			real jump_direction_x;
			real jump_direction_y;
			real launch_horizontal_speed;
			struct
			{
				real launch_vertical_speed;
				long perch_expiration_time;
				s_path_node_position perch_position;
				vector3f perch_normal;
				byte unknown654[0x660 - 0x654];
			} landing;
		} leap;
		byte unknown660[0x684 - 0x660];
		struct
		{
			short override_priority;
			short override_ticks;
			// The resolver's s_actor_direction_specification holds a type and an index, point or vector.
			byte temporary_direction_override[0x698 - 0x688];
			byte idle_aim_and_look[0x6c0 - 0x698]; /* Timers and directions in s_actor_view. */
		} aim;
		byte unknown6c0[0x6c4 - 0x6c0];
		struct
		{
			byte unknown6c4[0x6c8 - 0x6c4];
			struct
			{
				long pending_animation;
				bool requires_facing_alignment;
				byte unknown6cd[0x6d0 - 0x6cd];
			} pending;
			struct
			{
				byte unknown6d0;
				bool can_turn_freely;
				bool requires_precise_facing;
				byte unknown6d3;
			} flags;
		} animation;
		byte unknown6d4[0x6f8 - 0x6d4];
		struct
		{
			byte unknown6f8[0x6fa - 0x6f8];
			short weave_ticks;
		} weave;
		byte unknown6fc[0x7c0 - 0x6fc];
	} control; /* how it carries that out */
	struct
	{
		byte unknown7c0[0x7f8 - 0x7c0];
		long last_jump_attempt_time;
		long animation_mode;
		byte unknown800[0x818 - 0x800];
	} output; /* Last goal jump attempt and the unit's animation mode. */
};

CHECK_SIZE(s_movement_actor, 0x818);
CHECK_OFFSET(s_movement_actor, orders.axis_override, offsetof(s_actor_view, axis_override));
CHECK_OFFSET(s_movement_actor, orders.jump, offsetof(s_actor_view, has_pending_jump));
CHECK_OFFSET(s_movement_actor, control.path.steps.path_entries, offsetof(s_actor_view, path_entries));
CHECK_OFFSET(s_movement_actor, control.obstacle, offsetof(s_actor_view, blocking_object_index));
CHECK_OFFSET(s_movement_actor, control.leap.jump_direction_y, offsetof(s_actor_view, jump_direction_y));
CHECK_OFFSET(s_movement_actor, control.leap.landing.launch_vertical_speed, offsetof(s_actor_view, launch_vertical_speed));
CHECK_OFFSET(s_movement_actor, control.aim.temporary_direction_override, offsetof(s_actor_view, override_direction_type));
CHECK_OFFSET(s_movement_actor, control.aim.idle_aim_and_look, offsetof(s_actor_view, idle_aiming_timer));
CHECK_OFFSET(s_movement_actor, output.animation_mode, offsetof(s_actor_view, animation_mode));

/* Tells whether the unit's animation blocks a new action. A function of its own to match the original's
   code. */
static inline bool movement_actor_unit_busy(s_movement_actor const *actor)
{
	long unit_index = actor->identity.unit.unit_index;
	return unit_animation_blocks_new_action(unit_index);
}

/* Queues a jump with equal horizontal and vertical speeds in the given direction.
   Preserves the preparation animation flag. */
static inline void actor_path_jump_pending(s_actor_path_jump *jump, point2f const *direction, real speed)
{
	jump->pending = true;
	jump->has_direction = true;
	jump->direction = *direction;
	jump->horizontal_jump_speed = speed;
	jump->vertical_jump_speed = speed;
}

/* Normalizes the direction and returns its length. A very short vector stays unchanged and returns zero.
   Keep the squares in separate locals to match the original's code. */
static __inline real normalize_travel_direction(vector3f *direction)
{
	real i2 = direction->i * direction->i;
	real j2 = direction->j * direction->j;
	real k2 = direction->k * direction->k;
	real length = (real)sqrt(i2 + j2 + k2);
	if (!(fabs(length) < k_real_math_minimum_length))
		vector3f_scale(direction, 1.f / length, direction);
	else
		length = 0.f;
	return length;
}

// Steers the biped using the waypoint offset or direct movement vector in path_offset. The heading in facing_out can
// differ from the direction of travel. The walking axis in axis_out is 0 forward, 1 backward, 2 right or 3 left. The
// throttle in movement_out uses forward and left as positive axes. Only the walking decision writes turning, true for a
// turn in place. The caller can advance the path when reached is true. Retreat can replace the unit's primary weapon.
// @retail 0x1f6090
void __stdcall actor_update_biped_movement(long actor_index, vector3f const *path_offset, vector3f *facing_out,
	short *axis_out, vector3f *movement_out, bool *turning, bool *reached)
{
	// The settings lookup returns the block address as a long.
	s_character_movement_view const *movement =
		(s_character_movement_view const *)character_movement_settings_get(actor_get(actor_index)->character_index);
	s_movement_actor *actor = (s_movement_actor *)actor_get(actor_index);
	short override_axis = actor->orders.axis_override;
	short axis = actor->control.movement.direction.movement_axis;
	vector3f facing = actor->input.forward;
	vector3f throttle = *g_real_math_zero_vector3d;
	real throttle_scale = 1.0f;
	real facing_threshold = k_initial_facing_cosine;
	bool final_step = false;
	s_actor_point_entry *step = NULL;
	s_unit_actions const *action;
	long sector_index;
	s_pathfinding_data *pathfinding;

	// Measure arrival using horizontal distance alone. Keep the current heading if that distance measures zero.
	vector3f travel_direction = *path_offset;
	travel_direction.k = 0.0f;
	real distance = normalize_travel_direction(&travel_direction);
	if (distance == 0.0f)
		travel_direction = actor->input.forward;

	real arrival_radius;
	if (movement)
	{
		arrival_radius = movement->arrival_radius > k_biped_minimum_arrival_radius ?
			movement->arrival_radius : k_biped_minimum_arrival_radius;
	}
	else
	{
		arrival_radius = k_biped_default_arrival_radius;
	}

	// The caller passes has_reached_waypoint as reached, so the walking test sees the result immediately. Vertical
	// steps skip this distance test.
	if (actor->control.path.has_valid_path && actor->control.path.route_status == k_route_following)
	{
		step = &actor->control.path.steps.path_entries[actor->control.path.steps.path_index];
		final_step = actor->control.path.steps.path_index == actor->control.path.steps.path_count - 1;
		if (step->type != _pathfinding_link_vertical)
			*reached = arrival_radius > distance;
	}
	else
	{
		*reached = false;
	}

	/* An actor in aggressive pursuit can lose its weapon even if the flinch animation fails to play.
	   Try this pursuit flinch only once, even if the unit rejects it. */
	if (actor->requests.pursuit_and_flight.is_pursuing_aggressively &&
		!actor->requests.pursuit_and_flight.has_handled_pursuit_action &&
		!movement_actor_unit_busy(actor) && !actor->input.unit.is_airborne && !actor->requests.pursuit_and_flight.is_flying)
	{
		if (unit_action_get_pose_mode(actor->identity.unit.unit_index).value == _unit_pose_none)
		{
			if (unit_request_by_type(actor->identity.unit.unit_index, _unit_request_flinch))
				unit_dialogue_request_entry(NONE, k_flinch_dialogue_fallback,
					actor->identity.unit.unit_index, k_flinch_dialogue_priority, NULL);
			actor->requests.pursuit_and_flight.has_handled_pursuit_action = true;
		}
	}

	/* Leave a pose, take off, resume flight or start a vertical climb before walking. */
	if (!*reached && movement && !movement_actor_unit_busy(actor) && actor_is_following_path(actor_index))
	{
		s_unit_record *unit = (s_unit_record *)object_get(actor->identity.unit.unit_index);
		action = UNIT_ACTIONS_GET(unit);

		bool in_cover = action->pose_mode == _unit_pose_cover || action->pose_mode == _unit_pose_peek;
		if (in_cover)
		{
			unit_request_by_type(actor->identity.unit.unit_index, _unit_request_exit_pose);
		}
		else if ((actor->orders.move.goal_type == _goal_perch || actor->orders.move.goal_type == _goal_direct_firing_position ||
			actor->orders.move.goal_type == _goal_direct_point) &&
			!actor->requests.pursuit_and_flight.is_flying && (movement->flags & k_movement_flight_flag))
		{
			if (action->pose_mode == _unit_pose_perch)
				unit_request_by_type(actor->identity.unit.unit_index, _unit_request_resume_flight);
			else if (!actor->input.unit.is_airborne)
				unit_request_by_type(actor->identity.unit.unit_index, _unit_request_takeoff);
			actor->control.movement.state.is_moving = false;
		}
		else if (step->type == _pathfinding_link_vertical)
		{
			long link_index = step->link_index;
			// A perched unit requests immediate entry at its own position and facing.
			// Without a pose, the first vertex gives the entry point and the second gives facing.
			if (link_index != NONE && !actor->input.unit.is_airborne)
			{
				if (action->pose_mode == _unit_pose_perch)
				{
					point3f position;
					vector3f forward;
					object_get_world_position(actor->identity.unit.unit_index, &position);
					object_get_facing_in_world(actor->identity.unit.unit_index, &forward, NULL);
					s_vertical_move_request request;
					request.type = _unit_request_enter_vertical;
					request.point = position;
					request.direction = forward.xy;
					request.is_immediate = true;
					unit_request_dispatch(actor->identity.unit.unit_index, (s_unit_request *)&request);
				}
				else if (action->pose_mode == _unit_pose_none)
				{
					s_pathfinding_link *link = &pathfinding_get_current_block()->links[link_index];
					// A vertical exit counts as reached without starting a climb.
					// The mode is compared as an unsigned word, as in s_pathfinding_move_link_view.
					if ((word)link->vertical_mode == _vertical_exit)
					{
						*reached = true;
					}
					else
					{
						pathfinding = pathfinding_get_current_block();
						link = &pathfinding->links[step->link_index];
						// Only the view of a move names the first vertex, which lies in the bytes of index.
						point3f const *start = &pathfinding->vertices[((s_pathfinding_move_link_view *)link)->first_vertex];
						point3f const *facing_vertex = &pathfinding->vertices[link->second_vertex];
						s_vertical_move_request request;
						request.type = _unit_request_enter_vertical;
						request.point = *start;
						// The second vertex holds a direction, not a point. The request takes just its horizontal part.
						request.direction = *(point2f const *)facing_vertex;
						request.is_immediate = false;
						unit_request_dispatch(actor->identity.unit.unit_index, (s_unit_request *)&request);
					}
				}
				else
				{
					unit_request_by_type(actor->identity.unit.unit_index, _unit_request_exit_pose);
				}
			}
			actor->control.movement.state.is_moving = false;
		}
		else if (step->type == NONE && action->pose_mode == _unit_pose_perch)
		{
			s_actor_creation_definition const *general_settings = character_general_settings_get(actor->identity.character_index);
			if (!TEST_FIELD_BIT(movement->flags & k_movement_flight_flag) &&
				(!general_settings || !TEST_FIELD_BIT((byte)general_settings->flags & k_character_flying_flag)))
				unit_request_by_type(actor->identity.unit.unit_index, _unit_request_exit_pose);
			else
				unit_request_by_type(actor->identity.unit.unit_index, _unit_request_resume_flight);
		}
	}

	/* If the retreat animation needs a different weapon, try the character's retreat weapon.
	   Fall back to the default mode if the unit does not receive the replacement. */
	long mode = actor_choose_animation_mode(actor_index);
	if (mode == _animation_mode_retreat)
	{
		if (actor->input.unit.seat.vehicle_index == NONE)
		{
			long unit_index = actor->identity.unit.unit_index;
			long current_mode;
			long current_set;
			if (unit_animation_get_current_names(unit_index, &current_mode, &current_set) && current_mode != mode &&
				!unit_animation_supports_weapon(unit_index, mode, _string_id_current, _string_id_current))
			{
				bool replaced_weapon = false;
				// The primary slot lookup is written out to match the original's code.
				long weapon_index = unit_inventory_weapon_index(actor->identity.unit.unit_index,
					((s_unit_record const *)((s_object_header_view *)g_object_headers->data)
						[actor->identity.unit.unit_index & k_record_pool_index_mask].object)->weapon_slots[_unit_hand_primary]);
				if (weapon_index != NONE)
				{
					s_character_retreat_settings const *retreat =
						(s_character_retreat_settings const *)actor_get_character_retreat_settings(actor_index);
					if (retreat)
					{
						long weapon_tag_index = retreat->weapon_tag_index;
						if (weapon_tag_index != NONE && object_get(weapon_index)->tag_index != weapon_tag_index)
						{
							long placement[sizeof(s_object_placement_data) / sizeof(long)];
							object_placement_set_defaults(placement, weapon_tag_index, actor->identity.unit.unit_index, NULL);
							long replacement_index = object_new_from_placement(placement);
							if (replacement_index != NONE && unit_give_weapon(actor->identity.unit.unit_index,
								replacement_index, _give_weapon_replace_primary))
								replaced_weapon = true;
						}
					}
				}
				if (!replaced_weapon)
					mode = _animation_mode_default;
			}
		}
	}
	if (mode != NONE)
		actor->output.animation_mode = mode;

	// Passenger status and uninterruptible animations take precedence over a pending animation.
	if (actor->input.unit.is_passenger)
	{
		actor->control.movement.state.is_moving = false;
		actor->control.movement.direction.movement_axis = _movement_axis_forward;
		actor->control.animation.flags.can_turn_freely = actor->identity.behavior_class == _behavior_class_mounted_weapon ||
			actor->input.unit.seat.weapon_holder_index != NONE;
	}
	else if (actor_has_uninterruptible_animation(actor_index))
	{
		actor->control.movement.state.is_moving = false;
		actor->control.animation.flags.can_turn_freely = false;
	}
	else if (actor->control.animation.pending.pending_animation != _string_id_none)
	{
		actor->control.animation.flags.can_turn_freely = true;
		actor->control.movement.state.is_moving = false;
		actor->control.leap.fire_inhibit_ticks = (short)real_to_long(
			g_game_time_globals->ticks_per_second * k_animation_fire_delay_seconds);

		bool can_play = true;
		bool has_direction = true;
		/* If alignment is required, wait for the actor to face the requested direction.
		   Discard the request if the aim override expires, lacks priority or gives no usable heading. */
		if (actor->control.animation.pending.requires_facing_alignment)
		{
			vector3f direction;
			can_play = false;
			has_direction = false;
			if (actor->control.aim.override_ticks > 0 && actor->control.aim.override_priority >= k_fire_override_priority &&
				actor_resolve_direction(actor_index, (s_actor_direction_specification *)actor->control.aim.temporary_direction_override,
					false, &direction, NULL, NULL))
			{
				direction.k = 0.0f;
				if (vector3f_normalize_get_length(&direction) > 0.0f)
				{
					has_direction = true;
					can_play = dot3f(&actor->input.forward, &direction) > k_animation_facing_cosine;
				}
			}
		}
		if (can_play)
		{
			actor_request_animation(actor_index, actor->control.animation.pending.pending_animation, NULL);
			actor->control.animation.pending.pending_animation = _string_id_none;
			actor->control.animation.pending.requires_facing_alignment = false;
		}
		else if (!has_direction)
		{
			actor->control.animation.pending.pending_animation = _string_id_none;
			actor->control.animation.pending.requires_facing_alignment = false;
		}
		else if (actor->control.animation.pending.requires_facing_alignment)
		{
			actor->output_flags.requests_precise_facing = true;
		}
	}
	else
	{
		// Poses and modes that ignore facing stop walking and free turns. Airborne status alone allows free turns.
		s_unit_record const *unit = (s_unit_record const *)object_get(actor->identity.unit.unit_index);
		action = UNIT_ACTIONS_GET(unit);
		if (action->pose_mode != _unit_pose_none)
		{
			actor->control.movement.state.is_moving = false;
			actor->control.animation.flags.can_turn_freely = false;
		}
		else if (actor->output.animation_mode == _unit_mode_ignores_facing)
		{
			actor->control.movement.state.is_moving = false;
			actor->control.animation.flags.can_turn_freely = false;
		}
		else if (actor->input.unit.is_airborne && !actor->requests.pursuit_and_flight.is_flying)
		{
			actor->control.movement.state.is_moving = false;
			actor->control.animation.flags.can_turn_freely = true;
		}
		else if (actor->timers.firing_line_pause_ticks > 0)
		{
			actor->control.movement.state.is_moving = false;
		}
		else if (actor->output.animation_mode != _animation_mode_default ||
			(movement && TEST_FIELD_BIT(movement->flags & k_movement_suppress_aim_flag)))
		{
			actor->control.movement.state.has_movement_aim = false;
		}
	}

	// The player's firing line prompts both crouch requests. actor_update_movement decides whether the unit can crouch.
	if (actor->timers.firing_line_crouch_ticks > 0)
	{
		actor->output_flags.should_crouch_at_rest = true;
		actor->output_flags.should_crouch_while_moving = true;
	}
	if (actor->output_flags.requests_precise_facing)
		actor->control.animation.flags.requires_precise_facing = true;

	if (actor->control.movement.state.is_moving && !actor->control.movement.state.has_reached_waypoint)
	{
		/* Alternate sides each half period. Narrow the weave near the path point and restart it
		   if the sector trace finds an obstruction. */
		if (actor->orders.throttle.should_weave && distance > k_weave_minimum_distance)
		{
			s_character_retreat_settings const *retreat =
				(s_character_retreat_settings const *)actor_get_character_retreat_settings(actor_index);
			if (retreat && retreat->weave_period_seconds > 0.0f && retreat->weave_angle > 0.0f &&
				(actor_update_path_location(actor_index), actor->input.path_location.sector_index != NONE))
			{
				real angle = retreat->weave_angle;
				vector3f turned = travel_direction;
				long period_ticks = game_time_seconds_to_ticks(retreat->weave_period_seconds);
				if (k_weave_full_distance > distance)
					angle = (distance - k_weave_minimum_distance) * angle * k_weave_fade_rate;
				short half_period_index = (short)(actor->control.weave.weave_ticks * 2 / (short)period_ticks);
				if (half_period_index == _weave_second_half)
					angle = -angle;
				else if (half_period_index > _weave_second_half)
					actor->control.weave.weave_ticks = 0;
				vector3d_rotate_about_axis(&turned, g_real_math_up3d, (real)sin(angle), (real)cos(angle));

				// Probe the new heading in sector coordinates, falling back to the world direction.
				vector3f sector_direction;
				path_node_vector_from_world(actor->input.path_location.point.binding_index, &turned, &sector_direction);
				s_path_trace_result trace;
				sector_index = actor->input.path_location.sector_index;
				pathfinding = pathfinding_get_current_block();
				path_trace_sectors(pathfinding, &actor->input.path_location.point.point,
					sector_index, NONE, &sector_direction, k_weave_probe_distance, NULL, &trace);
				if (trace.blocked)
				{
					actor->control.weave.weave_ticks = 0;
				}
				else
				{
					copy_vector(&travel_direction, &turned);
					actor->control.weave.weave_ticks++;
					facing_threshold = k_weave_facing_cosine;
				}
			}
			else
			{
				actor->control.weave.weave_ticks = 0;
			}
		}
		else
		{
			actor->control.weave.weave_ticks = 0;
		}

		// A fixed walking axis determines which way the actor must face to follow the path.
		if (override_axis >= _movement_axis_forward && override_axis <= _movement_axis_left)
		{
			axis = override_axis;
			switch (override_axis)
			{
			case _movement_axis_forward:
				facing.i = travel_direction.i;
				facing.j = travel_direction.j;
				facing.k = travel_direction.k;
				break;
			case _movement_axis_backward:
				facing.i = -travel_direction.i;
				facing.j = -travel_direction.j;
				facing.k = travel_direction.k;
				break;
			case _movement_axis_right:
				facing.i = -travel_direction.j;
				facing.j = travel_direction.i;
				facing.k = travel_direction.k;
				break;
			case _movement_axis_left:
				facing.i = travel_direction.j;
				facing.j = -travel_direction.i;
				facing.k = travel_direction.k;
				break;
			default:
				/* The range is tested above. Written this way to match the original's code. */
				__assume(0);
			}
		}
		else
		{
			// Beyond 0.8 horizontal units, relax the threshold to 90 degrees unless weaving already allows more.
			// Use aim and the original path offset to choose a walking axis when aim is available.
			if (distance > k_final_approach_distance && facing_threshold > 0.0f)
				facing_threshold = 0.0f;
			if (actor->control.movement.state.has_movement_aim)
			{
				unit_snap_facing_to_axis(path_offset, &actor->control.movement.direction.movement_aiming_direction,
					&actor->input.forward, false, &facing, &axis);
			}
			else
			{
				facing = travel_direction;
				axis = _movement_axis_forward;
			}
		}

		// A turn in place needs tighter alignment before the actor can walk again.
		real facing_cosine = dot3f(&actor->input.forward, &facing);
		if (actor->control.movement.is_turning_in_place && !(facing_threshold > k_transition_facing_cosine))
			facing_threshold = k_transition_facing_cosine;
		bool aligned_to_walk = facing_cosine > facing_threshold;
		if (aligned_to_walk)
		{
			if (path_can_use_ground_contact(actor->identity.unit.unit_index))
			{
				actor_update_path_location(actor_index);
				if (actor->input.path_location.sector_index != NONE)
				{
					// Probe along the step the unit can take before it finishes turning.
					vector3f const *forward = &actor->input.forward;
					vector3f direction;
					switch (axis)
					{
					case _movement_axis_forward:
						direction.i = forward->i;
						direction.j = forward->j;
						direction.k = forward->k;
						break;
					case _movement_axis_backward:
						direction.i = -forward->i;
						direction.j = -forward->j;
						direction.k = forward->k;
						break;
					case _movement_axis_right:
						direction.i = forward->j;
						direction.j = -forward->i;
						direction.k = forward->k;
						break;
					case _movement_axis_left:
						vector3f_assign(&direction, -forward->j, forward->i, forward->k);
						break;
					}
					if (normalize2d(&direction.xy) > 0.0f)
					{
						vector3f sector_direction;
						path_node_vector_from_world(actor->input.path_location.point.binding_index, &direction, &sector_direction);
						sector_index = actor->input.path_location.sector_index;
						pathfinding = pathfinding_get_current_block();
						s_path_trace_result trace;
						if (path_trace_sectors(pathfinding, &actor->input.path_location.point.point,
							sector_index, NONE, &sector_direction, k_walking_axis_probe_distance, NULL, &trace))
						{
							if (!(facing_threshold > k_blocked_facing_cosine))
								facing_threshold = k_blocked_facing_cosine;
							aligned_to_walk = facing_cosine > facing_threshold;
						}

						// Prepare a jump when a jump-transition edge is within reach and still ahead.
						if (trace.has_jump_transition && movement->radius * k_jump_transition_radii > trace.jump_transition_distance &&
							trace.jump_transition_distance > 0.0f)
							actor_path_jump_pending(&actor->orders.jump, &direction.xy, k_edge_jump_speed);
					}
				}
			}
		}

		/* Cut the throttle to zero within stopping distance unless passing through. Only an actor moving
		   backward faster than 2.5 units per second slows down by degrees. Half throttle overrides braking. */
		real stopping_distance;
		real accelerate_and_stop_distance;
		actor_estimate_braking_travel(actor_index, &stopping_distance, &accelerate_and_stop_distance);
		if (!actor->orders.move.can_pass_through && stopping_distance > distance)
		{
			if (distance > accelerate_and_stop_distance + k_stopping_margin &&
				stopping_distance > accelerate_and_stop_distance)
			{
				if (1.0f > (distance - accelerate_and_stop_distance) / (stopping_distance - accelerate_and_stop_distance))
					throttle_scale = (distance - accelerate_and_stop_distance) /
						(stopping_distance - accelerate_and_stop_distance);
			}
			else
			{
				throttle_scale = 0.0f;
			}
		}

		// Apply throttle along one axis if aligned. Otherwise start or continue a turn in place.
		if (aligned_to_walk)
		{
			switch (axis)
			{
			case _movement_axis_forward:
				throttle.i = 1.0f;
				break;
			case _movement_axis_backward:
				throttle.i = -1.0f;
				break;
			case _movement_axis_right:
				throttle.j = -1.0f;
				break;
			case _movement_axis_left:
				throttle.j = 1.0f;
				break;
			default:
				/* No other axis comes here. The empty statement matches the original's code. */
				do
				{
				}
				while (false);
			}
			if (actor->orders.throttle.uses_half_throttle)
				throttle_scale = k_half_throttle;
			if (movement && movement->maximum_throttle_scale > 0.0f && throttle_scale > movement->maximum_throttle_scale)
				throttle_scale = movement->maximum_throttle_scale;
			vector3f_scale(&throttle, throttle_scale, &throttle);
			actor->control.movement.is_turning_in_place = false;
			*turning = false;
		}
		else
		{
			actor->control.movement.is_turning_in_place = true;
			actor->control.animation.flags.requires_precise_facing = true;
			*turning = true;
		}
	}
	else
	{
		actor->control.movement.is_turning_in_place = false;
	}

	// Give the perch approach first chance to adjust the walking controls.
	*axis_out = axis;
	*facing_out = facing;
	*movement_out = throttle;
	bool maneuver_handled = actor_approach_perch(actor_index, facing_out, axis_out);

	/* The destination sector counts as arrival for a jump or perch.
	   At a ledge, a moving actor uses climb acceptance or jump success instead of distance.
	   A low jump can pass without queuing a jump. */
	// Both pointers refer to the same actor. The second lookup matches the original's code.
	s_movement_actor *current = (s_movement_actor *)actor_get(actor_index);
	if (current->control.path.has_valid_path && current->control.path.route_status == k_route_following && !movement_actor_unit_busy(actor) &&
		!maneuver_handled && step->type != NONE)
	{
		pathfinding = pathfinding_get_current_block();
		s_pathfinding_move_link_view *link = NULL;
		maneuver_handled = true;
		if (step->link_index != NONE && pathfinding)
			link = (s_pathfinding_move_link_view *)pathfinding->links + step->link_index;

		// The step can proceed if the jump test passes or the actor prepares a fallback jump.
		bool jump_step_ready = false;
		switch (step->type)
		{
		case _pathfinding_link_jump:
		case _pathfinding_link_perch_jump:
		{
			actor_update_path_location(actor_index);
			*facing_out = travel_direction;
			*axis_out = _movement_axis_forward;
			*movement_out = *g_real_math_zero_vector3d;
			actor->control.animation.flags.requires_precise_facing = true;
			actor->control.animation.flags.can_turn_freely = false;
			if (actor->input.path_location.sector_index == step->sector_index)
			{
				*reached = true;
				break;
			}

			// A stationary unit can launch from a perch. A walking one must face the jump.
			bool lined_up = false;
			if (actor->control.movement.state.is_moving)
			{
				if (travel_direction.j * actor->input.forward.j + travel_direction.i * actor->input.forward.i > k_jump_alignment_cosine)
					lined_up = true;
			}
			else if (unit_action_get_pose_mode(actor->identity.unit.unit_index).value == _unit_pose_perch)
			{
				lined_up = true;
			}
			// On an ordinary jump, the flag that skips the path feasibility test also stops the actor here.
			if (!lined_up || (link && link->type == _pathfinding_link_jump &&
				TEST_FIELD_BIT(link->transition_flags & k_skip_jump_feasibility_flag)))
			{
				actor->control.movement.state.is_moving = false;
				break;
			}

			point3f point;
			path_point_get_world_position(&step->point, &point);
			point3f target = point;
			bool crosses_coordinate_frames = link && link->source_binding_index != link->destination_binding_index;
			/* Align the perch animation vertically without shifting the landing point sideways. */
			if (step->type == _pathfinding_link_perch_jump)
			{
				if (path_align_animation_starts(actor_index, _animation_perch_2, _animation_enter,
					_animation_mode_default, _animation_airborne, &point, g_real_math_forward3d, &target, NULL, NULL, NULL))
				{
					target.x = point.x;
					target.y = point.y;
				}
				else
				{
					target = point;
				}
			}

			// Fall back to the default launch speed if the jump test fails, unless the link
			// crosses coordinate frames. A step without a link also allows the fallback.
			jump_step_ready = actor_try_jump_to_point(actor_index, link ? &link->jump_type_mask : NULL,
				&target, !crosses_coordinate_frames);
			if (jump_step_ready)
			{
				*movement_out = *g_real_math_forward3d;
			}
			else if (crosses_coordinate_frames)
			{
				*movement_out = *g_real_math_zero_vector3d;
				actor->control.movement.state.is_moving = false;
			}
			else
			{
				actor_path_jump_pending(&actor->orders.jump, &travel_direction.xy, k_default_jump_speed);
				jump_step_ready = true;
			}
			break;
		}
		case _pathfinding_link_climb:
			/* Climb onto a ledge. The second vertex is the point to reach. The climb direction vertex
			   holds a direction, not a point, and the actor faces against it.
			   Only a failed height test allows a jump. A rejected climb ends the attempt. */
			if (actor->control.movement.state.is_moving)
			{
				actor_update_path_location(actor_index);
				*facing_out = travel_direction;
				*axis_out = _movement_axis_forward;
				*movement_out = *g_real_math_zero_vector3d;
				actor->control.animation.flags.requires_precise_facing = true;
				actor->control.animation.flags.can_turn_freely = false;
				*reached = false;
				if (travel_direction.j * actor->input.forward.j + travel_direction.i * actor->input.forward.i > k_jump_alignment_cosine)
				{
					s_path_settings settings;
					actor_build_path_settings(actor_index, &settings);
					point3f const *vertices = pathfinding->vertices;
					point3f const *end = &vertices[link->second_vertex];
					if (path_can_climb_height(&actor->input.position, end, &settings))
					{
						s_obstacle_climb_request request;
						request.type = _unit_request_climb_obstacle;
						request.point = *end;
						point3f const *away = &vertices[link->climb_direction_vertex];
						request.facing.i = away->x * -1.0f;
						request.facing.j = away->y * -1.0f;
						request.facing.k = away->z * -1.0f;
						if (unit_request_dispatch(actor->identity.unit.unit_index, (s_unit_request *)&request))
							*reached = true;
					}
					else if (actor_try_jump_to_point(actor_index, NULL, end, true))
					{
						*reached = true;
					}
				}
				else
				{
					actor->control.movement.state.is_moving = false;
				}
			}
			break;
		}

		/* Save the perch point and ground normal for actor_approach_perch before takeoff. */
		if (jump_step_ready && step->type == _pathfinding_link_perch_jump && !actor->input.unit.is_airborne)
		{
			s_pathfinding_sector const *sector = &pathfinding->sectors[step->sector_index];
			s_collision_test_result collision;
			point3f entry_point;
			vector3f up;
			collision.material_type = NONE;
			path_point_get_world_position(&step->point, &entry_point);
			pathfinding_get_sector_up(&up, (short)sector->flags);
			if (path_probe_ground_along_axis(&up, &entry_point, NULL, &collision) != NONE)
			{
				// Use the perch frame for the ground normal if possible, otherwise world coordinates.
				// The byte calculation gives &collision.plane.n and matches the original's code.
				vector3f const *normal =
					(vector3f const *)((byte const *)&collision + (long)offsetof(s_collision_test_result, plane.n));
				vector3f perch_normal;
				if (!path_node_vector_from_world(step->point.binding_index, normal, &perch_normal))
					perch_normal = *normal;
				actor->control.leap.landing.perch_expiration_time = g_game_time_globals->game_time +
					g_game_time_globals->ticks_per_second * k_perch_memory_seconds;
				actor->control.leap.landing.perch_position = step->point;
				actor->control.leap.landing.perch_normal = perch_normal;
			}
		}
	}

	// A vault or climb replaces the earlier maneuver result. Only a vault can try a fallback jump.
	// The jump and leap tests below each require their own obstacle action.
	if (movement && actor->control.obstacle.object_index != NONE)
	{
		point3f target;
		s_actor_obstacle_target *obstacle = &actor->control.obstacle;
		if ((movement->marker_flags & k_obstacle_transition_mask) && obstacle->object_index != NONE &&
			!movement_actor_unit_busy(actor) && actor->control.movement.state.is_moving)
		{
			if (obstacle->obstacle_action == _obstacle_vault)
				maneuver_handled = actor_try_obstacle_transition(actor_index, _obstacle_vault, true,
					facing_out, axis_out, movement_out);
			else if (obstacle->obstacle_action == _obstacle_climb)
				maneuver_handled = actor_try_obstacle_transition(actor_index, _obstacle_climb, false,
					facing_out, axis_out, movement_out);
		}
		if (!maneuver_handled)
		{
			// Aim twice as far ahead as the obstacle's center projects along the path.
			bool approached = false;
			if (obstacle->obstacle_action == _obstacle_jump && !movement_actor_unit_busy(actor) && actor->control.movement.state.is_moving)
			{
				s_slot_object_view *object = object_get(obstacle->object_index);
				vector3f offset;
				vector3d_from_points3d(&actor->input.position, &object->bounds_center, &offset);
				real length = vector3f_normalize_get_length(&offset);
				if (length > 0.0f && movement->radius * k_obstacle_approach_radii + object->bounds_radius > length)
				{
					real along = dot3f(&offset, &travel_direction) * length;
					if (along > 0.0f)
					{
						approached = true;
						if (dot3f(&travel_direction, &actor->input.forward) > k_transition_facing_cosine)
						{
							// Each mask bit stands for one of six jump heights. Object size selects the bit.
							// Bit 0, which leaves takeoff to normal movement, is never chosen.
							// The jump is forced, so any of the other bits gives the same speeds.
							// Try the character's launch speed first, then the solver's minimum plus 0.03.
							short jump_bit = k_minimum_obstacle_jump_bit;
							s_object_definition const *definition =
								(s_object_definition const *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
							if (definition->ai_properties.count > 0)
							{
								s_object_ai_properties const *properties =
									(s_object_ai_properties const *)definition->ai_properties.address;
								if (properties->size > 0)
								{
									short size_bit = (properties->size > k_jump_height_count ?
										k_jump_height_count : properties->size) - 1;
									if (size_bit > k_minimum_obstacle_jump_bit)
										jump_bit = size_bit;
								}
							}
							signed char jump_mask = (signed char)(1 << jump_bit);
							real reach = along * 2.0f;
							target.x = reach * travel_direction.i + actor->input.position.x;
							target.y = reach * travel_direction.j + actor->input.position.y;
							target.z = reach * travel_direction.k + actor->input.position.z;
							if (actor_try_jump_to_point(actor_index, &jump_mask, &target, true))
							{
								actor_remember_transition_object(actor_index, obstacle->object_index);
								obstacle->object_index = NONE;
								obstacle->obstacle_action = NONE;
							}
						}
						else
						{
							*facing_out = travel_direction;
							*axis_out = _movement_axis_forward;
							*movement_out = *g_real_math_zero_vector3d;
							actor->control.animation.flags.requires_precise_facing = true;
							actor->control.animation.flags.can_turn_freely = false;
							actor->control.movement.state.is_moving = false;
						}
					}
				}
			}

			// Aim the leap at the actor's projection onto the marker's span, or at its origin if projection fails.
			if (!approached && (movement->marker_flags & k_path_marker_leap_mask) && obstacle->obstacle_action == _obstacle_leap &&
				!movement_actor_unit_busy(actor) && actor->control.movement.state.is_moving)
			{
				s_object_marker marker;
				if (path_choose_leap_marker(actor_index, obstacle->object_index, movement->radius, &marker, &target))
				{
					vector3f offset;
					vector3d_from_points3d(&actor->input.position, &target, &offset);
					real length = magnitude3d(&offset);
					if (length > 0.0f &&
						movement->radius * k_obstacle_approach_radii + object_get(obstacle->object_index)->bounds_radius > length &&
						actor_try_jump_to_point(actor_index, NULL, &target, true))
					{
						actor_remember_transition_object(actor_index, obstacle->object_index);
						obstacle->object_index = NONE;
						obstacle->obstacle_action = NONE;
					}
				}
			}
		}
	}

	/* Space out jump attempts toward the last waypoint, even on a partial path. */
	if (actor->control.movement.state.is_moving && final_step &&
		actor->control.obstacle.object_index == NONE && !actor->orders.jump.pending &&
		movement && TEST_FIELD_BIT(movement->flags & k_movement_jump_to_goal_flag) &&
		actor->state.alert_state >= k_alert_fast_notice && distance > k_goal_jump_minimum_distance &&
		g_game_time_globals->game_time - actor->output.last_jump_attempt_time >
			g_game_time_globals->ticks_per_second * k_goal_jump_interval_seconds)
	{
		point3f target;
		// Add the offset component by component to get a world point.
		vector3f_add(path_offset, (vector3f const *)&actor->input.position, (vector3f *)&target);
		actor_try_jump_to_point(actor_index, NULL, &target, false);
		actor->output.last_jump_attempt_time = g_game_time_globals->game_time;
	}

	/* Airborne actors and riders skip the jump and clear the velocity flag.
	   Uninterruptible animations skip it but preserve the flag. Directed jumps retain
	   launch velocity even when a preparation animation delays takeoff. */
	if (actor->input.unit.is_airborne || actor->input.unit.seat.vehicle_index != NONE)
	{
		actor->control.leap.has_jump_velocity = false;
		return;
	}
	if (actor->orders.jump.pending && !actor_has_uninterruptible_animation(actor_index))
	{
		bool preparation_started = false;
		if (actor->orders.jump.uses_preparation_animation)
		{
			s_prepare_jump_request request;
			memset(&request, 0, sizeof(request));
			request.type = _unit_request_prepare_jump;
			request.has_direction = true;
			if (actor->orders.jump.has_direction)
			{
				request.direction = actor->orders.jump.direction;
			}
			else
			{
				request.direction = actor->input.forward.xy;
				if (normalize2d(&request.direction) == 0.0f)
					request.direction = g_real_math_unit_i2d->xy;
			}
			if (unit_request_dispatch(actor->identity.unit.unit_index, (s_unit_request *)&request))
			{
				ai_dialogue_request_actor_line(k_prepare_jump_dialogue, actor_index, NULL, NONE, NONE);
				preparation_started = true;
			}
		}
		if (!preparation_started)
			actor_request_jump(actor_index);
		if (actor->orders.jump.has_direction)
		{
			// The heading and launch speeds are stored as two pairs to match the original's code.
			// actor_apply_jump_velocity uses the heading and both launch speeds.
			actor->control.leap.has_jump_velocity = true;
			*(point2f *)&actor->control.leap.jump_direction_x = actor->orders.jump.direction;
			*(point2f *)&actor->control.leap.launch_horizontal_speed = *(point2f const *)&actor->orders.jump.horizontal_jump_speed;
		}
	}
}
