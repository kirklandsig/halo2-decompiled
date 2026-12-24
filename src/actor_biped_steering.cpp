// @flags /O2 /arch:SSE /Gr
/* The steering of an actor on foot. The direction to the next path point becomes a facing and a throttle, and
   the unit gets the requests for the climbs, jumps and other actions that the path, an object in the way or a
   pending jump needs. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "actor_path_movement.h"
#include "slot_handler.h"
#include "unit_requests.h"
#include "pathfinding_surfaces.h"
#include "path_sector_traces.h"
#include "actor_shared_records.h"
#include "object_markers.h"
#include "object_tag_definitions.h"
#include "path.h"
#include "axis_rotation.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>
#include <string.h>

struct s_effect_owner;
struct s_actor_direction_specification;
struct s_ai_event_payload;

/* The movement settings of the character (character_movement_settings_get). Flag 8 lets the actor jump on the
   last stretch of its path, flag 0x20 lets it fly. */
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

/* An entry of the actor's path (path_entries in s_actor_view). type is that of the surface that leads to
   point: 1 and 6 a jump, 2 a vertical climb, 5 a climb onto a ledge, NONE plain ground. */
struct s_actor_path_entry
{
	short type;
	byte unknown02[2];
	long node_index;
	short surface_index;
	byte unknown0a[2];
	s_path_node_position point;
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

/* The collision result that path_probe_ground_along_axis fills in. */
struct s_actor_landing_collision
{
	s_collision_test_result prefix;
};

struct s_request_jump
{
	long type;
	bool has_direction;
	byte unknown05[3];
	point2f direction;
	byte unknown10[0x20 - 0x10];
};

long character_movement_settings_get(long character_index);
long character_general_settings_get(long character_index);
void *actor_get_character_retreat_settings(long actor_index);
bool __stdcall unit_animation_blocks_new_action(long unit_index);
/* The pose mode of a unit: 0 none, 5 perched, 6 and 7 behind cover. It has a constructor to match the
   original's code. */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state unit_action_get_pose_mode(long unit_index);
bool unit_dialogue_request_entry(short entry_index, short fallback_index, long unit_index, long priority, void const *extra);
point3f *object_get_world_position(long object_index, point3f *result);
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
long pathfinding_get_current_block(void);
long actor_choose_animation_mode(long actor_index);
bool unit_animation_get_current_names(long object_index, long *first, long *second);
byte unit_animation_supports_weapon(long unit_index, long mode, long weapon_class, long weapon_type);
long unit_inventory_weapon_index(long unit_index, short weapon_index);
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *creation);
bool __stdcall unit_give_weapon(long unit_index, long weapon_index, short mode);
bool actor_request_animation(long actor_index, long animation, long const *target);
bool actor_resolve_direction(long actor_index, s_actor_direction_specification *specification,
	bool aiming, vector3f *direction, bool *has_aim_position, point3f *aim_position);
real vector3f_normalize_get_length(vector3f *v);
real normalize2d(point2f *v);
long game_time_seconds_to_ticks(real seconds);
void actor_update_path_location(long actor_index);
bool path_can_use_ground_contact(long object_index);
bool path_node_vector_from_world(short output_index, vector3f const *vector, vector3f *out);
point3f *path_point_get_world_position(s_path_node_position const *point, point3f *out);
void unit_snap_facing_to_axis(vector3f const *reference, vector3f const *direction, vector3f const *fallback,
	bool three_dimensional, vector3f *result, short *axis_index);
void actor_estimate_braking_travel(long actor_index, real *stopping_distance, real *round_trip_distance);
bool actor_approach_perch(long actor_index, vector3f *facing, short *unknown);
bool actor_build_path_settings(long actor_index, s_path_settings *settings);
bool path_can_climb_height(point3f const *start, point3f const *end, s_path_settings const *settings);
bool actor_try_jump_to_point(long actor_index, signed char const *types, point3f const *target, bool force);
bool path_align_animation_starts(long actor_index, long mode, long set, long target_mode, long target_set,
	point3f const *position, vector3f const *forward, point3f *out_position,
	long *location, vector3f *out_forward, long *node_index);
