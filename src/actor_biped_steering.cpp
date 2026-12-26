// @flags /O2 /arch:SSE /Gr
/* The steering of an actor on foot. The direction to the next path point becomes a facing and a throttle, and
   the unit gets the requests for the climbs, jumps and other actions that the path, an object in the way or a
   pending jump needs. */

#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "real_math_types.h"
#include "actor_path_movement.h"
#include "slot_handler.h"
#include "unit_requests.h"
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
#include "render_light_setup.h"
#include "view_projection_and_weather.h"
#include "game_time_conversion.h"
#include "ai_path_locations.h"
#include "ai_clump_iterators.h"
#include "vocalization_selection.h"
#include "unit_facing_axes.h"
#include "actor_movement_goals.h"
#include "fullscreen_passes.h"
#include "actor_path_settings.h"
#include "path_transitions.h"
#include "actor_unit_availability.h"
#include "ai_dialogue_requests.h"
#include "actor_state_and_controls.h"
#include "actor_behavior_formation.h"

enum
{
	_goal_direct_point = 3,
	k_movement_suppress_aim_flag = 2,
	k_movement_jump_to_goal_flag = 8,
	k_movement_flight_flag = 0x20,
	k_resume_flight_from_perch_flag = 2,
	k_obstacle_transition_mask = 0x1803,
	k_leap_marker_mask = 0xe0,
	k_block_jump_flag = 1,
	k_largest_jump_size = 6,
	k_perch_memory_seconds = 4,
	k_goal_jump_interval_seconds = 3,
	k_flinch_dialogue_fallback = 0x10,
	k_flinch_dialogue_priority = 0xd,
	k_prepare_jump_dialogue = 0x5a,
	_unit_mode_ignores_facing = 0x6000084,
	_animation_mode_retreat = 0x4000089
};

#define k_initial_facing_cosine 0.8660254f
#define k_biped_minimum_radius 0.05f
#define k_biped_default_radius 0.2f
#define k_animation_fire_delay_seconds 2.0f
#define k_animation_facing_cosine 0.98f
#define k_final_approach_distance 0.8f
#define k_weave_full_distance 1.6f
#define k_weave_fade_rate 1.25f
#define k_weave_probe_distance 0.5f
#define k_weave_facing_cosine -0.2f
#define k_forward_probe_distance 0.4f
#define k_blocked_facing_cosine 0.95f
#define k_jump_alignment_cosine 0.95
#define k_jump_transition_radii 1.5f
#define k_edge_jump_speed 0.75f
#define k_stopping_margin 0.05f
#define k_half_throttle 0.5f
#define k_obstacle_approach_radii 2.0f
#define k_goal_jump_minimum_distance 2.0f

/* Retreat can change both the walking direction and the weapon used by the animation. */
struct s_steering_retreat_settings
{
	byte unknown00[0x38];
	real weave_angle;
	real weave_period_seconds;
	real grenade_throw_chance;
	byte unknown44[4];
	long weapon_tag_index;
};
CHECK_OFFSET(s_steering_retreat_settings, weave_angle, 0x38);
CHECK_OFFSET(s_steering_retreat_settings, weave_period_seconds, 0x3c);
CHECK_OFFSET(s_steering_retreat_settings, weapon_tag_index, 0x48);

/* The character's movement settings. */
struct s_actor_movement_block
{
	byte flags;
	byte unknown01[3];
	real radius;
	real arrival_radius;
	byte unknown0c[0x1c - 0xc];
	dword marker_flags;
	real maximum_scale;
};

/* A surface of the pathfinding data (0x14 bytes). */
struct s_actor_path_surface
{
	short type;
	short next;
	word unknown04;
	word first_vertex;
	word second_vertex;
	word vertex_or_vertical_mode;
	byte flags;
	signed char types[3];
	short source_output;
	short destination_output;
};

/* The requests built here, each with the size of s_unit_request. */
struct s_request_move
{
	long type;
	point3f point;
	point2f direction;
	bool is_immediate;
	byte unknown19[0x20 - 0x19];
};

struct s_request_vector
{
	long type;
	point3f point;
	vector3f vector;
	byte unknown1c[0x20 - 0x1c];
};

