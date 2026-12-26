// @flags /O2 /arch:SSE /Gr
/* The physics modes of bipeds and creatures. Start at character_physics_set_mode for mode changes,
   character_physics_update_contacts for support and character_physics_initialize_movement_input for the
   next move. character_physics_move.cpp computes the move. Also records the history of player requests. */

#include "havok_components.h"
#include "character_physics_records.h"
#include "object_tag_definitions.h"
#include "unit_record.h"
#include "player_hint_state.h"
#include "base_definitions.h"
#include "bit_vector.h"
#include "globals.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "axis_rotation.h"
#include "reciprocal_normalize.h"
#include "character_motion_and_contacts.h"
#include "character_physics_walking.h"
#include "biped_lunge_and_ragdoll.h"
#include "character_animation_tracking.h"
#include "simulation_entity_create.h"
#include "game_havok_world.h"
#include "pathfinding_surfaces.h"
#include "fullscreen_passes.h"

enum
{
	_biped_physics_none = 0,
	_movement_direction_idle = 1
};

// Bit positions in s_biped_movement_input::flags passed to bit_vector_set.
enum
{
	_movement_input_at_rest_bit = 1,
	_movement_input_airborne_bit = 2,
	_movement_input_slipping_bit = 3,
	_movement_input_stunned_bit = 4
};

#define _biped_movement_player_speeds_bit 2
#define _havok_component_rotation_locked_bit 1

#define k_unlimited_walking_acceleration 3.4028234663852886e+38f
#define k_default_movement_acceleration 4.8f
#define k_minimum_rotation_rate 0.0001f
#define k_facing_snap_cosine_limit 0.5f
#define k_facing_near_aligned_cosine 0.99f

#define k_flight_jitter_enable_x 1
#define k_flight_jitter_enable_y 2
#define k_flight_jitter_enable_z 4
#define k_flight_jitter_positive_x 8
#define k_flight_jitter_positive_y 16
#define k_flight_jitter_positive_z 32
#define k_flight_jitter_full_x 64
#define k_flight_jitter_full_y 128
#define k_flight_jitter_full_z 256
#define k_flight_jitter_max_fraction 0.2f

struct s_shape_contact;
struct s_shape_side;
struct s_flight_control_input;
struct s_flight_direction_result;
struct s_tracking_result;
struct s_tracking_source;
struct s_tracking_target;

struct s_biped_movement_input;
struct s_biped_physics_input;
struct s_shape_state;

/* The state of the current physics mode follows the header. */
struct s_character_physics_component
{
	s_character_motion_header header;
	union
	{
		s_biped_ragdoll_state ragdoll;
		vector3f tracked_position;
		struct
		{
			long flight_recovery_ticks;
			vector3f recovery_angular_velocity;
		};
	} mode_state;
};
CHECK_OFFSET(s_character_physics_component, mode_state.recovery_angular_velocity, 0x14);