void pathfinding_get_sector_up(vector3f *vector, long flags);
long path_probe_ground_along_axis(vector3f const *up, point3f const *point, long *unknown, s_collision_test_result *collision);
bool __stdcall actor_try_obstacle_transition(long actor_index, short type, bool allow_jump, vector3f *direction_out,
	short *type_out, vector3f *movement_out);
bool path_choose_leap_marker(long actor_index, long object_index, real distance, void *path, point3f *point);
void actor_remember_transition_object(long actor_index, long value);
bool actor_has_uninterruptible_animation(long actor_index);
bool ai_dialogue_request_actor_line(short type, long actor_index, s_ai_event_payload const *data, long target_index, long unknown);
void actor_request_jump(long actor_index);
union vector2f;
extern vector2f *g_real_math_unit_i2d;

/* The actor's pending jump (has_pending_jump and what follows it in s_actor_view). The two distances become
   the horizontal and the vertical speed of the jump. */
struct s_actor_path_jump
{
	bool pending;
	bool uses_preparation_animation;
	bool has_direction;
	byte unknown03;
	point2f direction;
	real minimum_distance;
	real maximum_distance;
};

/* The actions of a unit, which start at the offset stored at its +0x346. value is the pose mode. */
struct s_unit_action_view
{
	byte unknown00[0x36];
	short value;
};

/* The object in the actor's way (blocking_object_index and obstacle_action in s_actor_view). type is what to
   do about it: 1 jump over it, 3 vault over it, 4 leap at one of its markers, 5 climb onto it. */
struct s_actor_target_view
{
	long object_index;
	short type;
};

/* The ai properties in an object's tag. */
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
		short character_kind;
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
		byte axis_override[2];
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
			bool should_pass_through;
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
				s_actor_point_entry path_entries[4];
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
			short fire_delay_ticks;
			bool has_jump_velocity;
			byte unknown623;
			real jump_direction_x;
			byte unknown628[0x62c - 0x628];
			real horizontal_jump_speed;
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
static inline void actor_path_jump_pending(s_actor_path_jump *jump, point2f const *direction, real distance)
{
	jump->pending = true;
	jump->has_direction = true;
	jump->direction = *direction;
	jump->minimum_distance = distance;
	jump->maximum_distance = distance;
}

/* The same as normalize3d, with the squares in locals of their own to match the original's code. */
static __inline real norm2_(vector3f *v)
{
	real i2 = v->i * v->i, j2 = v->j * v->j, k2 = v->k * v->k;
	real m = (real)sqrt(i2 + j2 + k2);
	if (!(fabs(m) < 0.0001f))
		vector3f_scale(v, 1.f / m, v);
	else
		m = 0.f;
	return m;
}