struct s_request_jump
{
	long type;
	bool has_direction;
	byte unknown05[3];
	point2f direction;
	byte unknown10[0x20 - 0x10];
};

/* The pose mode of a unit: 0 none, 5 perched, 6 and 7 behind cover. It has a constructor to match the
   original's code. */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state)
	{
	}
};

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

/* The unit stores the offset to this block in actions_offset. */
struct s_unit_action_view
{
	byte unknown00[0x36];
	short pose_mode;
};

struct s_actor_target_view
{
	long object_index;
	short type;
};

/* The object's AI size limits the jump class. */
struct s_object_ai_properties
{
	byte unknown00[0xe];
	short size;
};

/* An actor's record, the same as s_actor_view, with its fields grouped by what they are for. The fields are
   nested two to four levels deep to match the original's code. */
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
			bool has_resolved_flinch;
			byte unknown227[0x229 - 0x227];
			byte is_flying;
			byte unknown22a[0x230 - 0x22a];
		} kick;
		byte unknown230[0x238 - 0x230];
	} requests; /* requests made once */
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
		bool crouches_at_rest;
		bool crouches_while_moving;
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
		s_actor_target_view target;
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
			byte unknown628[0x62c - 0x628];
			real launch_horizontal_speed;
			struct
			{
				byte unknown630[0x634 - 0x630];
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
			byte temporary_look_target[0x6bc - 0x688];
			byte unknown6bc[0x6c0 - 0x6bc];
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
				bool can_look_freely;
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
	} output; /* what goes to the unit */
};

/* Tells whether the unit's animation blocks a new action. A function of its own to match the original's
   code. */
static inline bool movement_actor_unit_busy(s_movement_actor const *actor)
{
	long unit_index = actor->identity.unit.unit_index;
	return unit_animation_blocks_new_action(unit_index);
}

/* Prepares a jump in a direction, with the same speed forward and up. */
static inline void actor_path_jump_pending(s_actor_path_jump *jump, point2f const *direction, real speed)
{
	jump->pending = true;
	jump->has_direction = true;
	jump->direction = *direction;
	jump->horizontal_jump_speed = speed;
	jump->vertical_jump_speed = speed;
}

/* The same as normalize3d, with the squares in locals of their own to match the original's code. */
static __inline real normalize_travel_direction(vector3f *direction)
{
	real i2 = direction->i * direction->i, j2 = direction->j * direction->j, k2 = direction->k * direction->k;
	real length = (real)sqrt(i2 + j2 + k2);
	if (!(fabs(length) < 0.0001f))
		vector3f_scale(direction, 1.f / length, direction);
	else
		length = 0.f;
	return length;
}