// Sets the character's physics mode and initializes its state. Entering or leaving ragdoll or animation
// tracking rebuilds the character's physics body if it has a physics component.
// @retail 0x1e54d0
void character_physics_set_mode(void *state, long mode)
{
	s_character_physics_component *physics_state = (s_character_physics_component *)state;
	byte old_mode_byte = physics_state->header.mode;
	long old_mode = old_mode_byte;

	// Finish tracking before the next mode reuses the same storage.
	if (old_mode_byte != _biped_physics_none)
	{
		switch (old_mode)
		{
		case _biped_physics_walking:
			break;

		case _biped_physics_flying:
			break;

		case _biped_physics_ragdoll:
			break;

		case _biped_physics_animation:
		case _biped_physics_vertical_animation:
			character_physics_end_animation_tracking(physics_state->header.object_index, (s_tracked_point *)&physics_state->mode_state);
			break;

		case _biped_physics_lunge:
			break;

		default:
			__assume(0);
		}
	}

	// Each mode starts fresh, even when selected twice.
	byte new_mode_byte = (byte)mode;
	physics_state->header.mode = new_mode_byte;

	switch (new_mode_byte)
	{
	case _biped_physics_walking:
		character_physics_reset_walker((s_shape_state *)&physics_state->mode_state);
		break;

	case _biped_physics_flying:
		physics_state->mode_state.flight_recovery_ticks = 0;
		physics_state->mode_state.recovery_angular_velocity = *g_real_math_zero_vector3d;
		break;

	case _biped_physics_ragdoll:
		biped_ragdoll_reset(&physics_state->mode_state.ragdoll);
		break;

	case _biped_physics_lunge:
		biped_lunge_reset((s_biped_lunge_state *)&physics_state->mode_state);
		break;

	case _biped_physics_animation:
	case _biped_physics_vertical_animation:
	{
		point3f point;
		object_get_world_position(physics_state->header.object_index, &point);
		character_physics_begin_animation_tracking((s_tracked_point *)&physics_state->mode_state, &point,
			new_mode_byte == _biped_physics_vertical_animation);
		break;
	}

	default:
		__assume(0);
	}

	// Entering or leaving ragdoll or animation tracking rebuilds the body.
	byte current_mode = physics_state->header.mode;

	if (old_mode != current_mode &&
		(old_mode == _biped_physics_ragdoll || current_mode == _biped_physics_ragdoll ||
		old_mode == _biped_physics_animation || old_mode == _biped_physics_vertical_animation ||
		current_mode == _biped_physics_animation || current_mode == _biped_physics_vertical_animation))
	{
		havok_object_rebuild_component(physics_state->header.object_index, 0);
	}
}

// Updates ground contact or records the body's position for animation tracking. A matching
// result->object_index confirms the current carrier. Losing the carrier clears the settled
// index. A different non-NONE carrier leaves the previous settled index in place.
// @retail 0x1e5a60
void character_physics_update_contacts(void *physics, s_biped_physics_result *result, s_biped_physics_input const *input)
{
	s_character_physics_component *state = (s_character_physics_component *)physics;
	result->contact_index = NONE;
	result->touching_object_index = NONE;
	result->object_index = NONE;
	result->flags = k_contact_airborne;
	switch (state->header.mode)
	{
	case _biped_physics_walking:
		character_physics_update_ground_contact((byte const *)input, (s_shape_state *)&state->mode_state, (byte *)result);
		break;
	case _biped_physics_flying:
		break;
	case _biped_physics_ragdoll:
		biped_ragdoll_update_support(&state->mode_state.ragdoll, (dword *)result, (byte const *)input);
		break;
	case _biped_physics_animation:
	case _biped_physics_vertical_animation:
		state->mode_state.tracked_position = input->position_vector;
		break;
	case _biped_physics_lunge:
		break;
	default:
		__assume(0);
	}
	long carrier_object_index = state->header.carrier_object_index;
	long object_index = result->object_index;
	if (object_index == carrier_object_index)
		state->header.settled_carrier_index = object_index;
	else if (carrier_object_index == NONE)
		state->header.settled_carrier_index = carrier_object_index;
}

/* the state of a walking character, as the input takes it over */
struct s_physics_movement_input
{
	byte field_0[0x2c];
	long index;
	byte field_30[4];
	transform4x3f matrix;
	byte field_68[0xc];
	vector3f vector;
};

/* how fast a player's character walks and crouches, from the globals tag */
struct s_physics_movement_settings
{
	byte field_0[0x24];
	real limited_speed;
	byte field_28[4];
	real forward;
	real backward;
	real sideways;
	real acceleration;
	real crouched_forward;
	real crouched_backward;
	real crouched_sideways;
	real crouched_acceleration;
	long direct_acceleration_bits;
};