// Steers toward the path point given by the offset input. The walking axis in type_out is 0 forward,
// 1 backward, 2 right or 3 left. The throttle in movement_out uses forward and left as positive axes.
// When steering, turning tells whether the actor must turn in place before walking.
// @retail 0x1f6090
void __stdcall actor_update_biped_movement(long actor_index, vector3f const *input, vector3f *facing_out,
	short *type_out, vector3f *movement_out, bool *turning, bool *reached)
{
	s_actor_movement_block const *block =
		(s_actor_movement_block const *)character_movement_settings_get(actor_get(actor_index)->character_index);
	s_movement_actor *actor = (s_movement_actor *)actor_get(actor_index);
	short override_axis = *(short *)actor->orders.axis_override;
	short axis = actor->control.movement.direction.movement_axis;
	vector3f facing = actor->input.forward;
	vector3f throttle = *g_real_math_zero_vector3d;
	real scale = 1.0f;
	real threshold = 0.8660254f;
	bool last = false;
	s_actor_path_entry *entry = NULL;
	s_unit_action_view const *action;
	long sector_index;
	s_pathfinding_data *pathfinding;

	vector3f v = *input;
	v.k = 0.0f;
	real distance = norm2_(&v);
	if (distance == 0.0f)
		v = actor->input.forward;

	real radius;
	if (block)
	{
		radius = block->arrival_radius > 0.05f ? block->arrival_radius : 0.05f;
	}
	else
	{
		radius = 0.2f;
	}

	/* Except on vertical climbs, reached first tests horizontal distance against the arrival radius
	   (at least 0.05 units, or 0.2 without movement settings). Path actions can change it below. */
	if (actor->control.path.has_valid_path && actor->control.path.route_status == 1)
	{
		entry = (s_actor_path_entry *)&actor->control.path.steps.path_entries[actor->control.path.steps.path_index];
		last = actor->control.path.steps.path_index == actor->control.path.steps.path_count - 1;
		if (entry->type != 2)
			*reached = radius > distance;
	}
	else
	{
		*reached = false;
	}

	/* In aggressive pursuit the actor tries the flinch once (request 0x33) and asks for dialogue on success. */
	if (actor->requests.kick.is_pursuing_aggressively && !actor->requests.kick.has_resolved_flinch && !movement_actor_unit_busy(actor) &&
		!actor->input.unit.is_airborne && !actor->requests.kick.is_flying)
	{
		if (unit_action_get_pose_mode(actor->identity.unit.unit_index).value == 0)
		{
			if (unit_request_by_type(actor->identity.unit.unit_index, 0x33))
				unit_dialogue_request_entry(NONE, 0x10, actor->identity.unit.unit_index, 0xd, NULL);
			actor->requests.kick.has_resolved_flinch = true;
		}
	}

	/* The actions to get going: leave a pose (request 0x27), take off again from one (0x28), take off (0x2c),
	   or start a vertical climb (0x22). */
	if (!*reached && block && !movement_actor_unit_busy(actor) && actor_is_following_path(actor_index))
	{
		byte *unit = (byte *)object_get(actor->identity.unit.unit_index);
		action = (s_unit_action_view const *)(unit + *(short *)(unit + 0x346));

		bool busy = action->value == 6 || action->value == 7;
		if (busy)
		{
			unit_request_by_type(actor->identity.unit.unit_index, 0x27);
		}
		else if ((actor->orders.move.goal_type == 6 || actor->orders.move.goal_type == 5 || actor->orders.move.goal_type == 3) &&
			!actor->requests.kick.is_flying && (block->flags & 0x20))
		{
			if (action->value == 5)
				unit_request_by_type(actor->identity.unit.unit_index, 0x28);
			else if (!actor->input.unit.is_airborne)
				unit_request_by_type(actor->identity.unit.unit_index, 0x2c);
			actor->control.movement.state.is_moving = false;
		}
		else if (entry->type == 2)
		{
			long surface_index = entry->surface_index;
			if (surface_index != NONE && !actor->input.unit.is_airborne)
			{
				if (action->value == 5)
				{
					point3f position;
					vector3f forward;
					object_get_world_position(actor->identity.unit.unit_index, &position);
					object_get_facing_in_world(actor->identity.unit.unit_index, &forward, NULL);
					s_request_move request;
					request.type = 0x22;
					request.point = position;
					request.direction = *(point2f *)&forward;
					request.is_immediate = true;
					unit_request_dispatch(actor->identity.unit.unit_index, (s_unit_request *)&request);
				}
				else if (action->value == 0)
				{
					s_actor_path_surface *surface = (s_actor_path_surface *)
						((s_pathfinding_data *)pathfinding_get_current_block())->surfaces + surface_index;
					if (surface->vertex_or_vertical_mode == 2)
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
						request.type = 0x22;
						request.point = *start;
						request.direction = *(point2f *)end;
						request.is_immediate = false;
						unit_request_dispatch(actor->identity.unit.unit_index, (s_unit_request *)&request);
					}
				}
				else
				{
					unit_request_by_type(actor->identity.unit.unit_index, 0x27);
				}
			}
			actor->control.movement.state.is_moving = false;
		}
		else if (entry->type == NONE && action->value == 5)
		{
			byte const *other = (byte const *)character_general_settings_get(actor->identity.character_index);
			if (!TEST_FIELD_BIT(block->flags & 0x20) && (!other || !TEST_FIELD_BIT(*other & 2)))
				unit_request_by_type(actor->identity.unit.unit_index, 0x27);
			else
				unit_request_by_type(actor->identity.unit.unit_index, 0x28);
		}
	}

	/* On foot, if mode 0x4000089 lacks an animation for the current weapon, try to replace the weapon
	   with the one in the retreat settings (+0x48). Fall back to mode 0x6000086 if no weapon changes. */
	long mode = actor_choose_animation_mode(actor_index);
	if (mode == 0x4000089)
	{
		if (actor->input.unit.seat.vehicle_index == NONE)
		{
			long unit_index = actor->identity.unit.unit_index;
			long first;
			long second;
			if (unit_animation_get_current_names(unit_index, &first, &second) && first != mode &&
				!unit_animation_supports_weapon(unit_index, mode, 0x7000101, 0x7000101))
			{
				bool armed = false;
				long weapon_index = unit_inventory_weapon_index(actor->identity.unit.unit_index,
					*((signed char const *)((s_object_header_view *)g_object_headers->data)[actor->identity.unit.unit_index & 0xffff].object + 0x212));
				if (weapon_index != NONE)
				{
					byte const *element = (byte const *)actor_get_character_retreat_settings(actor_index);
					if (element)
					{
						long tag_index = *(long const *)(element + 0x48);
						if (tag_index != NONE && object_get(weapon_index)->tag_index != tag_index)
						{
							long placement[0xc4 / 4];
							object_placement_set_defaults(placement, tag_index, actor->identity.unit.unit_index, NULL);
							long object_index = object_new_from_placement(placement);
							if (object_index != NONE && unit_give_weapon(actor->identity.unit.unit_index, object_index, 4))
								armed = true;
						}
					}
				}
				if (!armed)
					mode = 0x6000086;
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
		actor->control.movement.direction.movement_axis = 0;
		actor->control.animation.flags.can_look_freely = actor->identity.character_kind == 0xf || actor->input.unit.seat.weapon_holder_index != NONE;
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
		actor->control.leap.fire_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 2.0f);

		bool play = true;
		bool valid = true;
		if (actor->control.animation.pending.requires_facing_alignment)
		{
			vector3f direction;
			play = false;
			valid = false;
			if (actor->control.aim.override_ticks > 0 && actor->control.aim.override_priority >= 1 &&
				actor_resolve_direction(actor_index, (s_actor_direction_specification *)actor->control.aim.temporary_look_target, false, &direction, NULL, NULL))
			{
				direction.k = 0.0f;
				if (vector3f_normalize_get_length(&direction) > 0.0f)
				{
					valid = true;
					play = dot3f(&actor->input.forward, &direction) > 0.98f;
				}
			}
		}
		if (play)
		{
			actor_request_animation(actor_index, actor->control.animation.pending.pending_animation, NULL);
			actor->control.animation.pending.pending_animation = 0;
			actor->control.animation.pending.requires_facing_alignment = false;
		}
		else if (!valid)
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
		action = (s_unit_action_view const *)(unit + *(short const *)(unit + 0x346));
		if (action->value != 0)
		{
			actor->control.movement.state.is_moving = false;
			actor->control.animation.flags.can_look_freely = false;
		}
		else if (actor->output.animation_mode == 0x6000084)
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
		else if (actor->output.animation_mode != 0x6000086 || (block && TEST_FIELD_BIT(block->flags & 2)))
		{
			actor->control.movement.state.has_movement_aim = false;
		}
	}

	if (actor->timers.firing_line_crouch_ticks > 0)
	{
		actor->output_flags.crouches_at_rest = true;
		actor->output_flags.crouches_while_moving = true;
	}
	if (actor->output_flags.requests_precise_facing)
		actor->control.animation.flags.requires_precise_facing = true;

	if (actor->control.movement.state.is_moving && !actor->control.movement.state.has_reached_waypoint)
	{
		/* Weaving: the direction swings by the angle in the retreat settings (+0x38) to one side, then to the
		   other, in the time given there (+0x3c). The angle shrinks from 1.6 units before the point on, and
		   the weaving ends at 0.8. If the way is blocked, the swing starts anew. */
		if (actor->orders.throttle.should_weave && distance > 0.8f)
		{
			byte const *element = (byte const *)actor_get_character_retreat_settings(actor_index);
			if (element && *(real const *)(element + 0x3c) > 0.0f && *(real const *)(element + 0x38) > 0.0f &&
				(actor_update_path_location(actor_index), actor->input.path_location.sector_index != NONE))
			{
				real angle = *(real const *)(element + 0x38);
				vector3f turned = v;
				long ticks = game_time_seconds_to_ticks(*(real const *)(element + 0x3c));
				if (1.6f > distance)
					angle = (distance - 0.8f) * angle * 1.25f;
				short half = (short)(actor->control.weave.weave_ticks * 2 / (short)ticks);
				if (half == 1)
					angle = -angle;
				else if (half > 1)
					actor->control.weave.weave_ticks = 0;
				vector3d_rotate_about_axis(&turned, g_real_math_up3d, (real)sin(angle), (real)cos(angle));

				vector3f direction;
				path_node_vector_from_world(actor->input.path_location.point.output_index, &turned, &direction);
				s_sector_trace_result trace;
				sector_index = actor->input.path_location.sector_index;
				pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
				path_trace_sectors(pathfinding, &actor->input.path_location.point.point,
					sector_index, NONE, &direction, 0.5f, NULL, (s_path_trace_result *)&trace);
				if (trace.blocked)
				{
					actor->control.weave.weave_ticks = 0;
				}
				else
				{
					copy_vector(&v, &turned);
					actor->control.weave.weave_ticks++;
					threshold = -0.2f;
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
		if (override_axis >= 0 && override_axis <= 3)
		{
			axis = override_axis;
			switch (override_axis)
			{
			case 0:
				facing.i = v.i;
				facing.j = v.j;
				facing.k = v.k;
				break;
			case 1:
				facing.i = -v.i;
				facing.j = -v.j;
				facing.k = v.k;
				break;
			case 2:
				facing.i = -v.j;
				facing.j = v.i;
				facing.k = v.k;
				break;
			case 3:
				facing.i = v.j;
				facing.j = -v.i;
				facing.k = v.k;
				break;
			default:
				/* The range is tested above. Written this way to match the original's code. */
				__assume(0);
			}
		}
		else
		{
			if (distance > 0.8f && threshold > 0.0f)
				threshold = 0.0f;
			if (actor->control.movement.state.has_movement_aim)
			{
				unit_snap_facing_to_axis(input, &actor->control.movement.direction.movement_aiming_direction, &actor->input.forward, false, &facing, &axis);
			}
			else
			{
				facing = v;
				axis = 0;
			}
		}

		/* The actor walks once the cosine between its forward axis and the facing is above the threshold.
		   Something in the way within 0.4 units raises the threshold; an edge to jump from just ahead
		   prepares a jump. */
		real dot = dot3f(&actor->input.forward, &facing);
		if (actor->control.movement.is_turning_in_place && !(threshold > 0.99f))
			threshold = 0.99f;
		bool moving = dot > threshold;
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
					case 0:
						direction.i = forward->i;
						direction.j = forward->j;
						direction.k = forward->k;
						break;
					case 1:
						direction.i = -forward->i;
						direction.j = -forward->j;
						direction.k = forward->k;
						break;
					case 2:
						direction.i = forward->j;
						direction.j = -forward->i;
						direction.k = forward->k;
						break;
					case 3:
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
							sector_index, NONE, &converted, 0.4f, NULL, (s_path_trace_result *)&trace))
						{
							if (!(threshold > 0.95f))
								threshold = 0.95f;
							moving = dot > threshold;
						}
						if (trace.has_jump_transition && block->radius * 1.5f > trace.jump_transition_distance && trace.jump_transition_distance > 0.0f)
							actor_path_jump_pending(&actor->orders.jump, (point2f const *)&direction, 0.75f);
					}
				}
			}
		}

		/* Slow down within braking distance unless passing through. Half throttle overrides braking. */
		real stopping;
		real round_trip;
		actor_estimate_braking_travel(actor_index, &stopping, &round_trip);
		if (!actor->orders.move.should_pass_through && stopping > distance)
		{
			if (distance > round_trip + 0.05f && stopping > round_trip)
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
			case 0:
				throttle.i = 1.0f;
				break;
			case 1:
				throttle.i = -1.0f;
				break;
			case 2:
				throttle.j = -1.0f;
				break;
			case 3:
				throttle.j = 1.0f;
				break;
			default:
				/* No other axis comes here. The empty statement matches the original's code. */
				do {} while (false);
			}
			if (actor->orders.throttle.uses_half_throttle)
				scale = 0.5f;
			if (block && block->maximum_scale > 0.0f && scale > block->maximum_scale)
				scale = block->maximum_scale;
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

	*type_out = axis;
	*facing_out = facing;
	*movement_out = throttle;
	bool handled = actor_approach_perch(actor_index, facing_out, type_out);

	/* Entering the destination sector counts as reaching a jump point. For a ledge, accepting the
	   climb or jump request already counts as reaching it. */
	s_movement_actor *current = (s_movement_actor *)actor_get(actor_index);
	if (current->control.path.has_valid_path && current->control.path.route_status == 1 && !movement_actor_unit_busy(actor) &&
		!handled && entry->type != NONE)
	{
		pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
		s_actor_path_surface *surface = NULL;
		handled = true;
		if (entry->surface_index != NONE && pathfinding)
			surface = (s_actor_path_surface *)pathfinding->surfaces + entry->surface_index;

		bool moved = false;
		switch (entry->type)
		{
		case 1:
		case 6:
		{
			actor_update_path_location(actor_index);
			*facing_out = v;
			*type_out = 0;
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
				if (v.j * actor->input.forward.j + v.i * actor->input.forward.i > 0.95)
					lined_up = true;
			}
			else if (unit_action_get_pose_mode(actor->identity.unit.unit_index).value == 5)
			{
				lined_up = true;
			}
			if (!lined_up || (surface && surface->type == 1 && TEST_FIELD_BIT(surface->flags & 1)))
			{
				actor->control.movement.state.is_moving = false;
				break;
			}

			point3f point;
			path_point_get_world_position(&entry->point, &point);
			point3f target = point;
			bool crossing = surface && surface->source_output != surface->destination_output;
			if (entry->type == 6)
			{
				if (path_align_animation_starts(actor_index, 0x11000555, 0x5000049, 0x6000086, 0x800001e,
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
			moved = actor_try_jump_to_point(actor_index, surface ? surface->types : NULL, &target, !crossing);
			if (moved)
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
				actor_path_jump_pending(&actor->orders.jump, (point2f const *)&v, 1.5f);
				moved = true;
			}
			break;
		}
		case 5:
			if (actor->control.movement.state.is_moving)
			{
				actor_update_path_location(actor_index);
				*facing_out = v;
				*type_out = 0;
				*movement_out = *g_real_math_zero_vector3d;
				actor->control.animation.flags.requires_precise_facing = true;
				actor->control.animation.flags.can_look_freely = false;
				*reached = false;
				if (v.j * actor->input.forward.j + v.i * actor->input.forward.i > 0.95)
				{
					s_path_settings settings;
					actor_build_path_settings(actor_index, &settings);
					point3f const *vertices = pathfinding->vertices;
					point3f const *end = &vertices[surface->second_vertex];
					if (path_can_climb_height(&actor->input.position, end, &settings))
					{
						s_request_vector request;
						request.type = 0x2b;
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

		/* A jump of type 6 ends on a perch: notes the place and the normal of its ground for four seconds,
		   for actor_approach_perch. */
		if (moved && entry->type == 6 && !actor->input.unit.is_airborne)
		{
			s_pathfinding_node const *node = &pathfinding->nodes[entry->node_index];
			s_actor_landing_collision collision;
			point3f entry_point;
			vector3f up;
			collision.prefix.surface_type_index = NONE;
			path_point_get_world_position(&entry->point, &entry_point);
			pathfinding_get_sector_up(&up, (short)node->flags);
			if (path_probe_ground_along_axis(&up, &entry_point, NULL, &collision.prefix) != NONE)
			{
				vector3f const *normal = (vector3f const *)((byte const *)&collision.prefix + 0x28);
				vector3f vector;
				if (!path_node_vector_from_world(entry->point.output_index, normal, &vector))
					vector = *normal;
				actor->control.leap.landing.perch_expiration_time = g_game_time_globals->game_time + g_game_time_globals->ticks_per_second * 4;
				actor->control.leap.landing.perch_position = entry->point;
				actor->control.leap.landing.perch_normal = vector;
			}
		}
	}

	/* For a type 1 obstacle, aim twice as far ahead as its center projects along the path.
	   A type 4 leap aims at a marker on the object instead. */
	if (block && actor->control.target.object_index != NONE)
	{
		point3f target;
		s_actor_target_view *target_record = &actor->control.target;
		if ((block->marker_flags & 0x1803) && target_record->object_index != NONE &&
			!movement_actor_unit_busy(actor) && actor->control.movement.state.is_moving)
		{
			if (target_record->type == 3)
				handled = actor_try_obstacle_transition(actor_index, 3, true, facing_out, type_out, movement_out);
			else if (target_record->type == 5)
				handled = actor_try_obstacle_transition(actor_index, 5, false, facing_out, type_out, movement_out);
		}
		if (!handled)
		{
			bool approached = false;
			if (target_record->type == 1 && !movement_actor_unit_busy(actor) && actor->control.movement.state.is_moving)
			{
				s_slot_object_view *object = object_get(target_record->object_index);
				vector3f offset;
				vector3d_from_points3d(&actor->input.position, &object->bounds_center, &offset);
				real length = vector3f_normalize_get_length(&offset);
				if (length > 0.0f && block->radius * 2.0f + object->bounds_radius > length)
				{
					real along = dot3f(&offset, &v) * length;
					if (along > 0.0f)
					{
						approached = true;
						if (dot3f(&v, &actor->input.forward) > 0.99f)
						{
							short shift = 1;
							s_object_definition const *definition = (s_object_definition const *)g_tag_instances[object->tag_index & 0xffff].bytes;
							if (definition->ai_properties.count > 0)
							{
								s_object_ai_properties const *properties = (s_object_ai_properties const *)definition->ai_properties.address;
								if (properties->size > 0)
								{
									short limited = (properties->size > 6 ? 6 : properties->size) - 1;
									if (limited > 1)
										shift = limited;
								}
							}
							signed char types = (signed char)(1 << shift);
							real reach = along * 2.0f;
							target.x = reach * v.i + actor->input.position.x;
							target.y = reach * v.j + actor->input.position.y;
							target.z = reach * v.k + actor->input.position.z;
							if (actor_try_jump_to_point(actor_index, &types, &target, true))
							{
								actor_remember_transition_object(actor_index, target_record->object_index);
								target_record->object_index = NONE;
								target_record->type = NONE;
							}
						}
						else
						{
							*facing_out = v;
							*type_out = 0;
							*movement_out = *g_real_math_zero_vector3d;
							actor->control.animation.flags.requires_precise_facing = true;
							actor->control.animation.flags.can_look_freely = false;
							actor->control.movement.state.is_moving = false;
						}
					}
				}
			}
			if (!approached && (block->marker_flags & 0xe0) && target_record->type == 4 &&
				!movement_actor_unit_busy(actor) && actor->control.movement.state.is_moving)
			{
				s_object_marker marker;
				if (path_choose_leap_marker(actor_index, target_record->object_index, block->radius, &marker, &target))
				{
					vector3f offset;
					vector3d_from_points3d(&actor->input.position, &target, &offset);
					real length = magnitude3d(&offset);
					if (length > 0.0f &&
						block->radius * 2.0f + object_get(target_record->object_index)->bounds_radius > length &&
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

	/* With movement flag 8 and alert state 3 or higher, the actor can jump toward the last point
	   from over 2 units away. More than three seconds must pass between these attempts. */
	if (actor->control.movement.state.is_moving && last && actor->control.target.object_index == NONE && !actor->orders.jump.pending &&
		block && TEST_FIELD_BIT(block->flags & 8) && actor->state.alert_state >= 3 && distance > 2.0f &&
		g_game_time_globals->game_time - actor->output.last_jump_attempt_time > g_game_time_globals->ticks_per_second * 3)
	{
		point3f target;
		vector3f_add(input, (vector3f const *)&actor->input.position, (vector3f *)&target);
		actor_try_jump_to_point(actor_index, NULL, &target, false);
		actor->output.last_jump_attempt_time = g_game_time_globals->game_time;
	}

	/* The pending jump, with its preparation (request 0x30) if one is wanted. */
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
			request.type = 0x30;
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
				ai_dialogue_request_actor_line(0x5a, actor_index, NULL, NONE, -1);
				jumped = true;
			}
		}
		if (!jumped)
			actor_request_jump(actor_index);
		if (actor->orders.jump.has_direction)
		{
			actor->control.leap.has_jump_velocity = true;
			*(point2f *)&actor->control.leap.jump_direction_x = actor->orders.jump.direction;
			*(point2f *)&actor->control.leap.horizontal_jump_speed = *(point2f const *)&actor->orders.jump.minimum_distance;
		}
	}
}
