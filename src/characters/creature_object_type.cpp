// @flags /O2 /Gr /arch:SSE
/* The creature object type: small creatures that a swarm or a flock can control. This file creates and updates
   them, chooses their animations, turns, moves and pushes them, and lets them strike and cling to bipeds. It also
   gives the position of a creature's head and the facing of any object in the world.
   A swarm is the creatures that one AI actor controls. A flock steers its members together.
   Start at creature_update, near the end. After physics, creature_late_update handles swarm leaps, ground
   contact and kill volumes (lethal regions of the map). g_object_type_creature, at the end, hands these
   functions to the object system. */

#include "tag_groups.h"
#include "collision_flags.h"
#include "object_kinds.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "creature_datum.h"
#include "object_tag_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "real_math_types.h"
#include <string.h>
#include "object_markers.h"
#include "animation_state.h"
#include "object_queries.h"
#include <math.h>
#include "vector_products.h"
#include "normalize3d.h"

#include "object_attachment.h"
#include "object_transforms.h"
#include "game_physlib_world.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"
#include "vector_magnitudes.h"
#include "creature_object_type.h"
#include "character_physics_flight.h"
#include "motion_smoothing.h"
#include "vector_basis_and_quaternion.h"
#include "vector_angle_and_perpendicular.h"
#include "object_dispatch.h"
#include "damage.h"
#include "swarm_update.h"
#include "object_velocity_change.h"
#include "machine_object_type.h"
#include "character_motion_and_contacts.h"
#include "kill_volumes.h"
#include "physlib_components.h"
#include "game_allegiances.h"
#include "collision_queries.h"
#include "collision_result.h"
#include "character_physics_move.h"
#include "game_engine_defaults.h"
#include "object_base_type.h"
#include "object_velocities.h"
#include "object_placement_data.h"
#include "object_lifecycle.h"
#include "damage_report.h"
#include "character_physics_records.h"
#include "physics_globals.h"
#include "unit_record.h"
#include "unit_object_type.h"
#include "biped_platform_contact.h"
#include "unit_animation_control.h"

// The k_creature_ masks belong to s_creature_flags and the k_control_ masks to s_creature_control_request::flags.
// _creature_speed_scaled is a value of the request's speed_mode.
enum
{
	k_creature_controlled_flag = 1,
	_creature_playing_request_bit = 1,
	k_creature_playing_request_flag = 1 << _creature_playing_request_bit,
	k_creature_input_motion_flag = 0x10,
	k_creature_airborne_flag = 0x20,
	_creature_slipping_bit = 8,
	k_creature_slipping_flag = 1 << _creature_slipping_bit,
	k_creature_initial_airborne_flags = k_creature_airborne_flag | k_creature_contact_airborne_flag,

	k_control_animation_requested = 1,
	_control_animation_option_bit = 1,
	k_control_allow_move_animation = 4,
	k_control_can_attack = 8,
	k_control_has_pending_velocity = 0x10,
	_creature_speed_scaled = 1
};

// The creature tag is the map's definition of the creature. The first two bits belong to its own flags and the
// third to the flags of its physics. The other values have nothing to do with the tag.
enum
{
	_creature_dies_on_shield_bit = 4,
	_creature_attaches_on_hit_bit = 5,
	k_creature_physics_flying_bit = 4,
	k_force_velocity_update = 1,
	k_maximum_contact_ticks = 0xfe
};

enum
{
	k_creature_strike_candidate_count = 16
};

#define k_creature_flight_turn_threshold 0.9f
#define k_creature_up_acceleration_scale 2.0f
#define k_creature_facing_dot_threshold 0.9999f
#define k_creature_impulse_spin_radians 1.5707964f
#define k_creature_contact_delay_seconds 0.15f
#define k_creature_long_contact_delay_scale 3.0f
#define k_creature_minimum_strike_speed 0.0001f
#define k_creature_strike_extra_reach 0.1f
#define k_creature_initial_hit_fraction 3.402823466e+38f
#define k_creature_damage_interval_seconds 0.2f
#define k_creature_bounce_scale 1.7f
#define k_creature_minimum_bounce_speed 0.4f

// Returns 1 while an explicit animation request is active, otherwise 0.
// The request can remain active after its animation ends.
// @retail 0x118f70
byte creature_is_playing_request(long object_index)
{
	s_creature_datum *object = CREATURE_GET(object_index);
	byte flags = (byte)object->flags.value;
	flags >>= (long)_creature_playing_request_bit;
	flags &= 1;
	return flags;
}

// Marks the creature as pushed. Walking physics treats the push as an external force
// until creature_update clears the flag.
// @retail 0x119250
void creature_mark_pushed(long object_index)
{
	s_creature_datum *object = CREATURE_GET(object_index);
	s_creature_flags *flags = &object->flags;
	flags->was_pushed = true;
}

// Sets or clears just the creature state bits selected by mask.
PRIVATE __forceinline void creature_flags_set(s_creature_flags *flags, word mask, bool enabled)
{
	if (enabled)
		flags->value |= mask;
	else
		flags->value &= ~mask;
}

// The control, movement and default request helpers are separate calls to match the original's code.
__declspec(noinline) void creature_set_controlled(long object_index, bool enabled);

// Enables or disables control requests for the creature. Always disables them on a dead creature.
// @retail 0x118fe0
void creature_set_controlled(long object_index, bool enabled)
{
	s_creature_datum *object = CREATURE_GET(object_index);
	if (TEST_FIELD_BIT(object->body_depleted))
		enabled = false;
	creature_flags_set(&object->flags, k_creature_controlled_flag, enabled);
}

__declspec(noinline) bool creature_should_force_velocity_update(long object_index);

// Returns true if a living creature needs a forced velocity update because it is flagged
// airborne or has nonzero input velocity. Its actual speed plays no part in this test.
// @retail 0x119bc0
bool creature_should_force_velocity_update(long object_index)
{
	s_creature_datum *object = CREATURE_GET(object_index);
	bool result = false;
	if (!TEST_FIELD_BIT(object->body_depleted) &&
		(TEST_FIELD_BIT(object->flags.is_airborne) || TEST_FIELD_BIT(object->flags.has_input_motion)))
		result = true;
	return result;
}