// Steer along the path and choose a walking axis. The throttle uses forward and left as
// positive axes. A turn in place delays walking until the actor faces the right way.
// @retail 0x1f6090
void __stdcall actor_update_biped_movement(long actor_index, vector3f const *path_offset, vector3f *facing_out,
	short *axis_out, vector3f *movement_out, bool *turning, bool *reached)
{
	s_actor_movement_block const *movement =
		(s_actor_movement_block const *)character_movement_settings_get(actor_get(actor_index)->character_index);
	s_movement_actor *actor = (s_movement_actor *)actor_get(actor_index);
	short override_axis = actor->orders.axis_override;
	short axis = actor->control.movement.direction.movement_axis;
	vector3f facing = actor->input.forward;
	vector3f throttle = *g_real_math_zero_vector3d;
	real scale = 1.0f;
	real facing_threshold = k_initial_facing_cosine;
	bool final_step = false;
	s_actor_point_entry *entry = NULL;
	s_unit_action_view const *action;
	long sector_index;
	s_pathfinding_data *pathfinding;

	vector3f travel_direction = *path_offset;
	travel_direction.k = 0.0f;
	real distance = normalize_travel_direction(&travel_direction);
	if (distance == 0.0f)
		travel_direction = actor->input.forward;

	real radius;
	if (movement)
	{
		radius = movement->arrival_radius > k_biped_minimum_radius ? movement->arrival_radius : k_biped_minimum_radius;
	}
	else
	{
		radius = k_biped_default_radius;
	}

	/* Vertical climbs decide arrival at the surface. Other steps start with horizontal distance. */
	if (actor->control.path.has_valid_path && actor->control.path.route_status == k_route_following)
	{
		entry = &actor->control.path.steps.path_entries[actor->control.path.steps.path_index];
		final_step = actor->control.path.steps.path_index == actor->control.path.steps.path_count - 1;
		if (entry->type != _path_surface_vertical)
			*reached = radius > distance;
	}
	else
	{
		*reached = false;
	}

	/* Try the pursuit flinch once, even if the unit rejects it. */
	if (actor->requests.kick.is_pursuing_aggressively && !actor->requests.kick.has_resolved_flinch && !movement_actor_unit_busy(actor) &&
		!actor->input.unit.is_airborne && !actor->requests.kick.is_flying)
	{
		if (unit_action_get_pose_mode(actor->identity.unit.unit_index).value == _unit_pose_none)
		{
			if (unit_request_by_type(actor->identity.unit.unit_index, _unit_request_flinch))
				unit_dialogue_request_entry(NONE, k_flinch_dialogue_fallback, actor->identity.unit.unit_index, k_flinch_dialogue_priority, NULL);
			actor->requests.kick.has_resolved_flinch = true;
		}
	}

	/* Leave cover, resume flight or start the climb before walking. */
	if (!*reached && movement && !movement_actor_unit_busy(actor) && actor_is_following_path(actor_index))
	{
		byte *unit = (byte *)object_get(actor->identity.unit.unit_index);
		action = (s_unit_action_view const *)(unit + ((s_unit_record *)unit)->actions_offset);

		bool in_cover = action->pose_mode == _unit_pose_cover || action->pose_mode == _unit_pose_peek;
		if (in_cover)
		{
			unit_request_by_type(actor->identity.unit.unit_index, _unit_request_exit_pose);
		}
		else if ((actor->orders.move.goal_type == _goal_perch || actor->orders.move.goal_type == _goal_direct_firing_position || actor->orders.move.goal_type == _goal_direct_point) &&
			!actor->requests.kick.is_flying && (movement->flags & k_movement_flight_flag))
		{
			if (action->pose_mode == _unit_pose_perch)
				unit_request_by_type(actor->identity.unit.unit_index, _unit_request_resume_flight);
			else if (!actor->input.unit.is_airborne)
				unit_request_by_type(actor->identity.unit.unit_index, _unit_request_takeoff);
			actor->control.movement.state.is_moving = false;
		}
		else if (entry->type == _path_surface_vertical)
		{
			long surface_index = entry->surface_index;
			if (surface_index != NONE && !actor->input.unit.is_airborne)
			{
				if (action->pose_mode == _unit_pose_perch)
				{
					point3f position;
					vector3f forward;
					object_get_world_position(actor->identity.unit.unit_index, &position);
					object_get_facing_in_world(actor->identity.unit.unit_index, &forward, NULL);
					s_request_move request;
					request.type = _unit_request_enter_vertical;
					request.point = position;
					request.direction = *(point2f *)&forward;
					request.is_immediate = true;
					unit_request_dispatch(actor->identity.unit.unit_index, (s_unit_request *)&request);
				}
				else if (action->pose_mode == _unit_pose_none)
				{
					s_actor_path_surface *surface = (s_actor_path_surface *)
						((s_pathfinding_data *)pathfinding_get_current_block())->surfaces + surface_index;
					if (surface->vertex_or_vertical_mode == _vertical_exit)
					{
						*reached = true;
					}
					else
					{
						pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
						surface = (s_actor_path_surface *)pathfinding->surfaces + entry->surface_index;
						point3f const *start = &pathfinding->vertices[surface->first_vertex];
						point3f const *end = &pathfinding->vertices[surface->second_vertex];
						s_request_move request;
						request.type = _unit_request_enter_vertical;
						request.point = *start;
						request.direction = *(point2f *)end;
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
		else if (entry->type == NONE && action->pose_mode == _unit_pose_perch)
		{
			byte const *general_flags = (byte const *)character_general_settings_get(actor->identity.character_index);
			if (!TEST_FIELD_BIT(movement->flags & k_movement_flight_flag) && (!general_flags || !TEST_FIELD_BIT(*general_flags & k_resume_flight_from_perch_flag)))
				unit_request_by_type(actor->identity.unit.unit_index, _unit_request_exit_pose);
			else
				unit_request_by_type(actor->identity.unit.unit_index, _unit_request_resume_flight);
		}
	}

	/* If the retreat animation needs a different weapon, try the one specified by the character.
	   Fall back to the default mode if the replacement fails. */
	long mode = actor_choose_animation_mode(actor_index);
	if (mode == _animation_mode_retreat)
	{
		if (actor->input.unit.seat.vehicle_index == NONE)
		{
			long unit_index = actor->identity.unit.unit_index;
			long current_mode;
			long current_action;
			if (unit_animation_get_current_names(unit_index, &current_mode, &current_action) && current_mode != mode &&
				!unit_animation_supports_weapon(unit_index, mode, _string_id_current, _string_id_current))
			{
				bool armed = false;
				long weapon_index = unit_inventory_weapon_index(actor->identity.unit.unit_index,
					((s_unit_record const *)((s_object_header_view *)g_object_headers->data)
						[actor->identity.unit.unit_index & 0xffff].object)->weapon_slots[0]);
				if (weapon_index != NONE)
				{
					s_steering_retreat_settings const *retreat =
						(s_steering_retreat_settings const *)actor_get_character_retreat_settings(actor_index);
					if (retreat)
					{
						long tag_index = retreat->weapon_tag_index;
						if (tag_index != NONE && object_get(weapon_index)->tag_index != tag_index)
						{
							long placement[sizeof(s_object_placement_data) / sizeof(long)];
							object_placement_set_defaults(placement, tag_index, actor->identity.unit.unit_index, NULL);
							long object_index = object_new_from_placement(placement);
							if (object_index != NONE && unit_give_weapon(actor->identity.unit.unit_index, object_index, _give_weapon_replace_primary))
								armed = true;
						}
					}
				}
				if (!armed)
					mode = _animation_mode_default;
			}
		}
	}
	if (mode != NONE)
		actor->output.animation_mode = mode;

	/* Whether the actor may walk and look around. A pending animation starts here, if need be only once the
	   actor faces the temporary look target. */
	if (actor->input.unit.is_passenger)
	{
		actor->control.movement.state.is_moving = false;
		actor->control.movement.direction.movement_axis = _movement_axis_forward;
		actor->control.animation.flags.can_look_freely = actor->identity.behavior_class == _behavior_class_mounted_weapon || actor->input.unit.seat.weapon_holder_index != NONE;
	}
	else if (actor_has_uninterruptible_animation(actor_index))
	{
		actor->control.movement.state.is_moving = false;
		actor->control.animation.flags.can_look_freely = false;
	}
	else if (actor->control.animation.pending.pending_animation != 0)
	{
		actor->control.animation.flags.can_look_freely = true;
		actor->control.movement.state.is_moving = false;
		actor->control.leap.fire_inhibit_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_animation_fire_delay_seconds);

		bool can_play = true;
		bool has_direction = true;
		/* Wait for alignment, but discard a request whose target has gone away. */
		if (actor->control.animation.pending.requires_facing_alignment)
		{
			vector3f direction;
			can_play = false;
			has_direction = false;
			if (actor->control.aim.override_ticks > 0 && actor->control.aim.override_priority >= 1 &&
				actor_resolve_direction(actor_index, (s_actor_direction_specification *)actor->control.aim.temporary_look_target, false, &direction, NULL, NULL))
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
			actor->control.animation.pending.pending_animation = 0;
			actor->control.animation.pending.requires_facing_alignment = false;
		}
		else if (!has_direction)
		{
			actor->control.animation.pending.pending_animation = 0;
			actor->control.animation.pending.requires_facing_alignment = false;
		}
		else if (actor->control.animation.pending.requires_facing_alignment)
		{
			actor->output_flags.requests_precise_facing = true;
		}

	}
	else
	{
		byte const *unit = (byte const *)object_get(actor->identity.unit.unit_index);
		action = (s_unit_action_view const *)(unit + ((s_unit_record *)unit)->actions_offset);
		if (action->pose_mode != _unit_pose_none)
		{
			actor->control.movement.state.is_moving = false;
			actor->control.animation.flags.can_look_freely = false;
		}
		else if (actor->output.animation_mode == _unit_mode_ignores_facing)
		{
			actor->control.movement.state.is_moving = false;
			actor->control.animation.flags.can_look_freely = false;
		}
		else if (actor->input.unit.is_airborne && !actor->requests.kick.is_flying)
		{
			actor->control.movement.state.is_moving = false;
			actor->control.animation.flags.can_look_freely = true;
		}
		else if (actor->timers.firing_line_pause_ticks > 0)
		{
			actor->control.movement.state.is_moving = false;
		}
		else if (actor->output.animation_mode != _animation_mode_default || (movement && TEST_FIELD_BIT(movement->flags & k_movement_suppress_aim_flag)))
		{
			actor->control.movement.state.has_movement_aim = false;
		}
	}

	/* Duck below a friendly line of fire even while stationary. */
	if (actor->timers.firing_line_crouch_ticks > 0)
	{
		actor->output_flags.crouches_at_rest = true;
		actor->output_flags.crouches_while_moving = true;
	}
	if (actor->output_flags.requests_precise_facing)
		actor->control.animation.flags.requires_precise_facing = true;

	if (actor->control.movement.state.is_moving && !actor->control.movement.state.has_reached_waypoint)
	{
		/* Alternate sides each half period. Narrow the weave near the goal and restart it
		   if the sector trace finds an obstruction. */
		if (actor->orders.throttle.should_weave && distance > k_final_approach_distance)
		{
			s_steering_retreat_settings const *retreat =
				(s_steering_retreat_settings const *)actor_get_character_retreat_settings(actor_index);
			if (retreat && retreat->weave_period_seconds > 0.0f && retreat->weave_angle > 0.0f &&
				(actor_update_path_location(actor_index), actor->input.path_location.sector_index != NONE))
			{
				real angle = retreat->weave_angle;
				vector3f turned = travel_direction;
				long ticks = game_time_seconds_to_ticks(retreat->weave_period_seconds);
				if (k_weave_full_distance > distance)
					angle = (distance - k_final_approach_distance) * angle * k_weave_fade_rate;
				short half_period = (short)(actor->control.weave.weave_ticks * 2 / (short)ticks);
				if (half_period == 1)
					angle = -angle;
				else if (half_period > 1)
					actor->control.weave.weave_ticks = 0;
				vector3d_rotate_about_axis(&turned, g_real_math_up3d, (real)sin(angle), (real)cos(angle));

				vector3f direction;
				path_node_vector_from_world(actor->input.path_location.point.output_index, &turned, &direction);
				s_sector_trace_result trace;
				sector_index = actor->input.path_location.sector_index;
				pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
				path_trace_sectors(pathfinding, &actor->input.path_location.point.point,
					sector_index, NONE, &direction, k_weave_probe_distance, NULL, (s_path_trace_result *)&trace);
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

		/* The facing for the axis. The axis is fixed if the actor has an order for it. */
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
			if (distance > k_final_approach_distance && facing_threshold > 0.0f)
				facing_threshold = 0.0f;
			if (actor->control.movement.state.has_movement_aim)
			{
				unit_snap_facing_to_axis(path_offset, &actor->control.movement.direction.movement_aiming_direction, &actor->input.forward, false, &facing, &axis);
			}
			else
			{
				facing = travel_direction;
				axis = _movement_axis_forward;
			}
		}

		/* A nearby obstruction calls for a tighter turn. Prepare a jump at the edge. */
		real dot = dot3f(&actor->input.forward, &facing);
		if (actor->control.movement.is_turning_in_place && !(facing_threshold > k_transition_facing_cosine))
			facing_threshold = k_transition_facing_cosine;
		bool moving = dot > facing_threshold;
		if (moving)
		{
			if (path_can_use_ground_contact(actor->identity.unit.unit_index))
			{
				actor_update_path_location(actor_index);
				if (actor->input.path_location.sector_index != NONE)
				{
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
					if (normalize2d((point2f *)&direction) > 0.0f)
					{
						vector3f converted;
						path_node_vector_from_world(actor->input.path_location.point.output_index, &direction, &converted);
						sector_index = actor->input.path_location.sector_index;
						pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
						s_sector_trace_result trace;
						if (path_trace_sectors(pathfinding, &actor->input.path_location.point.point,
							sector_index, NONE, &converted, k_forward_probe_distance, NULL, (s_path_trace_result *)&trace))
						{
							if (!(facing_threshold > k_blocked_facing_cosine))
								facing_threshold = k_blocked_facing_cosine;
							moving = dot > facing_threshold;
						}
						if (trace.has_jump_transition && movement->radius * k_jump_transition_radii > trace.jump_transition_distance && trace.jump_transition_distance > 0.0f)
							actor_path_jump_pending(&actor->orders.jump, (point2f const *)&direction, k_edge_jump_speed);
					}
				}
			}
		}

		/* Slow down within braking distance unless passing through. Half throttle overrides braking. */
		real stopping;
		real round_trip;
		actor_estimate_braking_travel(actor_index, &stopping, &round_trip);
		if (!actor->orders.move.can_pass_through && stopping > distance)
		{
			if (distance > round_trip + k_stopping_margin && stopping > round_trip)
			{
				if (1.0f > (distance - round_trip) / (stopping - round_trip))
					scale = (distance - round_trip) / (stopping - round_trip);
			}
			else
			{
				scale = 0.0f;
			}
		}
		if (moving)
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
				do {} while (false);
			}
			if (actor->orders.throttle.uses_half_throttle)
				scale = k_half_throttle;
			if (movement && movement->maximum_scale > 0.0f && scale > movement->maximum_scale)
				scale = movement->maximum_scale;
			vector3f_scale(&throttle, scale, &throttle);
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

	*axis_out = axis;
	*facing_out = facing;
	*movement_out = throttle;
	bool action_taken = actor_approach_perch(actor_index, facing_out, axis_out);

	/* Entering the destination sector counts as reaching a jump point. For a ledge, accepting the
	   climb or jump request already counts as reaching it. */
	s_movement_actor *current = (s_movement_actor *)actor_get(actor_index);
	if (current->control.path.has_valid_path && current->control.path.route_status == k_route_following && !movement_actor_unit_busy(actor) &&
		!action_taken && entry->type != NONE)
	{
		pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
		s_actor_path_surface *surface = NULL;
		action_taken = true;
		if (entry->surface_index != NONE && pathfinding)
			surface = (s_actor_path_surface *)pathfinding->surfaces + entry->surface_index;

		bool jump_started = false;
		switch (entry->type)
		{
		case _path_surface_jump:
		case _path_step_perch:
		{
			actor_update_path_location(actor_index);
			*facing_out = travel_direction;
			*axis_out = _movement_axis_forward;
			*movement_out = *g_real_math_zero_vector3d;
			actor->control.animation.flags.requires_precise_facing = true;
			actor->control.animation.flags.can_look_freely = false;
			if (actor->input.path_location.sector_index == entry->node_index)
			{
				*reached = true;
				break;
			}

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
			if (!lined_up || (surface && surface->type == _path_surface_jump && TEST_FIELD_BIT(surface->flags & k_block_jump_flag)))
			{
				actor->control.movement.state.is_moving = false;
				break;
			}

			point3f point;
			path_point_get_world_position(&entry->point, &point);
			point3f target = point;
			bool crossing = surface && surface->source_output != surface->destination_output;
			/* Align the perch animation vertically without shifting the landing point sideways. */
			if (entry->type == _path_step_perch)
			{
				if (path_align_animation_starts(actor_index, _animation_perch_2, _animation_enter, _animation_mode_default, _animation_airborne,
					&point, g_real_math_forward3d, &target, NULL, NULL, NULL))
				{
					target.x = point.x;
					target.y = point.y;
				}
				else
				{
					target = point;
				}
			}
			jump_started = actor_try_jump_to_point(actor_index, surface ? surface->types : NULL, &target, !crossing);
			if (jump_started)
			{
				*movement_out = *g_real_math_forward3d;
			}
			else if (crossing)
			{
				*movement_out = *g_real_math_zero_vector3d;
				actor->control.movement.state.is_moving = false;
			}
			else
			{
				actor_path_jump_pending(&actor->orders.jump, (point2f const *)&travel_direction, k_default_jump_speed);
				jump_started = true;
			}
			break;
		}
		case _path_step_ledge:
			/* Jump if the ledge is beyond climbing height. */
			if (actor->control.movement.state.is_moving)
			{
				actor_update_path_location(actor_index);
				*facing_out = travel_direction;
				*axis_out = _movement_axis_forward;
				*movement_out = *g_real_math_zero_vector3d;
				actor->control.animation.flags.requires_precise_facing = true;
				actor->control.animation.flags.can_look_freely = false;
				*reached = false;
				if (travel_direction.j * actor->input.forward.j + travel_direction.i * actor->input.forward.i > k_jump_alignment_cosine)
				{
					s_path_settings settings;
					actor_build_path_settings(actor_index, &settings);
					point3f const *vertices = pathfinding->vertices;
					point3f const *end = &vertices[surface->second_vertex];
					if (path_can_climb_height(&actor->input.position, end, &settings))
					{
						s_request_vector request;
						request.type = _unit_request_climb_obstacle;
						request.point = *end;
						point3f const *away = &vertices[surface->vertex_or_vertical_mode];
						request.vector.i = away->x * -1.0f;
						request.vector.j = away->y * -1.0f;
						request.vector.k = away->z * -1.0f;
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

		/* Save the landing surface for actor_approach_perch before leaving the ground. */
		if (jump_started && entry->type == _path_step_perch && !actor->input.unit.is_airborne)
		{
			s_pathfinding_node const *node = &pathfinding->nodes[entry->node_index];
			s_collision_test_result collision;
			point3f entry_point;
			vector3f up;
			collision.material_type = NONE;
			path_point_get_world_position(&entry->point, &entry_point);
			pathfinding_get_sector_up(&up, (short)node->flags);
			if (path_probe_ground_along_axis(&up, &entry_point, NULL, &collision) != NONE)
			{
				/* The byte address is written this way to match the original's code. */
				vector3f const *normal =
					(vector3f const *)((byte const *)&collision + (long)offsetof(s_collision_test_result, plane.n));
				vector3f vector;
				if (!path_node_vector_from_world(entry->point.output_index, normal, &vector))
					vector = *normal;
				actor->control.leap.landing.perch_expiration_time = g_game_time_globals->game_time + g_game_time_globals->ticks_per_second * k_perch_memory_seconds;
				actor->control.leap.landing.perch_position = entry->point;
				actor->control.leap.landing.perch_normal = vector;
			}
		}
	}

	/* Try the vault or climb first. A jump aims twice as far as the object's projection
	   along the path. A leap aims at a marker on the object. */
	if (movement && actor->control.target.object_index != NONE)
	{
		point3f target;
		s_actor_target_view *target_record = &actor->control.target;
		if ((movement->marker_flags & k_obstacle_transition_mask) && target_record->object_index != NONE &&
			!movement_actor_unit_busy(actor) && actor->control.movement.state.is_moving)
		{
			if (target_record->type == _obstacle_vault)
				action_taken = actor_try_obstacle_transition(actor_index, _obstacle_vault, true, facing_out, axis_out, movement_out);
			else if (target_record->type == _obstacle_climb)
				action_taken = actor_try_obstacle_transition(actor_index, _obstacle_climb, false, facing_out, axis_out, movement_out);
		}
		if (!action_taken)
		{
			bool approached = false;
			if (target_record->type == _obstacle_jump && !movement_actor_unit_busy(actor) && actor->control.movement.state.is_moving)
			{
				s_slot_object_view *object = object_get(target_record->object_index);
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
							short jump_bit = 1;
							s_object_definition const *definition = (s_object_definition const *)g_tag_instances[object->tag_index & 0xffff].bytes;
							if (definition->ai_properties.count > 0)
							{
								s_object_ai_properties const *properties = (s_object_ai_properties const *)definition->ai_properties.address;
								if (properties->size > 0)
								{
									short size_bit = (properties->size > k_largest_jump_size ? k_largest_jump_size : properties->size) - 1;
									if (size_bit > 1)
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
								actor_remember_transition_object(actor_index, target_record->object_index);
								target_record->object_index = NONE;
								target_record->type = NONE;
							}
						}
						else
						{
							*facing_out = travel_direction;
							*axis_out = _movement_axis_forward;
							*movement_out = *g_real_math_zero_vector3d;
							actor->control.animation.flags.requires_precise_facing = true;
							actor->control.animation.flags.can_look_freely = false;
							actor->control.movement.state.is_moving = false;
						}
					}
				}
			}
			if (!approached && (movement->marker_flags & k_leap_marker_mask) && target_record->type == _obstacle_leap &&
				!movement_actor_unit_busy(actor) && actor->control.movement.state.is_moving)
			{
				s_object_marker marker;
				if (path_choose_leap_marker(actor_index, target_record->object_index, movement->radius, &marker, &target))
				{
					vector3f offset;
					vector3d_from_points3d(&actor->input.position, &target, &offset);
					real length = magnitude3d(&offset);
					if (length > 0.0f &&
						movement->radius * k_obstacle_approach_radii + object_get(target_record->object_index)->bounds_radius > length &&
						actor_try_jump_to_point(actor_index, NULL, &target, true))
					{
						actor_remember_transition_object(actor_index, target_record->object_index);
						target_record->object_index = NONE;
						target_record->type = NONE;
					}
				}
			}
		}
	}

	/* Space out attempts to jump directly to the final point. */
	if (actor->control.movement.state.is_moving && final_step && actor->control.target.object_index == NONE && !actor->orders.jump.pending &&
		movement && TEST_FIELD_BIT(movement->flags & k_movement_jump_to_goal_flag) && actor->state.alert_state >= k_alert_fast_notice && distance > k_goal_jump_minimum_distance &&
		g_game_time_globals->game_time - actor->output.last_jump_attempt_time > g_game_time_globals->ticks_per_second * k_goal_jump_interval_seconds)
	{
		point3f target;
		vector3f_add(path_offset, (vector3f const *)&actor->input.position, (vector3f *)&target);
		actor_try_jump_to_point(actor_index, NULL, &target, false);
		actor->output.last_jump_attempt_time = g_game_time_globals->game_time;
	}

	/* Only launch from the ground. Save the velocity even when a preparation animation
	   delays the jump. */
	if (actor->input.unit.is_airborne || actor->input.unit.seat.vehicle_index != NONE)
	{
		actor->control.leap.has_jump_velocity = false;
		return;
	}
	if (actor->orders.jump.pending && !actor_has_uninterruptible_animation(actor_index))
	{
		bool jumped = false;
		if (actor->orders.jump.uses_preparation_animation)
		{
			s_request_jump request;
			memset(&request, 0, sizeof(request));
			request.type = _unit_request_prepare_jump;
			request.has_direction = true;
			if (actor->orders.jump.has_direction)
			{
				request.direction = actor->orders.jump.direction;
			}
			else
			{
				request.direction = *(point2f *)&actor->input.forward;
				if (normalize2d(&request.direction) == 0.0f)
					request.direction = *(point2f const *)g_real_math_unit_i2d;
			}
			if (unit_request_dispatch(actor->identity.unit.unit_index, (s_unit_request *)&request))
			{
				ai_dialogue_request_actor_line(k_prepare_jump_dialogue, actor_index, NULL, NONE, NONE);
				jumped = true;
			}
		}
		if (!jumped)
			actor_request_jump(actor_index);
		if (actor->orders.jump.has_direction)
		{
			actor->control.leap.has_jump_velocity = true;
			*(point2f *)&actor->control.leap.jump_direction_x = actor->orders.jump.direction;
			*(point2f *)&actor->control.leap.launch_horizontal_speed = *(point2f const *)&actor->orders.jump.horizontal_jump_speed;
		}
	}
}