// Fills in the support and movement input for walking. When the definition calls for player speeds and
// no scripted animation is active, blends standing and crouching speeds, using standing speeds in the air.
// In that case the limited setting allows only forward movement, at limited_speed times positive forward
// input after scaling any control vector longer than one to unit length.
// @retail 0x1e6120
void character_physics_set_walking_input(s_biped_movement_input *movement_input, void *physics,
	bool scripted_animation, bool limited, bool has_external_force, real stun_fraction, real crouch)
{
	s_biped_movement_input *state = movement_input;
	bool is_limited = limited;
	s_physics_movement_input *walker_state = (s_physics_movement_input *)physics;
	state->support_component_index = walker_state->index;
	state->matrix = walker_state->matrix;
	state->support_normal = walker_state->vector;
	state->stun_fraction = stun_fraction;
	state->has_external_force = has_external_force;
	state->direction = state->forward;
	state->enabled = true;
	real blend = (state->flags & k_movement_input_airborne_flag) ? 0.0f : crouch;
	if ((bool)((state->definition->flags >> _biped_movement_player_speeds_bit) & 1) && !scripted_animation)
	{
		s_physics_movement_settings *settings = (s_physics_movement_settings *)g_globals_tag->player_information;
		vector3f control = state->control;
		real squared = control.k * control.k;
		squared += control.j * control.j;
		squared += control.i * control.i;
		if (squared > 1.0f)
		{
#if GAME_BUILD
			/* The original does not round scale before it multiplies with it. */
			double scale = 1.0 / sqrt((double)squared);
#else
			real scale = 1.0f / (real)sqrt(squared);
#endif
			control.i = (real)(control.i * scale);
			control.j = (real)(control.j * scale);
		}
		real remaining = 1.0f - blend;
		if (control.i > 0.0f)
			state->velocity.i = settings->forward * remaining + settings->crouched_forward * blend;
		else
			state->velocity.i = settings->backward * remaining + settings->crouched_backward * blend;
		state->velocity.j = settings->sideways * remaining + settings->crouched_sideways * blend;
		state->velocity.k = 0.0f;
		state->acceleration = settings->acceleration * remaining + settings->crouched_acceleration * blend;
		state->direct_acceleration_bits = settings->direct_acceleration_bits;
		if (is_limited)
		{
			state->velocity.i = control.i > 0.0f ? settings->limited_speed : 0.0f;
			state->velocity.j = 0.0f;
		}
		state->velocity.i *= control.i;
		state->velocity.j *= control.j;
		state->direction = state->facing_goal;
	}
	else if (!(state->flags & k_movement_input_slipping_flag) && !(state->flags & k_movement_input_airborne_flag))
		state->acceleration = k_unlimited_walking_acceleration;
}

/* the start of the move that the character physics computes */
struct s_contact_dispatch_output
{
	long field_0;
	long direction;
	bool may_interrupt;
};

// Chooses the direction of the movement animation for the current mode. Snapping to the facing goal
// (bit 5 of the input's flags) requests idle (1) and allows it to interrupt the turn.
// @retail 0x1e5b50
void character_physics_select_animation_direction(const byte *state, s_contact_dispatch_output *output, const byte *movement_input)
{
	if (((s_biped_movement_input const *)movement_input)->low_flags & k_movement_input_facing_goal_reached_flag)
	{
		output->direction = _movement_direction_idle;
		output->may_interrupt = true;
	}
	else
	{
		switch (*state)
		{
		case _biped_physics_walking:
			character_physics_select_step_direction((s_shape_side *)output, (const s_shape_contact *)movement_input);
			break;
		case _biped_physics_flying:
			character_physics_select_flight_direction((const s_flight_control_input *)movement_input, (s_flight_direction_result *)output);
			break;
		case _biped_physics_ragdoll:
			break;
		case _biped_physics_lunge:
			biped_lunge_set_step_direction((s_biped_movement_input *)movement_input, (s_biped_physics_move *)output);
			break;
		case _biped_physics_animation:
			character_physics_choose_vertical_direction((s_tracking_result *)output,
				(const s_tracking_source *)(state + 0x10), (const s_tracking_target *)movement_input);
			break;
		case _biped_physics_vertical_animation:
			character_physics_choose_vertical_direction((s_tracking_result *)output,
				(const s_tracking_source *)(state + 0x10), (const s_tracking_target *)movement_input);
			break;
		default:
			__assume(0);
		}
	}
}