__declspec(noinline) void creature_control_set_defaults(s_creature_control_request *request);

// Sets a control request to its defaults: the default mode and the idle animation, facing along x and
// upright.
// @retail 0x118f90
void creature_control_set_defaults(s_creature_control_request *request)
{
	memset(request, 0, sizeof(*request));
	request->animation_mode = _animation_mode_default;
	request->animation_name = _animation_idle;
	request->forward = *g_real_math_forward3d;
	request->up = *g_real_math_up3d;
}

// Chooses the name of a movement animation from the direction of the move. Other requests pass through unchanged.
// request must point to a short s_creature_animation_request. This helper tests a whole
// byte for uses_move_animation where the full control request packs several flags.
// Unattached airborne walkers and fallen creatures use rising for upward motion and airborne otherwise.
// For other creatures, idle and the four directions select a name. An unknown direction or
// _movement_direction_none leaves the name unchanged.
// @retail 0x119500
void creature_choose_move_animation(long object_index, long direction, s_creature_control_request *request)
{
	if (request->uses_move_animation)
	{
		s_creature_datum *object = CREATURE_GET(object_index);
		if (TEST_FIELD_BIT(object->flags.is_airborne) &&
			(object->mode == _biped_physics_walking || object->mode == _biped_physics_fallen) &&
			object->parent_index == NONE)
		{
			if (object->linear_velocity.k > 0.0f)
				request->animation_name = _animation_rising;
			else
				request->animation_name = _animation_airborne;
			return;
		}
		switch (direction)
		{
		case _movement_direction_idle:
			request->animation_name = _animation_idle;
			break;
		case _movement_direction_right:
			request->animation_name = _animation_move_right;
			break;
		case _movement_direction_left:
			request->animation_name = _animation_move_left;
			break;
		case _movement_direction_forward:
			request->animation_name = _animation_move_forward;
			break;
		case _movement_direction_back:
			request->animation_name = _animation_move_back;
			break;
		}
	}
}

/* Gives the creature's up vector in world space. An attached creature keeps it relative to a node of its parent. */
PRIVATE __forceinline void creature_get_world_up(long object_index, vector3f *up)
{
	s_creature_datum *object = CREATURE_GET(object_index);
	if (object->parent_index == NONE)
		*up = object->up;
	else
	{
		s_object_common_datum *parent = OBJECT_DATUM_AT(object->parent_index);
		transform4x3f *matrix = (transform4x3f *)((byte *)parent + parent->node_matrices_offset +
			object->attached_node_index * (long)sizeof(transform4x3f));
		real i = object->up.i, j = object->up.j, k = object->up.k;
		up->i = matrix->up.i * k + matrix->left.i * j + matrix->forward.i * i;
		up->j = matrix->up.j * k + matrix->left.j * j + matrix->forward.j * i;
		up->k = matrix->up.k * k + matrix->left.k * j + matrix->forward.k * i;
	}
}

// Turns the creature toward the requested facing. Flight steering can adjust the heading
// or hold it near rest. Other creatures also correct their tilt.
// @retail 0x1197b0
void creature_update_facing(long object_index)
{
	s_creature_datum *object = CREATURE_GET(object_index);
	s_creature_definition *definition =
		(s_creature_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	if ((bool)((definition->physics.flags >> k_creature_physics_flying_bit) & 1))
	{
		character_physics_steer_flight(object_index, &definition->physics.flying_physics, &object->request.forward,
			&object->request.throttle, k_creature_flight_turn_threshold, &object->bank_angle);
	}
	else
	{
		vector3f turn_velocity;
		vector3f up, new_forward;
		vector3f *object_up;
		{
			vector3f target_up, target_left, basis_forward, left;

			// Zero turn rate and acceleration select the requested forward vector immediately.
			real max_turn_rate = definition->max_turn_rate;
			real acceleration = definition->acceleration;
			if (object->request.speed_mode == _creature_speed_scaled)
			{
				max_turn_rate *= definition->speed_scale;
				acceleration *= definition->speed_scale;
			}
			vector3f forward;
			if (max_turn_rate == 0.0f && acceleration == 0.0f)
			{
				forward = object->request.forward;
				turn_velocity = *g_real_math_zero_vector3d;
			}
			else
			{
				object_get_facing_vector(object_index, &forward);
				turn_velocity = object->turn_velocity;
				vector3f_turn_with_acceleration(&forward, &object->request.forward, g_game_time_globals->seconds_per_tick,
					&turn_velocity, max_turn_rate, acceleration);
			}

			// Bring the current and requested up vectors into the plane perpendicular to forward.
			/* The assignments to object_up and object_forward are placed to match the original's code. */
			object_up = &object->up;
			vector3f tilt_velocity = *g_real_math_zero_vector3d;
			creature_get_world_up(object_index, &up);
			axes_from_forward_and_up(&forward, &object->request.up, &new_forward, &target_left, &target_up);
			axes_from_forward_and_up(&forward, &up, &basis_forward, &left, &up);
			if (vector3f_angle_between(&target_up, &up) > max_turn_rate * g_game_time_globals->seconds_per_tick)
			{
				vector3f_turn_with_acceleration(&up, &target_up, g_game_time_globals->seconds_per_tick,
					&tilt_velocity, max_turn_rate, acceleration * k_creature_up_acceleration_scale);
				axes_from_forward_and_up(&forward, &up, &basis_forward, &left, &up);
			}
			else
				up = target_up;
		}

		// Movement callbacks can adjust the proposed axes. They take the addresses as longs.
		// Even after an immediate turn, the creature keeps its old axes if both changes are small.
		vector3f *object_forward = &object->forward;
		{
			point3f position = object->position;
			object_dispatch_adjust_move(object_index, (long)&position, (long)&new_forward, (long)&up);
		}
		if (dot3f(object_up, &up) < k_creature_facing_dot_threshold ||
			dot3f(object_forward, &new_forward) < k_creature_facing_dot_threshold)
		{
			*object_up = up;
			*object_forward = new_forward;
			object_request_late_update(object_index);
		}
		object->turn_velocity = turn_velocity;
	}
}

// Adds the impulse to the root object's linear velocity and gives the result to the creature.
// The root is the topmost parent or the creature itself.
// Dead creatures, flyers and surface-following creatures can also gain a random spin
// about a horizontal axis perpendicular to the impulse.
// @retail 0x119020
void creature_apply_impulse(long object_index, vector3f const *impulse)
{
	s_creature_datum *object = CREATURE_GET(object_index);
	s_creature_definition *definition =
		(s_creature_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	object_set_physics_at_rest(object_index, false);
	vector3f velocity_before_impulse;
	object_root_read_velocities(object_index, &velocity_before_impulse, NULL);
	vector3f velocity;
	velocity.i = impulse->i + velocity_before_impulse.i;
	velocity.j = impulse->j + velocity_before_impulse.j;
	velocity.k = impulse->k + velocity_before_impulse.k;
	if (TEST_FIELD_BIT(object->body_depleted) ||
		(bool)((definition->physics.flags >> k_character_physics_follows_surfaces_bit) & 1) ||
		object->mode == _biped_physics_flying)
	{
		vector3f axis;
		cross3f(g_real_math_up3d, impulse, &axis);
		vector3f_normalize_get_length(&axis);
		real axis_i = axis.i;
		real fraction = random_next_real(&g_random_seeds->deterministic_seed, NULL, 0);
		real magnitude = (real)sqrt(impulse->i * impulse->i + (impulse->j * impulse->j + impulse->k * impulse->k));
		real scale = fraction * magnitude * k_creature_impulse_spin_radians;
		object->angular_velocity.i += scale * axis_i;
		object->angular_velocity.j += scale * axis.j;
		object->angular_velocity.k += scale * axis.k;
	}
	object_store_velocities(object_index, &velocity, NULL, false);
	physlib_object_set_velocity(object_index, &velocity, NULL, k_force_velocity_update);
	if (length_sq3f(&velocity) > k_object_wake_speed_squared)
	{
		object_set_physics_at_rest(object_index, false);
		object_wake_with_parents(object_index);
		object_request_late_update(object_index);
	}
}

// Tests for a forward, backward or sideways step.
PRIVATE __forceinline bool animation_name_is_directional_move(long name)
{
	return name == _animation_move_forward || name == _animation_move_back ||
		name == _animation_move_left || name == _animation_move_right;
}

// Requests an animation mode and set. Returns true if playback starts or the flags accept names alone.
// The set names the action within the mode. Neither caller here passes k_animation_set_accepts_names_flag.
// Two _string_id_current arguments succeed without a lookup. A single one uses the stored name.
// If that name is missing, the mode defaults to _animation_mode_default and the set to _animation_idle.
// On success, a changed explicit name requests at least 0.267 seconds of blending.
// The test compares the original arguments with the old names, so _string_id_default
// can request a blend even when it resolves to the same name.
// The repeated assignments match the original's code.
// @retail 0x119650
bool creature_animation_set_state(long object_index, long mode, long set, real seconds, long flags)
{
	s_creature_datum *object = CREATURE_GET(object_index);
	// The offset locates the animation state appended to the creature record.
	s_animation_state *state = (s_animation_state *)((byte *)object + object->animation_state_offset);
	long old_mode = state->current_mode;
	long old_set = state->current_set;
	bool result;
	if (mode != _string_id_current || set != _string_id_current)
		result = state->animation_set(mode, _string_id_current, _string_id_current, set, flags, k_channel_usual_flags);
	else
		result = true;
	if (result)
	{
		bool mode_changed = old_mode != mode && mode != _string_id_current;
		bool set_changed = old_set != set && set != _string_id_current;
		if (mode_changed || set_changed)
		{
			real blend = k_action_blend_seconds;
			if (mode_changed)
				blend = k_action_blend_seconds;
			if ((old_set == _animation_idle && animation_name_is_directional_move(set)) ||
				(animation_name_is_directional_move(old_set) && (animation_name_is_directional_move(set) || set == _animation_idle)))
				blend = k_action_blend_seconds;
			if (!(blend > seconds))
				blend = seconds;
			if (blend > 0.0f)
				object_blend_node_orientations(object_index, blend);
		}
	}
	return result;
}

// Starts the requested animation if it is a new one, a restart is forced or the base channel has no animation.
// An animation that has only stopped does not start again.
// Two _string_id_current values leave even a forced restart undone.
// If an idle request fails, the creature clears its animation channels.
// @retail 0x1195c0
void creature_animation_apply_request(long object_index, s_creature_control_request const *request)
{
	s_creature_datum *object = CREATURE_GET(object_index);
	s_animation_state *state = (s_animation_state *)((byte *)object + object->animation_state_offset);
	bool changed = false;
	if (request->animation_mode != state->current_mode && request->animation_mode != _string_id_current)
		changed = true;
	if (request->animation_name != state->current_set && request->animation_name != _string_id_current)
		changed = true;
	if (request->forces_restart || state->channels[_animation_channel_base].graph_tag_index == NONE ||
		state->channels[_animation_channel_base].animation_id.index == NONE || changed)
	{
		if (!creature_animation_set_state(object_index, request->animation_mode, request->animation_name, 0.0f, 0) &&
			request->animation_name == _animation_idle)
			state->channels_clear();
	}
}

// Gets the head marker position. The creature's definition can direct the search to its parent's markers.
// Falls back to the center of the creature's bounds if the search finds no head marker.
// @retail 0x118e10
void creature_get_head_position(long object_index, point3f *point)
{
	s_object_marker marker;
	if (object_find_markers(object_index, _marker_head, &marker, 1, false) > 0)
		*point = marker.matrix.position;
	else
		*point = CREATURE_GET(object_index)->bounds_center;
}

// This view of s_damage_event in damage_event.h has a plain material index and the damage
// kind as a bool to match the original's code. Strikes and bites leave the kind to damage_event_initialize.
#define s_creature_damage_event_view s_damage_event
struct s_creature_damage_event_view
{
	long definition_index;
	dword flags;
	s_damage_owner owner;
	long owner_object_index;
	long ignored_object_index;
	s_location location;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale;
	real feedback_scale;
	real damage_multiplier;
	real distance;
	real distance_scale;
	bool in_shield_bypass_radius;
	byte unused_after_shield_bypass[3];
	vector3f cone_direction;
	real remaining_vitality;
	short material_index;
	short shot_identifier;
	void const *material_response;
	bool damage_kind;
	byte unused_after_damage_kind[3];
};
#undef s_creature_damage_event_view
CHECK_SIZE(s_damage_event, 0x88);
CHECK_OFFSET(s_damage_event, owner, 8);
CHECK_OFFSET(s_damage_event, location, 0x1c);
CHECK_OFFSET(s_damage_event, position, 0x24);
CHECK_OFFSET(s_damage_event, origin, 0x30);
CHECK_OFFSET(s_damage_event, material_index, 0x7c);
CHECK_OFFSET(s_damage_event, damage_kind, 0x84);

// Damages the object the creature clings to with the creature's usual strike effect.
// Against a live shield the definition can give another effect. A selected effect of NONE skips the hit.
// @retail 0x11a140
void creature_damage_parent(long object_index)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_object_common_datum *object = headers[object_index & k_object_pool_index_mask].object;
	s_creature_definition *definition =
		(s_creature_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	s_object_common_datum *parent = headers[object->parent_index & k_object_pool_index_mask].object;
	long effect_index = definition->damage_effect_index;
	if (parent->shield_vitality > 0.0f && definition->shield_damage_effect_index != NONE)
		effect_index = definition->shield_damage_effect_index;
	if (effect_index != NONE)
	{
		s_damage_event damage;
		damage.material_index = NONE;
		damage_event_initialize(&damage, effect_index);
		object_get_damage_owner(object_index, &damage.owner);
		damage.origin = object->bounds_center;
		damage.position = object->bounds_center;
		damage_apply_to_object(&damage, object->parent_index, NONE, NONE, NONE, NULL);
	}
}

/* Writes the world facing of any object to forward if supplied, applying the parent node's rotation if attached. */
// @retail 0x118e80
void object_get_facing_vector(long object_index, vector3f *forward)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_object_common_datum *object = headers[object_index & k_object_pool_index_mask].object;

	if (object->parent_index == NONE)
	{
		if (forward)
		{
			*forward = object->forward;
		}
		return;
	}

	s_object_common_datum *parent = headers[object->parent_index & k_object_pool_index_mask].object;
	transform4x3f *matrix = (transform4x3f *)((byte *)parent + parent->node_matrices_offset +
		object->attached_node_index * (long)sizeof(transform4x3f));

	if (forward)
	{
		real i = object->forward.i;
		real j = object->forward.j;
		real k = object->forward.k;

		forward->i = matrix->rotation.up.i * k + matrix->rotation.left.i * j + matrix->rotation.forward.i * i;
		forward->j = matrix->rotation.up.j * k + matrix->rotation.left.j * j + matrix->rotation.forward.j * i;
		forward->k = matrix->rotation.up.k * k + matrix->rotation.left.k * j + matrix->rotation.forward.k * i;
	}
}

// Launches the creature with the velocity its swarm has prepared and returns true on success.
// The airborne flag must be clear, as it can be briefly after contact ends. Taking the velocity clears
// velocity_pending in the creature's swarm data. The copy in its control request stays set.
// After a launch the contact update runs even at rest and marks the creature airborne at once.
// @retail 0x118b10
bool creature_apply_pending_velocity(long object_index)
{
	s_creature_datum *creature = CREATURE_GET(object_index);
	bool result = false;
	vector3f velocity;
	if ((creature->request.flags_low & k_control_has_pending_velocity) && !TEST_FIELD_BIT(creature->flags.is_airborne)
		&& creature->controller_type != NONE
		&& creature_get_pending_launch_velocity(object_index, &velocity.xyz))
	{
		object_change_velocities_and_wake(object_index, &velocity, NULL);
		result = true;
	}
	return result;
}

// This short request has the same layout as the start of s_creature_control_request.
// Its four booleans take the place of the controller flags, speed mode and restart flag.
struct s_creature_animation_request
{
	long animation_mode;
	long animation_name;
	bool uses_move_animation;
	bool has_explicit_request;
	bool animation_option; // Copied from control bit 1 on explicit requests. Neither animation helper reads it.
	bool forces_restart;
};

CHECK_SIZE(s_creature_animation_request, 0xc);
CHECK_OFFSET(s_creature_animation_request, uses_move_animation, 8);
CHECK_OFFSET(s_creature_animation_request, forces_restart, 0xb);

// Updates the active animation channels when the base channel has a clip and prepares the next request.
// Returns true to keep the creature active if alive or if the base clip is playing and one step from its end.
// Paused and finished clips do not count. A frozen clip can keep its ending flag without advancing.
// Ending a request can revive the dead biped the creature rides and mark the creature
// for deletion even if actor creation fails.
// Only living creatures choose a new animation. An explicit request can delay a movement animation.
// @retail 0x119380
bool creature_animation_update(long object_index, s_creature_animation_request *request)
{
	bool result = false;
	s_creature_datum *creature = CREATURE_GET(object_index);
	s_animation_state *animation = (s_animation_state *)((byte *)creature + creature->animation_state_offset);
	memset(request, 0, sizeof(*request));
	request->animation_mode = _string_id_current;
	request->animation_name = _string_id_current;
	if (animation->channels[_animation_channel_base].graph_tag_index != NONE &&
		animation->channels[_animation_channel_base].animation_id.index != NONE)
	{
		// The two poses used for blending live in separate blocks after the creature record.
		s_creature_datum *orientation_owner = CREATURE_GET(object_index);
		long playing_set = animation->current_set;
		animation->update(object_play_animation_event, object_index,
			(unsigned long)(long)orientation_owner->orientations_size >> k_orientation_size_shift,
			(s_blend_orientation *)((byte *)orientation_owner + orientation_owner->previous_orientations_offset),
			(s_blend_orientation *)((byte *)orientation_owner + orientation_owner->orientations_offset));
		if ((animation->channels[_animation_channel_base].flags & k_channel_plays_flag) &&
			!(animation->channels[_animation_channel_base].status_flags & k_channel_stands_still_mask)
			&& (animation->channels[_animation_channel_base].status_flags & k_channel_is_ending_flag))
		{
			// Freeze the pose one step before the grounded death animation ends.
			if (playing_set == _animation_death_grounded)
			{
				creature->flags.death_animation_frozen = true;
				animation->flags |= (long)k_animation_state_is_frozen_flag;
			}
			// One step before the clip ends, a playing request ends unless keeps_request_active is set.
			// A creature with a controller calls the animation-end handler. Only a swarm acts on it
			// and can revive the biped here.
			if (TEST_FIELD_BIT(creature->flags.is_playing_request) && !TEST_FIELD_BIT(creature->flags.keeps_request_active))
			{
				creature->flags.low &= ~(long)k_creature_playing_request_flag;
				request->forces_restart = true;
				if (creature->controller_type != NONE)
					creature_on_animation_end(object_index, animation->current_mode, animation->current_set);
			}
			result = true;
		}
	}
	// Movement requests get their final name once physics supplies a direction in creature_update.
	if (!TEST_FIELD_BIT(creature->body_depleted))
	{
		request->animation_mode = creature->request.animation_mode;
		request->animation_name = creature->request.animation_name;
		word control_flags = creature->request.flags;
		if (control_flags & k_control_animation_requested)
		{
			request->has_explicit_request = true;
			request->animation_option = (bool)((creature->request.flags_low >> (long)_control_animation_option_bit) & 1);
			creature->flags.is_playing_request = true;
			return true;
		}
		if (TEST_FIELD_BIT(creature->flags.is_playing_request) && !(control_flags & k_control_allow_move_animation))
		{
			request->animation_name = animation->current_set;
			return true;
		}
		request->uses_move_animation = true;
		result = true;
	}
	return result;
}

// Reads or writes the creature's airborne_ticks, controller_type or support_component_index.
// Byte addressing keeps the original load widths and the order of the contact updates.
#define CREATURE_FIELD(type, field) (*(type *)((byte *)creature + (long)offsetof(s_creature_datum, field)))

// Creates the creature and returns true if it has animation storage and any required controller block.
// Initializes physics, controls, team and any swarm or flock data. The default animation can fail.
// *out_of_memory reports a memory shortage. Only a failure to allocate the controller block sets it.
// Missing animation storage returns false without changing *out_of_memory.
// @retail 0x118510
bool __stdcall creature_create(long object_index, s_object_placement_data const *placement, bool *out_of_memory)
{
	s_creature_datum *creature = CREATURE_GET(object_index);
	s_creature_definition *definition =
		(s_creature_definition *)g_tag_instances[creature->definition_index & k_tag_index_mask].bytes;
	creature->team = NONE;
	CREATURE_FIELD(byte, airborne_ticks) = 0;
	creature->ground_ticks = 0;
	creature->bank_angle = 0.0f;

	// The physics header shares the creature's mode, object_index, carrier_object_index
	// and settled_carrier_index fields. Walkers start airborne until ground contact settles.
	s_character_motion_header *physics = (s_character_motion_header *)creature->physics;
	// This form stands to match the original's code.
	physics->carrier_object_index = NONE;
	physics->settled_carrier_index = NONE;
	physics->object_index = object_index;
	physics->mode = _biped_physics_none;
	if ((bool)((definition->physics.flags >> k_creature_physics_flying_bit) & 1))
		character_physics_set_mode(physics, _biped_physics_flying);
	else
	{
		creature->flags.value |= (long)k_creature_initial_airborne_flags;
		character_physics_set_mode(physics, _biped_physics_walking);
	}
	creature->destruction_ticks = 0;
	creature_control_set_defaults(&creature->request);
	s_creature_datum *animated_creature = CREATURE_GET(object_index);
	bool result;
	if (animated_creature->animation_state_offset != NONE)
		result = true;
	else
		result = false;
	if (result)
	{
		// Appending the swarm or flock data can move the whole object. It needs no extra alignment.
		short controller_type = placement->signed_controller_type;
		if (controller_type != NONE)
		{
			CREATURE_FIELD(long, controller_type) = controller_type;
			result = object_memory_append(object_index, (long)offsetof(s_creature_datum, ai_size),
				(short)placement->controller_size, 0) != 0;
			creature = CREATURE_GET(object_index);
		}
		else
			CREATURE_FIELD(long, controller_type) = NONE;
		if (result)
		{
			// The low half of the team field is read as a signed short to match the original's code.
			short team = *(short const *)((byte const *)placement + (long)offsetof(s_object_placement_data, team));
			creature->team = team;
			if (g_current_game->game_mode == _game_mode_campaign_level && (team == k_campaign_use_default_team || team == NONE))
				creature->team = definition->team;
			creature_animation_set_state(object_index, _string_id_default, _string_id_default, 0.0f,
				k_animation_set_tries_default_set_flag);
		}
		else
			*out_of_memory = true;
	}
	return result;
}

// Checks for kill volumes, applies pending launches and samples ground contact after physics.
// All three need a physics component. A launch sets the airborne flag immediately,
// while a change in contact must persist before flipping it.
// @retail 0x118b80
void __stdcall creature_late_update(long object_index)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_creature_datum *creature = (s_creature_datum *)headers[object_index & k_object_pool_index_mask].object;
	long component_index = creature->physlib_component_index;
	if (component_index != NONE)
	{
		// The explicit lookup keeps the signed stride of the original code.
		s_physlib_component *component = (s_physlib_component *)(g_physlib_components->data +
			(component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
		s_creature_definition *definition =
			(s_creature_definition *)g_tag_instances[creature->definition_index & k_tag_index_mask].bytes;

		// Skip the kill volume test while the root's physics is at rest.
		s_object_common_datum *root = headers[object_get_root(object_index) & k_object_pool_index_mask].object;
		if (!(root->motion_state_flags & k_motion_at_rest) && kill_volume_is_object_inside(object_index))
			creature->vitality_flags |= (long)k_vitality_request_death;

		// Sample contact while a rigid body is awake or while the creature is out of the physics world.
		// A swarm launch requires a contact check even if the body was inactive.
		point3f position;
		object_get_world_position(object_index, &position);
		bool was_launched = creature_apply_pending_velocity(object_index);
		if (physlib_component_any_rigid_body_active(component) || was_launched
			|| !(bool)((creature->rigid_body_flags >> (long)_unit_physics_active_bit) & 1))
		{
			// The platform still counts on the first tick after the creature leaves it.
			word state_flags = creature->rigid_body_flags;
			long platform_index;
			if ((bool)((state_flags >> (long)_carried_by_platform_bit) & 1) ||
				(bool)((state_flags >> (long)_was_carried_by_platform_bit) & 1))
				platform_index = creature->platform_index;
			else
				platform_index = NONE;

			// Only creatures defined as walkers pass a supporting component to the contact solver.
			s_biped_physics_input input;
			s_biped_physics_result result;
			s_biped_movement const *creature_movement_settings = &definition->physics;
			byte *physics = creature->physics;
			// The solver takes the motion header and the address of the movement settings.
			// A launch counts as a jump this tick. Creatures never ask to skip the ground search
			// and never report the short delay after an earlier jump.
			character_physics_initialize_contact_input(&input,
				(s_character_motion_header *)physics, (long)creature_movement_settings,
				creature->physlib_component_index,
				platform_index, (bool)((state_flags >> (long)_object_physics_at_rest_bit) & 1),
				TEST_FIELD_BIT(creature->flags.is_airborne), false, false, was_launched, &position,
				&creature->forward.xyz, &creature->request.throttle.xyz);
			if (!(bool)((creature_movement_settings->flags >> k_creature_physics_flying_bit) & 1))
			{
				input.valid = true;
				input.support_component_index = CREATURE_FIELD(long, support_component_index);
			}
			else
			{
				input.valid = true;
			}
			character_physics_update_contacts(physics, &result, &input);

			// Count consecutive samples in the same state, ignoring skipped checks.
			if (result.flags & k_contact_airborne)
			{
				long airborne_ticks = CREATURE_FIELD(byte, airborne_ticks) + 1;
				if (airborne_ticks > k_maximum_contact_ticks)
					airborne_ticks = k_maximum_contact_ticks;
				CREATURE_FIELD(byte, airborne_ticks) = (byte)airborne_ticks;
				creature->ground_ticks = 0;
			}
			else
			{
				long ground_ticks = creature->ground_ticks + 1;
				CREATURE_FIELD(byte, airborne_ticks) = 0;
				if (ground_ticks > k_maximum_contact_ticks)
					ground_ticks = k_maximum_contact_ticks;
				creature->ground_ticks = (byte)ground_ticks;
			}

			// Movement uses the raw airborne result as the slipping flag.
			// is_airborne changes only after sustained contact, sustained flight or a launch.
			creature_flags_set(&creature->flags, k_creature_slipping_flag, (bool)(result.flags & k_contact_airborne));
			creature_flags_set(&creature->flags, k_creature_contact_airborne_flag, (bool)(result.flags & k_contact_airborne));
			if (TEST_FIELD_BIT(creature->flags.is_airborne))
			{
				real threshold_scale = (bool)((creature_movement_settings->flags >> k_character_physics_follows_surfaces_bit) & 1) ?
					k_creature_long_contact_delay_scale : 1.0f;
				if (creature->ground_ticks * g_game_time_globals->seconds_per_tick >
					threshold_scale * k_creature_contact_delay_seconds)
					creature_flags_set(&creature->flags, k_creature_airborne_flag, false);
			}
			else
			{
				real threshold_scale = (bool)((creature_movement_settings->flags >> k_character_physics_follows_surfaces_bit) & 1) ?
					k_creature_long_contact_delay_scale : 1.0f;
				if (was_launched || CREATURE_FIELD(byte, airborne_ticks) * g_game_time_globals->seconds_per_tick >
					threshold_scale * k_creature_contact_delay_seconds)
					creature_flags_set(&creature->flags, k_creature_airborne_flag, true);
			}
		}
	}
}

// Returns the sum of the squared j and k components. The caller adds the squared i component last
// to preserve the rounding of the strike speed.
static __inline real squared_length_jk(vector3f const *vector)
{
	real length_squared = vector->j * vector->j;
	length_squared += vector->k * vector->k;
	return length_squared;
}

// Negates the vector. The strike subtracts each hit normal component from zero inline
// to match the original's code. +0.0f stays positive.
static __inline void vector3f_negate(vector3f const *vector, vector3f *result)
{
	result->i = 0.0f - vector->i;
	result->j = 0.0f - vector->j;
	result->k = 0.0f - vector->k;
}

// Strikes the nearest biped returned by the traces. Returns 1 for a biped hit, even without a damage
// effect, otherwise 0. Traces along the creature's velocity against nearby enemy units. A trace can also hit
// following siblings and descendants. Each trace returns at most one hit. A vehicle hit can hide a biped behind it.
// A shield can kill the attacker. Otherwise the creature tries to attach or bounces off.
// A failed attachment causes no bounce.
// @retail 0x119c10
long creature_strike_enemy_in_path(long creature_index)
{
	s_creature_datum *creature = CREATURE_GET(creature_index);
	long target_index = NONE;

	// Only moving creatures have a direction to strike in.
	vector3f velocity;
	object_root_read_velocities(creature_index, &velocity, NULL);
	real speed = (real)sqrt(squared_length_jk(&velocity) + velocity.i * velocity.i);
	if (speed > k_creature_minimum_strike_speed)
	{
		real reach = creature->bounds_radius + k_creature_strike_extra_reach;
		real closest_fraction;
		long target_region;
		long target_node;
		long target_material_index;
		point3f hit_point;
		vector3f hit_normal;
		s_location hit_location;

		// Only the starting unit must be alive and hostile. The trace can hit siblings or descendants.
		/* Keep the search in its own block, to match the original's code. */
		{
			vector3f movement;
			real velocity_scale = reach / speed;
			vector3f_scale(&velocity, velocity_scale, &movement);
			closest_fraction = k_creature_initial_hit_fraction;
			long nearby_objects[k_creature_strike_candidate_count];
			long nearby_count = objects_search_by_radius(k_search_collidable_objects_flag, k_object_unit_mask,
				&creature->location, &creature->bounds_center, reach, nearby_objects, k_creature_strike_candidate_count);
			for (long nearby_index = 0; nearby_index < nearby_count; nearby_index++)
			{
				long candidate_index = nearby_objects[nearby_index];
				s_unit_record *candidate = (s_unit_record *)OBJECT_DATUM_AT(candidate_index);
				if (!TEST_FIELD_BIT(candidate->body_depleted)
					&& game_is_team_hostile(creature->team, candidate->team))
				{
					s_collision_test_result collision;
					collision.material_type = NONE;
					// The trace takes the biped ground probe view of the same result.
					if (collision_trace_object_list(k_collision_units_both_directions_mask,
						(s_biped_ground_collision *)&collision, candidate_index,
						&creature->bounds_center, &movement, NONE, NONE) && collision.type == _collision_hit_object)
					{
						s_object_header_datum *hit_header = (s_object_header_datum *)(g_object_headers->data +
							(collision.struck_object_index & k_object_pool_index_mask) * (long)sizeof(s_object_header_datum));
						if (hit_header->type == _object_kind_biped && closest_fraction > collision.t)
						{
							target_index = collision.struck_object_index;
							target_node = collision.node_index;
							target_region = collision.region_index;
							target_material_index = collision.bsp_material_index;
							hit_point = collision.point;
							hit_normal = collision.plane.n;
							hit_location = collision.end_location;
							closest_fraction = collision.t;
						}
					}
				}
			}
		}

		// Shields can change both the effect and what happens to the attacker.
		if (target_index != NONE)
		{
			s_creature_definition *definition =
				(s_creature_definition *)g_tag_instances[creature->definition_index & k_tag_index_mask].bytes;
			long effect_index = definition->damage_effect_index;
			s_object_common_datum *target = OBJECT_DATUM_AT(target_index);
			bool dies_on_shield = false;
			if (target->shield_vitality > 0.0f)
			{
				dies_on_shield = (bool)((definition->flags >> _creature_dies_on_shield_bit) & 1);
				if (definition->shield_damage_effect_index != NONE)
					effect_index = definition->shield_damage_effect_index;
			}

			// Credit the creature's damage owner for the hit at the struck node.
			if (effect_index != NONE)
			{
				s_damage_event damage;
				damage.material_index = NONE;
				damage_event_initialize(&damage, effect_index);
				// The address &damage.owner is made from bytes, the form that gives the original's code.
				object_get_damage_owner(creature_index,
					(s_damage_owner *)((byte *)&damage + (long)offsetof(s_damage_event, owner)));
				damage.location = hit_location;
				damage.position = hit_point;
				damage.origin = creature->bounds_center;
				damage_apply_to_object(&damage, target_index, target_node, target_region, target_material_index, &hit_normal);
			}

			// Death on a shield takes precedence over attachment and bounce.
			if (dies_on_shield)
				damage_destroy_object(creature_index);
			else if ((bool)((definition->flags >> _creature_attaches_on_hit_bit) & 1))
			{
				// Face into the surface and begin the repeating damage timer.
				// From here to the end of this branch, velocity holds the new forward direction.
				vector3f_negate(&hit_normal, &velocity);
				vector3f attached_left;
				vector3f attached_up;
				axes_from_forward_and_up(&velocity, &creature->up, &velocity, &attached_left, &attached_up);
				object_set_position_and_axes(creature_index, &hit_point, &velocity, &attached_up, &hit_location, false);
				object_link_to_parent_node(target_index, creature_index, (short)target_node);
				creature->damage_ticks = (byte)real_to_long(g_game_time_globals->ticks_per_second *
					k_creature_damage_interval_seconds);
			}
			else
			{
				// Push away from the surface even on a glancing hit.
				real bounce_speed = (0.0f - dot3f(&hit_normal, &velocity)) * k_creature_bounce_scale;
				if (k_creature_minimum_bounce_speed > bounce_speed)
					bounce_speed = k_creature_minimum_bounce_speed;

				// Measure the impact with the root velocity, then add the bounce to the creature's stored velocity.
				// Writing &creature->linear_velocity directly combines the component loads.
				vector3f_add_scaled((vector3f const *)((byte *)creature + (long)offsetof(s_creature_datum, linear_velocity)),
					&hit_normal, bounce_speed, &velocity);
				object_store_velocities(creature_index, &velocity, NULL, false);
				physlib_object_set_velocity(creature_index, &velocity, NULL, k_force_velocity_update);
				if (length_sq3f(&velocity) > k_object_wake_speed_squared)
				{
					object_set_physics_at_rest(creature_index, false);
					object_wake_with_parents(creature_index);
					object_request_late_update(creature_index);
				}
			}
		}
	}
	return target_index != NONE;
}

// Updates movement, animation and attacks and returns true if the creature needs another tick.
// Without a physics component the creature skips the update and returns false.
// @retail 0x118700
bool __stdcall creature_update(long object_index)
{
	s_creature_datum *creature = CREATURE_GET(object_index);
	s_creature_definition *definition =
		(s_creature_definition *)g_tag_instances[creature->definition_index & k_tag_index_mask].bytes;
	s_animation_state *animation = (s_animation_state *)((byte *)creature + creature->animation_state_offset);
	s_biped_movement_input move_input;
	move_input.animation_graph_index = NONE;
	move_input.animation_index = NONE;
	bool is_active = false;
	if (creature->physlib_component_index != NONE)
	{
		point3f position;
		object_get_world_position(object_index, &position);

		// An uncontrolled creature requests its current orientation and zero throttle.
		if (creature->flags.value & k_creature_controlled_flag)
			is_active = true;
		else
		{
			creature_control_set_defaults(&creature->request);
			creature->request.forward = creature->forward;
			creature->request.up = creature->up;
		}

		// Advance the current animation and prepare the request for the next one.
		// Playback can be frozen, paused or delayed, or the base clip absent.
		// The movement animation is chosen after the move, once its direction is known.
		s_creature_animation_request request;
		is_active |= creature_animation_update(object_index, &request);

		// An unattached creature still updates its facing when control is disabled.
		if (creature->parent_index == NONE)
			creature_update_facing(object_index);

		// Movement takes the root's velocity and the creature's own support and throttle as inputs.
		// With physics inactive, walkers compute velocity directly along their own axes.
		vector3f current_velocity;
		object_root_read_velocities(object_index, &current_velocity, NULL);
		byte *physics = creature->physics;
		s_creature_flags object_flags = creature->flags;
		word state_flags = creature->rigid_body_flags;
		s_biped_movement const *creature_movement_settings = &definition->physics;
		// Speed scale and boost are both 1. Forward supplies both facing and goal.
		// Snapping is enabled but requires a turn, and the turning flag is clear.
		// The creature holds no death pose and has no stun. A null collision shape skips
		// the clearance test for standing up.
		character_physics_initialize_movement_input(&move_input, physics, animation, 1.0f,
			creature->physlib_component_index, object_index, creature_movement_settings, _collision_layer_creature,
			(bool)((state_flags >> (long)_unit_physics_active_bit) & 1), false, true, false,
			(bool)((state_flags >> (long)_object_physics_at_rest_bit) & 1), TEST_FIELD_BIT(object_flags.is_airborne),
			(bool)((object_flags.value >> (long)_creature_slipping_bit) & 1), false, g_physics_globals->gravity, 1.0f,
			&creature->request.throttle, &position, &creature->forward, &creature->up,
			&creature->forward, &creature->forward, &current_velocity, 0);

		// Flyers update their axes before and after the move. Neither mode uses crouch.
		// Walkers request neither scripted animation nor the forward-only speed limit.
		// Stun is zero. A push counts as an external force and disables ground adhesion for this move.
		if ((bool)((creature_movement_settings->flags >> k_creature_physics_flying_bit) & 1))
		{
			character_physics_set_flight_input(&move_input, creature->bank_angle, object_index, 0.0f);
			character_physics_update_orientation(physics, &creature->forward, &creature->up, &move_input);
		}
		else
			character_physics_set_walking_input(&move_input, physics, false, false,
				TEST_FIELD_BIT(creature->flags.was_pushed), 0.0f, 0.0f);
		s_biped_physics_move move;
		character_physics_compute_move(&move, physics, &move_input);
		if ((bool)((creature_movement_settings->flags >> k_creature_physics_flying_bit) & 1))
		{
			creature->forward = move.forward;
			creature->up = move.up;
			character_physics_update_orientation(physics, &creature->forward, &creature->up, &move_input);
		}

		// move_input.velocity is the requested movement. Walkers use animation or control input.
		// Flyers use throttle, with optional adjustments from animation and flight jitter.
		bool has_input_motion = length_sq3f(&move_input.velocity) > 0.0f;
		creature_flags_set(&creature->flags, k_creature_input_motion_flag, has_input_motion);

		// The object always stores move.velocity. The physics library skips fixed bodies and
		// keyframed bodies (those moved directly by the game).
		// Without a forced update it also skips the write if no body is active.
		bool force_velocity_update = creature_should_force_velocity_update(object_index);
		object_velocities_store(object_index, &move.velocity, NULL);
		physlib_object_set_velocity(object_index, &move.velocity, NULL, force_velocity_update);

		// The two requests share these field offsets. The first helper tests uses_move_animation
		// and can write animation_name. The second reads the mode, name and forces_restart.
		creature_choose_move_animation(object_index, move.direction, (s_creature_control_request *)&request);
		creature_animation_apply_request(object_index, (s_creature_control_request *)&request);

		// A strike may attach the creature to its target during this tick.
		if (!TEST_FIELD_BIT(creature->body_depleted) && (creature->request.flags_low & k_control_can_attack)
			&& creature->parent_index == NONE)
			creature_strike_enemy_in_path(object_index);
		if (creature->parent_index != NONE)
		{
			// The damage timer first ticks down on the same update as the strike.
			if (!--creature->signed_damage_ticks)
			{
				creature_damage_parent(object_index);
				creature->signed_damage_ticks = (char)real_to_long(g_game_time_globals->ticks_per_second *
					k_creature_damage_interval_seconds);
			}
			is_active = true;
		}
		else
			creature->signed_damage_ticks = NONE;

		// Living creatures and corpses whose physics is not at rest request a late update.
		// The request goes to the root and takes effect only if the root is active.
		if (!TEST_FIELD_BIT(creature->body_depleted) || !(creature->motion_state_flags & k_motion_at_rest))
		{
			creature->last_active_time = g_game_time_globals->game_time;
			object_request_late_update(object_index);
			is_active = true;
		}
		// Lethal damage can start a destruction timer even on a resting body.
		if (creature->destruction_ticks)
		{
			if (--creature->destruction_ticks <= 0)
				damage_destroy_object(object_index);
			is_active = true;
		}
		creature->flags.was_pushed = false;
	}
	return is_active;
}

enum
{
	k_scenario_creature_placements_offset = offsetof(s_loaded_scenario, creature_placement_count),
	k_scenario_creature_palette_offset = offsetof(s_loaded_scenario, creature_palette_count),
	k_scenario_creature_placement_size = 0x34,
	k_creature_callback_count = (offsetof(s_object_type_definition, type_hierarchy) -
		offsetof(s_object_type_definition, callbacks_before_create)) / sizeof(void *)
};

/* The creature type's callbacks and sizes, in the layout of s_object_type_definition. functions holds the
   callbacks in the order of that record, from initialize to callback_80.
   The type hierarchy starts with the base object type and ends with the creature type.
   The remaining entries are NULL. next links the definitions in g_object_type_list. */
struct s_creature_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *functions[k_creature_callback_count];
	void *type_hierarchy[k_object_type_hierarchy_size];
	s_object_type_definition *next;
};

CHECK_SIZE(s_creature_type_definition_view, 0xc8);
CHECK_OFFSET(s_creature_type_definition_view, type_hierarchy, 0x84);
CHECK_OFFSET(s_creature_type_definition_view, next, 0xc4);

s_creature_type_definition_view g_object_type_creature =
{
	"creature",
	_tag_code_creature,
	sizeof(s_creature_datum),
	k_scenario_creature_placements_offset,
	k_scenario_creature_palette_offset,
	k_scenario_creature_placement_size,
	{
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, (void *)creature_create,
		NULL, NULL, NULL, NULL,
		(void *)creature_update, (void *)creature_late_update, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		(void *)callback_ignore_argument
	},
	{ &g_object_type_base, &g_object_type_creature }
};