#include "character_motion_input.h"

// Sets the ragdoll's support direction and whether its shape can expand or must stay small.
// The support direction is the ground normal while the ragdoll has contact and world up otherwise.
// @retail 0x1e67a0
void character_physics_set_ragdoll_input(s_character_physics_component *physics_state,
	s_character_physics_motion_input *movement_input, byte can_expand_shape, byte keeps_small_shape)
{
	byte contact_ticks = physics_state->mode_state.ragdoll.contact_ticks;
	/* The parameter itself takes the chosen address, to match the original's code. */
	physics_state = (s_character_physics_component *)&physics_state->mode_state.ragdoll.ground_normal;
	if (!contact_ticks)
		physics_state = (s_character_physics_component *)g_real_math_up3d;
	movement_input->support_direction = *(point3f *)physics_state;
	movement_input->can_expand_shape = can_expand_shape;
	movement_input->keeps_small_shape = keeps_small_shape;
	movement_input->enabled = 1;
}

// Tracks the position and velocity requested by the animation.
// @retail 0x1e67f0
void character_physics_set_tracking_input(s_character_physics_motion_input *movement_input,
	s_character_physics_component *unused, c_animation_in_graph animation_id,
	point3f *physics_origin, point3f *target_position, point3f *target_velocity)
{
	movement_input->animation_id = animation_id;
	movement_input->physics_origin = *physics_origin;
	movement_input->target_position = *target_position;
	movement_input->target_velocity = *target_velocity;
	movement_input->enabled = 1;
}

// Records the target motion and distance for a lunge. Copies both vectors even without a target.
// @retail 0x1e6850
void character_physics_set_lunge_target(s_character_physics_motion_input *movement_input, byte has_lunge_target,
	point3f *target_position, point3f *target_velocity, real lunge_distance)
{
	movement_input->has_lunge_target = has_lunge_target;
	movement_input->lunge_target = *target_position;
	movement_input->lunge_target_velocity = *target_velocity;
	movement_input->lunge_distance = lunge_distance;
	movement_input->enabled = 1;
}

// Fills the shared fields of the character's contact request. The caller marks the request valid
// and fills in any mode-specific data.
// @retail 0x1e68a0
void character_physics_initialize_contact_input(s_character_physics_contact_input *contact_input,
	s_character_motion_header *physics_state, long settings_address, long component_index,
	long platform_index, bool at_rest, bool is_airborne, bool preserve_ground, bool recently_jumped,
	bool jumped, point3f *body_position, point3f *facing_point, point3f *control_point)
{
	contact_input->carrier_object_index = physics_state->carrier_object_index;
	contact_input->settled_carrier_index = physics_state->settled_carrier_index;
	contact_input->platform_object_index = platform_index;
	long source_mode = physics_state->mode;
	contact_input->movement_settings = settings_address;
	contact_input->havok_component_index = component_index;
	contact_input->physics_mode = source_mode;
	contact_input->flags = 0;
	contact_input->is_valid = 0;
	if (at_rest)
		contact_input->flags |= k_contact_input_at_rest_flag;
	else
		contact_input->flags &= ~k_contact_input_at_rest_flag;
	if (is_airborne)
		contact_input->flags |= k_contact_input_airborne_flag;
	else
		contact_input->flags &= ~k_contact_input_airborne_flag;
	if (preserve_ground)
		contact_input->flags |= k_contact_input_preserve_ground_flag;
	else
		contact_input->flags &= ~k_contact_input_preserve_ground_flag;
	if (recently_jumped)
		contact_input->flags |= k_contact_input_recently_jumped_flag;
	else
		contact_input->flags &= ~k_contact_input_recently_jumped_flag;
	if (jumped)
		contact_input->flags |= k_contact_input_jumped_flag;
	else
		contact_input->flags &= ~k_contact_input_jumped_flag;
	contact_input->body_position = *body_position;
	contact_input->facing_point = *facing_point;
	contact_input->control_point = *control_point;
}

// Records the request type and result at the current tick in the oldest of four slots.
// Ties go to the first slot with that time.
// @retail 0x1e6980
void player_request_history_record(s_player_request_history_entry *entries, short request_type, byte result)
{
	long index = 0;
	long oldest = entries[0].time;
	if (entries[1].time < oldest)
	{
		index = 1;
		oldest = entries[1].time;
	}
	if (entries[2].time < oldest)
	{
		index = 2;
		oldest = entries[2].time;
	}
	if (entries[3].time < oldest)
	{
		index = 3;
	}
	entries[index].time = g_game_time_globals->game_time;
	entries[index].request_type = request_type;
	entries[index].result = result;
}

#include "animation_state.h"
#include "normalize3d.h"
#include <math.h>
#include <string.h>
#include <xmmintrin.h>

bool g_character_physics_flight_animation_enabled = true;
bool g_character_flight_jitter_enabled;

// Scales flight velocity and acceleration by crouch, boost and speed scale. Control strength
// blends deceleration at zero input into acceleration at full input. When enabled, animation motion
// replaces the velocity component along its direction.
// @retail 0x1e6360
void character_physics_set_flight_input(s_biped_movement_input *movement_input, real bank_angle, long object_index, real crouch)
{
	s_biped_movement_input *state = movement_input;
	state->bank_angle = bank_angle;
	state->enabled = true;
	s_biped_movement const *definition = state->definition;
	real deceleration_weight = 1.0f - (magnitude3d(&state->control) < 1.0f ? magnitude3d(&state->control) : 1.0f);
	real factor = 1.0f;
	if (definition->flying_physics.crouch_velocity_modifier > 0.0f)
	{
		if (crouch == 1.0f)
			factor = definition->flying_physics.crouch_velocity_modifier;
		else if (crouch > 0.0f)
			factor = (definition->flying_physics.crouch_velocity_modifier - 1.0f) * crouch + 1.0f;
	}
	factor *= state->boost;
	vector3f limits;
	limits.i = (definition->flying_physics.max_velocity * state->scale) * factor;
	limits.j = (definition->flying_physics.max_sidestep_velocity * state->scale) * factor;
	limits.k = (definition->flying_physics.max_sidestep_velocity * state->scale) * factor;
	state->acceleration = ((1.0f - deceleration_weight) * definition->flying_physics.acceleration +
		definition->flying_physics.deceleration * deceleration_weight) * state->scale * factor;
	/* The separate factors and the read back from acceleration match the original's code. */
	state->direct_acceleration = state->acceleration;
	state->velocity.i = state->control.i * limits.i;
	state->velocity.j = state->control.j * limits.j;
	state->velocity.k = state->control.k * limits.k;
	if (g_character_physics_flight_animation_enabled)
	{
		vector3f movement;
		real angular;
		state->animation->movement_rate_get(object_index, &movement, &angular);
		real scale = state->scale;
		movement.i *= scale;
		movement.j *= scale;
		movement.k *= scale;
		vector3f direction = movement;
		real squared = length_sq3f(&direction);
		if (squared != 0.0f)
		{
			real inverse = vector_inverse_square_root(squared);
			particle_vector_scale(inverse, &direction);
		}
		vector3f_add_scaled(&state->velocity, &direction, 0.0f - dot3f(&state->velocity, &direction), &state->velocity);
		vector3f_add(&state->velocity, &movement, &state->velocity);
	}

	/* The tick and component index select a signed offset of 0, 10 or 20 percent of each axis limit. */
	if (g_character_flight_jitter_enabled)
	{
		long bits = g_game_time_globals->game_time * state->component_index;
		vector3f offset;
		offset.i = (bits & k_flight_jitter_enable_x) ? 1.0f : 0.0f;
		offset.j = (bits & k_flight_jitter_enable_y) ? 1.0f : 0.0f;
		offset.k = (bits & k_flight_jitter_enable_z) ? 1.0f : 0.0f;
		real sign_x = (bits & k_flight_jitter_positive_x) ? 1.0f : -1.0f;
		offset.i = sign_x * offset.i;
		real sign_y = (bits & k_flight_jitter_positive_y) ? 1.0f : -1.0f;
		offset.j = sign_y * offset.j;
		real sign_z = (bits & k_flight_jitter_positive_z) ? 1.0f : -1.0f;
		offset.k = sign_z * offset.k;
		real scale_x = (bits & k_flight_jitter_full_x) ? 1.0f : 0.5f;
		offset.i = scale_x * offset.i;
		real scale_y = (bits & k_flight_jitter_full_y) ? 1.0f : 0.5f;
		offset.j = scale_y * offset.j;
		real scale_z = (bits & k_flight_jitter_full_z) ? 1.0f : 0.5f;
		offset.k = scale_z * offset.k;
		offset.i *= k_flight_jitter_max_fraction;
		offset.j *= k_flight_jitter_max_fraction;
		offset.k *= k_flight_jitter_max_fraction;
		offset.i *= limits.i;
		offset.j *= limits.j;
		offset.k *= limits.k;
		vector3f_add(&state->velocity, &offset, &state->velocity);
	}
}

// Fills the shared fields of the movement input and applies animation motion unless the unit holds
// a death pose. When snap_to_facing_goal and turning are set, a turn near the
// facing goal can snap to it and set flag bit 5. The copies with memcpy match the original's code.
// @retail 0x1e5bb0
void character_physics_initialize_movement_input(s_biped_movement_input *state, void *physics,
	void *animation_state, real speed_scale, long component_index, long object_index,
	void const *definition, long collision_layer, bool is_physics_active, bool turning,
	bool snap_to_facing_goal, bool holds_death_pose, bool at_rest, bool is_airborne,
	bool is_slipping, bool is_stunned, real gravity, real boost,
	vector3f const *control, point3f const *position, vector3f const *forward, vector3f const *up,
	vector3f const *facing_goal, vector3f const *facing, vector3f const *body_velocity, long requested_shape)
{
	s_animation_state *animation = (s_animation_state *)animation_state;
	s_havok_component *component = (s_havok_component *)(g_havok_components->data + (component_index & 0xffff) * (long)sizeof(s_havok_component));
	// Carry the current support and contact conditions into this move.
	state->mode = ((s_character_motion_header *)physics)->mode;
	state->definition = (s_biped_movement const *)definition;
	state->component_index = component_index;
	state->carrier_object_index = ((s_character_motion_header *)physics)->carrier_object_index;
	state->settled_carrier_index = ((s_character_motion_header *)physics)->settled_carrier_index;
	state->collision_layer = collision_layer;
	state->flags = 0;
	state->animation = animation;
	state->scale = speed_scale;
	if (is_physics_active)
		state->flags |= k_movement_input_physics_active_flag;
	else
		state->flags &= ~k_movement_input_physics_active_flag;
	bit_vector_set(&state->flags, _movement_input_at_rest_bit, at_rest);
	bit_vector_set(&state->flags, _movement_input_airborne_bit, is_airborne);
	bit_vector_set(&state->flags, _movement_input_slipping_bit, is_slipping);
	bit_vector_set(&state->flags, _movement_input_stunned_bit, is_stunned);
	if (!((bool)((component->flags >> _havok_component_rotation_locked_bit) & 1)))
		state->flags |= k_movement_input_rotation_unlocked_flag;
	else
		state->flags &= ~k_movement_input_rotation_unlocked_flag;
	state->gravity = gravity;
	state->boost = boost;
	// Keep the body's motion separate from the requested movement.
	memcpy(&state->control, control, sizeof(vector3f));
	memcpy(&state->position, position, sizeof(point3f));
	memcpy(&state->forward, forward, sizeof(vector3f));
	memcpy(&state->up, up, sizeof(vector3f));
	memcpy(&state->facing, facing, sizeof(vector3f));
	memcpy(&state->facing_goal, facing_goal, sizeof(vector3f));
	memcpy(&state->body_velocity, body_velocity, sizeof(vector3f));
	state->requested_shape = (c_z_shape_view *)requested_shape;
	memcpy(&state->velocity, g_real_math_zero_vector3d, sizeof(vector3f));
	state->acceleration = k_default_movement_acceleration;
	state->direct_acceleration = 0.0f;
	state->enabled = false;
	// A death pose contributes neither speed nor turning.
	if (animation->graph_tag_index != NONE && animation->channels[_animation_channel_base].graph_tag_index != NONE &&
		animation->channels[_animation_channel_base].animation_id.index != NONE && !holds_death_pose)
	{
		vector3f movement;
		real turn_rate;
		animation->movement_rate_get(object_index, &movement, &turn_rate);
		vector3f_scale(&movement, state->scale, &state->velocity);
		// Apply one tick of turning around the biped's up axis.
		if (!(fabs(turn_rate) < k_minimum_rotation_rate))
		{
			vector3f rotated;
			memcpy(&rotated, &state->forward, sizeof(vector3f));
			real rotation = turn_rate * g_game_time_globals->seconds_per_tick;
			real sine = (real)sin(rotation);
			real cosine = (real)cos(rotation);
			rotate_direction(&rotated, &state->up, sine, cosine);
			if (snap_to_facing_goal && turning)
			{
				real alignment = dot3f(facing_goal, &state->forward);
				/* Snap on crossing the goal, or on turning away when already nearly aligned. */
				if (alignment > k_facing_snap_cosine_limit)
				{
					vector3f old_cross;
					vector3f new_cross;
					cross3f(facing_goal, &state->forward, &old_cross);
					cross3f(facing_goal, &rotated, &new_cross);
					bool moved_away = false;
					if (alignment > k_facing_near_aligned_cosine && alignment > dot3f(facing_goal, &rotated))
						moved_away = true;
					if (dot3f(&state->up, &old_cross) * dot3f(&state->up, &new_cross) <= 0.0f || moved_away)
					{
						memcpy(&rotated, facing_goal, sizeof(vector3f));
						state->flags |= k_movement_input_facing_goal_reached_flag;
					}
				}
			}
			memcpy(&state->forward, &rotated, sizeof(vector3f));
		}
	}
}

struct s_shape_state;

/* Turns the character's forward and up vectors according to its physics mode, despite the const qualifiers.
   Animation tracking and lunging leave both axes alone. The order of the parameters matches
   the calls in the original. */
// @retail 0x1e5af0
void character_physics_update_orientation(void *physics, vector3f const *forward, vector3f const *up,
	s_biped_movement_input *movement_input)
{
	switch (((s_character_motion_header *)physics)->mode)
	{
	case _biped_physics_walking:
		character_physics_orient_walker((s_shape_state *)((byte *)physics + 0x10),
			(vector3f *)up, (vector3f *)forward, movement_input);
		break;
	case _biped_physics_flying:
		character_physics_orient_flyer((vector3f *)forward, (vector3f *)up, (byte *)movement_input, (long *)((byte *)physics + 0x10));
		break;
	case _biped_physics_ragdoll:
		biped_ragdoll_align_to_ground((vector3f *)forward, (vector3f *)up, (s_biped_movement_input *)movement_input);
		break;
	case _biped_physics_animation:
		break;
	case _biped_physics_vertical_animation:
		break;
	case _biped_physics_lunge:
		break;
	default:
		__assume(0);
	}
}
