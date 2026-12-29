// @flags /O2 /arch:SSE /Gr
/* The physics modes of bipeds and creatures, such as walking, flying or a lunge (e_biped_physics_mode). Start at
   character_physics_set_mode for mode changes, character_physics_update_contacts for support and
   character_physics_initialize_movement_input for the next move. The functions character_physics_set_..._input
   add what one mode needs to that input. character_physics_move.cpp then computes the move.
   character_physics_update_orientation turns the body axes. character_physics_select_animation_direction
   chooses the movement animation's direction.
   Both kinds of character pass their physics state as raw storage. It starts with the same motion header. */

#include "physlib_components.h"
#include "character_physics_records.h"
#include "object_tag_definitions.h"
#include "unit_record.h"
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
#include "game_physlib_world.h"
#include "character_physics_flight.h"
#include "vector_magnitudes.h"
#include "float_rounding.h"

#define _physlib_component_rotation_locked_bit 1

#define k_unlimited_walking_acceleration 3.4028234663852886e+38f
#define k_default_movement_acceleration 4.8f
#define k_minimum_rotation_rate 0.0001f
#define k_facing_snap_cosine_limit 0.5f
#define k_facing_near_aligned_cosine 0.99f

/* Bits of a number made from the tick count and the character's component. They choose the jitter of a flyer:
   on each axis none, half or all of the largest offset, toward either side. */
#define k_flight_jitter_enable_x 1
#define k_flight_jitter_enable_y 2
#define k_flight_jitter_enable_z 4
#define k_flight_jitter_positive_x 8
#define k_flight_jitter_positive_y 16
#define k_flight_jitter_positive_z 32
#define k_flight_jitter_full_x 64
#define k_flight_jitter_full_y 128
#define k_flight_jitter_full_z 256
#define k_flight_jitter_max_fraction 0.2f /* of the speed limit on that axis */

/* What a character remembers for its physics. The state of the current mode follows the header.
   Walking stores the surface underfoot. Fallen mode tracks a dead or knocked down body. Animation tracking
   moves the body toward the position requested by the animation. */
struct s_character_physics_component
{
	s_character_motion_header header;
	union
	{
		s_walker_state walker;
		s_biped_ragdoll_state ragdoll;
		vector3f tracked_position;
		struct
		{
			long flight_recovery_ticks;
			vector3f recovery_angular_velocity;
		};
	} mode_state; /* Lunges and animation tracking use private records at this same address. */
};
CHECK_OFFSET(s_character_physics_component, mode_state, 0x10);
CHECK_OFFSET(s_character_physics_component, mode_state.walker.support_component_index, 0x2c);
CHECK_OFFSET(s_character_physics_component, mode_state.walker.matrix, 0x34);
CHECK_OFFSET(s_character_physics_component, mode_state.walker.normal, 0x74);
CHECK_OFFSET(s_character_physics_component, mode_state.recovery_angular_velocity, 0x14);

// Sets the physics mode and resets its state even if the mode stays the same.
// Entering or leaving ragdoll or animation tracking rebuilds this object's bodies if it has a physics component.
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

		case _biped_physics_fallen:
			break;

		case _biped_physics_animation:
		case _biped_physics_vertical_animation:
			character_physics_end_animation_tracking(physics_state->header.object_index, (s_animation_tracking_state *)&physics_state->mode_state);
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
		character_physics_reset_walker(&physics_state->mode_state.walker);
		break;

	case _biped_physics_flying:
		physics_state->mode_state.flight_recovery_ticks = 0;
		physics_state->mode_state.recovery_angular_velocity = *g_real_math_zero_vector3d;
		break;

	case _biped_physics_fallen:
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
		character_physics_begin_animation_tracking((s_animation_tracking_state *)&physics_state->mode_state, &point,
			new_mode_byte == _biped_physics_vertical_animation);
		break;
	}

	default:
		__assume(0);
	}

	// Rebuild the bodies even when switching from one animation tracking mode to the other.
	byte current_mode = physics_state->header.mode;

	if (old_mode != current_mode &&
		(old_mode == _biped_physics_fallen || current_mode == _biped_physics_fallen ||
		old_mode == _biped_physics_animation || old_mode == _biped_physics_vertical_animation ||
		current_mode == _biped_physics_animation || current_mode == _biped_physics_vertical_animation))
	{
		physlib_object_rebuild_component(physics_state->header.object_index, 0);
	}
}

// Updates ground contact or saves the body's position for animation tracking.
// The current carrier is an object that may support the character. A matching result->object_index
// confirms it as the settled carrier. Losing the current carrier clears the settled index.
// @retail 0x1e5a60
void character_physics_update_contacts(void *physics, s_biped_physics_result *result, s_biped_physics_input const *input)
{
	s_character_physics_component *state = (s_character_physics_component *)physics;
	result->contact_index = NONE;
	result->touching_object_index = NONE;
	result->object_index = NONE;
	result->flags = k_contact_airborne;

	// Walking and ragdoll take the shared request and result as raw pointers.
	switch (state->header.mode)
	{
	case _biped_physics_walking:
		character_physics_update_ground_contact((byte const *)input, &state->mode_state.walker, (byte *)result);
		break;
	case _biped_physics_flying:
		break;
	case _biped_physics_fallen:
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

	// A change of carrier alone leaves the settled index in place.
	long carrier_object_index = state->header.carrier_object_index;
	long object_index = result->object_index;
	if (object_index == carrier_object_index)
		state->header.settled_carrier_index = object_index;
	else if (carrier_object_index == NONE)
		state->header.settled_carrier_index = carrier_object_index;
}

/* Standing and crouched walking settings from the globals tag, the game's shared tuning data.
   Its player_information byte pointer also supplies the zoom settings in unit_view_scaling.h.
   Speeds are in world units per second, accelerations in world units per second squared.
   airborne_acceleration_bits is a real: the limit of the horizontal acceleration in the air. It is copied as
   a long to match the original's code. */
struct s_physics_movement_settings
{
	byte unknown00[0x24];
	real limited_speed; /* forward, while the caller limits the character */
	byte unknown28[4];
	real forward;
	real backward;
	real sideways;
	real acceleration;
	real crouched_forward;
	real crouched_backward;
	real crouched_sideways;
	real crouched_acceleration;
	long airborne_acceleration_bits;
};
CHECK_OFFSET(s_physics_movement_settings, limited_speed, 0x24);
CHECK_OFFSET(s_physics_movement_settings, forward, 0x2c);
CHECK_OFFSET(s_physics_movement_settings, crouched_forward, 0x3c);
CHECK_OFFSET(s_physics_movement_settings, airborne_acceleration_bits, 0x4c);

// Fills in support and movement input for walking. Outside scripted animation, player speeds blend
// standing and crouching speeds on the ground and use standing speeds in the air. After a script, the caller
// can limit this branch to limited_speed times positive forward input. If the control vector exceeds
// unit length, divide its horizontal components by its full length. Leave the vertical component unchanged.
// @retail 0x1e6120
void character_physics_set_walking_input(s_biped_movement_input *movement_input, void *physics,
	bool scripted_animation, bool limited, bool has_external_force, real stun_fraction, real crouch)
{
	s_biped_movement_input *input = movement_input;
	bool is_limited = limited;
	s_character_physics_component *physics_state = (s_character_physics_component *)physics;
	input->support_component_index = physics_state->mode_state.walker.support_component_index;
	input->matrix = physics_state->mode_state.walker.matrix;
	input->support_normal = physics_state->mode_state.walker.normal;
	input->stun_fraction = stun_fraction;
	input->has_external_force = has_external_force;
	input->direction = input->forward;
	input->mode_input_ready = true;

	// Player controls replace the animation's velocity. Its turn remains in forward.
	real blend = (input->flags & k_movement_input_airborne_flag) ? 0.0f : crouch;
	if ((bool)((input->definition->flags >> _biped_movement_player_speeds_bit) & 1) && !scripted_animation)
	{
		s_physics_movement_settings *settings = (s_physics_movement_settings *)g_globals_tag->player_information;
		vector3f control = input->control;
		real squared = control.k * control.k;
		squared += control.j * control.j;
		squared += control.i * control.i;
		if (squared > 1.0f)
		{
			unrounded_real scale = 1.0f / (unrounded_real)sqrt(squared);
			control.i = (real)(control.i * scale);
			control.j = (real)(control.j * scale);
		}
		real remaining = 1.0f - blend;
		if (control.i > 0.0f)
			input->velocity.i = settings->forward * remaining + settings->crouched_forward * blend;
		else
			input->velocity.i = settings->backward * remaining + settings->crouched_backward * blend;
		input->velocity.j = settings->sideways * remaining + settings->crouched_sideways * blend;
		input->velocity.k = 0.0f;
		input->acceleration = settings->acceleration * remaining + settings->crouched_acceleration * blend;
		input->airborne_acceleration_bits = settings->airborne_acceleration_bits;
		if (is_limited)
		{
			input->velocity.i = control.i > 0.0f ? settings->limited_speed : 0.0f;
			input->velocity.j = 0.0f;
		}
		input->velocity.i *= control.i;
		input->velocity.j *= control.j;
		input->direction = input->facing_goal;
	}
	else if (!(input->flags & k_movement_input_slipping_flag) && !(input->flags & k_movement_input_airborne_flag))
		// Firm footing removes the usual acceleration limit on animation motion.
		input->acceleration = k_unlimited_walking_acceleration;
}

// Chooses the movement animation direction by mode. Snapping to the facing goal lets idle
// interrupt the turn. The caller passes byte pointers to the component and movement input.
// @retail 0x1e5b50
void character_physics_select_animation_direction(const byte *state, s_biped_physics_move *output,
	const byte *movement_input)
{
	if (((s_biped_movement_input const *)movement_input)->low_flags & k_movement_input_facing_goal_reached_flag)
	{
		output->direction = _movement_direction_idle;
		output->may_interrupt = true;
	}
	else
	{
		switch (((s_character_physics_component const *)state)->header.mode)
		{
		case _biped_physics_walking:
			character_physics_select_step_direction(output, (s_biped_movement_input const *)movement_input);
			break;
		case _biped_physics_flying:
			character_physics_select_flight_direction((s_biped_movement_input const *)movement_input, output);
			break;
		case _biped_physics_fallen:
			break;
		case _biped_physics_lunge:
			biped_lunge_set_step_direction((s_biped_movement_input *)movement_input, output);
			break;
		case _biped_physics_animation:
			character_physics_choose_vertical_direction(output,
				(s_animation_tracking_state const *)&((s_character_physics_component const *)state)->mode_state,
				(s_biped_movement_input const *)movement_input);
			break;
		case _biped_physics_vertical_animation:
			character_physics_choose_vertical_direction(output,
				(s_animation_tracking_state const *)&((s_character_physics_component const *)state)->mode_state,
				(s_biped_movement_input const *)movement_input);
			break;
		default:
			__assume(0);
		}
	}
}

#include "character_motion_input.h"

// Fills in the input for a fallen body: its support direction and which collision sphere it can use.
// The direction is the ground normal, or world up while contact_ticks is zero. At rest, contact_ticks
// can count up even without support. can_expand_shape allows a later sphere that fits.
// keeps_small_shape overrides it and selects the first sphere.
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
	movement_input->mode_input_ready = 1;
}

// Fills in the input for animation tracking: the current animation and the position and velocity that it asks for.
// @retail 0x1e67f0
void character_physics_set_tracking_input(s_character_physics_motion_input *movement_input,
	s_character_physics_component *unused, c_animation_in_graph animation_id,
	point3f *physics_origin, point3f *target_position, point3f *target_velocity)
{
	movement_input->animation_id = animation_id;
	movement_input->physics_origin = *physics_origin;
	movement_input->target_position = *target_position;
	movement_input->target_velocity = *target_velocity;
	movement_input->mode_input_ready = 1;
}

// Fills in the input for a lunge: the target's motion and distance. Copies both vectors even without a target.
// @retail 0x1e6850
void character_physics_set_lunge_target(s_character_physics_motion_input *movement_input, byte has_lunge_target,
	point3f *target_position, point3f *target_velocity, real lunge_distance)
{
	movement_input->has_lunge_target = has_lunge_target;
	movement_input->lunge_target = *target_position;
	movement_input->lunge_target_velocity = *target_velocity;
	movement_input->lunge_distance = lunge_distance;
	movement_input->mode_input_ready = 1;
}

// Fills the shared fields of the character's contact request. The caller marks the request valid
// and fills in any mode-specific data. character_world_position is the object's world position.
// Animation tracking supplies the main physics body's position separately.
// @retail 0x1e68a0
void character_physics_initialize_contact_input(s_character_physics_contact_input *contact_input,
	s_character_motion_header *physics_state, long settings_address, long component_index,
	long platform_index, bool at_rest, bool is_airborne, bool skip_ground_search, bool recently_jumped,
	bool jumped, point3f *character_world_position, point3f *facing_vector, point3f *control_vector)
{
	contact_input->carrier_object_index = physics_state->carrier_object_index;
	contact_input->settled_carrier_index = physics_state->settled_carrier_index;
	contact_input->platform_object_index = platform_index;
	long source_mode = physics_state->mode;
	contact_input->movement_settings = settings_address;
	contact_input->physlib_component_index = component_index;
	contact_input->physics_mode = source_mode;
	contact_input->flags = 0;
	contact_input->is_valid = 0;

	// The caller reports the jump itself separately from the short delay that follows it.
	if (at_rest)
		contact_input->flags |= k_contact_input_at_rest_flag;
	else
		contact_input->flags &= ~k_contact_input_at_rest_flag;
	if (is_airborne)
		contact_input->flags |= k_contact_input_airborne_flag;
	else
		contact_input->flags &= ~k_contact_input_airborne_flag;
	if (skip_ground_search)
		contact_input->flags |= k_contact_input_skip_ground_search_flag;
	else
		contact_input->flags &= ~k_contact_input_skip_ground_search_flag;
	if (recently_jumped)
		contact_input->flags |= k_contact_input_recently_jumped_flag;
	else
		contact_input->flags &= ~k_contact_input_recently_jumped_flag;
	if (jumped)
		contact_input->flags |= k_contact_input_jumped_flag;
	else
		contact_input->flags &= ~k_contact_input_jumped_flag;

	contact_input->character_world_position = *character_world_position;
	/* These two vectors travel through the point members of the input unions. */
	contact_input->facing_point = *facing_vector;
	contact_input->control_point = *control_vector;
}

#include "animation_state.h"
#include "normalize3d.h"
#include <math.h>
#include <string.h>
#include <xmmintrin.h>

/* Two switches for character_physics_set_flight_input: whether the animation's own movement drives a flyer, and
   whether a changing offset makes it waver. Nothing in the source changes either. */
bool g_character_physics_flight_animation_enabled = true;
bool g_character_flight_jitter_enabled;

// Fills in flight input. Crouch, boost and speed scale affect velocity and acceleration.
// Control strength blends deceleration at zero input into acceleration at full input.
// Optional animation motion uses only
// the speed scale and replaces velocity along its direction. Optional jitter comes last.
// @retail 0x1e6360
void character_physics_set_flight_input(s_biped_movement_input *movement_input, real bank_angle, long object_index, real crouch)
{
	s_biped_movement_input *input = movement_input;
	input->bank_angle = bank_angle;
	input->mode_input_ready = true;
	s_biped_movement const *definition = input->definition;
	real deceleration_weight = 1.0f - (magnitude3d(&input->control) < 1.0f ? magnitude3d(&input->control) : 1.0f);
	real factor = 1.0f;
	if (definition->flying_physics.crouch_velocity_modifier > 0.0f)
	{
		if (crouch == 1.0f)
			factor = definition->flying_physics.crouch_velocity_modifier;
		else if (crouch > 0.0f)
			factor = (definition->flying_physics.crouch_velocity_modifier - 1.0f) * crouch + 1.0f;
	}
	factor *= input->boost;
	vector3f limits;
	limits.i = (definition->flying_physics.max_velocity * input->scale) * factor;
	limits.j = (definition->flying_physics.max_sidestep_velocity * input->scale) * factor;
	limits.k = (definition->flying_physics.max_sidestep_velocity * input->scale) * factor;
	input->acceleration = ((1.0f - deceleration_weight) * definition->flying_physics.acceleration +
		definition->flying_physics.deceleration * deceleration_weight) * input->scale * factor;
	/* The separate factors and the read back from acceleration match the original's code. */
	input->airborne_acceleration = input->acceleration;
	input->velocity.i = input->control.i * limits.i;
	input->velocity.j = input->control.j * limits.j;
	input->velocity.k = input->control.k * limits.k;

	// Animation motion leaves the perpendicular part of the control velocity alone.
	if (g_character_physics_flight_animation_enabled)
	{
		vector3f movement;
		real angular;
		input->animation->movement_rate_get(object_index, &movement, &angular);
		real scale = input->scale;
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
		vector3f_add_scaled(&input->velocity, &direction, 0.0f - dot3f(&input->velocity, &direction), &input->velocity);
		vector3f_add(&input->velocity, &movement, &input->velocity);
	}

	/* The tick and component index select a signed offset of 0, 10 or 20 percent of each axis limit. */
	if (g_character_flight_jitter_enabled)
	{
		long bits = g_game_time_globals->game_time * input->component_index;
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
		vector3f_add(&input->velocity, &offset, &input->velocity);
	}
}

// Initializes shared movement input. With a valid base animation and no held death pose, it asks
// the animation state for velocity and turning. A turn can snap to the facing goal and set
// k_movement_input_facing_goal_reached_flag.
// Snapping requires both snap_to_facing_goal and turning. The initial dot product of forward
// and the facing goal must exceed 0.5.
// The copies with memcpy match the original's code.
// @retail 0x1e5bb0
void character_physics_initialize_movement_input(s_biped_movement_input *input, void *physics,
	void *animation_state, real speed_scale, long component_index, long object_index,
	void const *definition, long collision_layer, bool is_physics_active, bool turning,
	bool snap_to_facing_goal, bool holds_death_pose, bool at_rest, bool is_airborne,
	bool is_slipping, bool is_stunned, real gravity, real boost,
	vector3f const *control, point3f const *position, vector3f const *forward, vector3f const *up,
	vector3f const *facing_goal, vector3f const *facing, vector3f const *body_velocity, long requested_shape)
{
	// Bipeds and creatures pass their animation and movement settings through the same untyped interface.
	s_animation_state *animation = (s_animation_state *)animation_state;
	s_physlib_component *component = (s_physlib_component *)(g_physlib_components->data +
		(component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));

	// Carry the current support and contact conditions into this move.
	input->mode = ((s_character_motion_header *)physics)->mode;
	input->definition = (s_biped_movement const *)definition;
	input->component_index = component_index;
	input->carrier_object_index = ((s_character_motion_header *)physics)->carrier_object_index;
	input->settled_carrier_index = ((s_character_motion_header *)physics)->settled_carrier_index;
	input->collision_layer = collision_layer;
	input->flags = 0;
	input->animation = animation;
	input->scale = speed_scale;
	if (is_physics_active)
		input->flags |= k_movement_input_physics_active_flag;
	else
		input->flags &= ~k_movement_input_physics_active_flag;
	bit_vector_set(&input->flags, _movement_input_at_rest_bit, at_rest);
	bit_vector_set(&input->flags, _movement_input_airborne_bit, is_airborne);
	bit_vector_set(&input->flags, _movement_input_slipping_bit, is_slipping);
	bit_vector_set(&input->flags, _movement_input_stunned_bit, is_stunned);
	if (!((bool)((component->flags >> _physlib_component_rotation_locked_bit) & 1)))
		input->flags |= k_movement_input_rotation_unlocked_flag;
	else
		input->flags &= ~k_movement_input_rotation_unlocked_flag;
	input->gravity = gravity;
	input->boost = boost;

	// Keep the body's motion separate from the requested movement.
	memcpy(&input->control, control, sizeof(vector3f));
	memcpy(&input->position, position, sizeof(point3f));
	memcpy(&input->forward, forward, sizeof(vector3f));
	memcpy(&input->up, up, sizeof(vector3f));
	memcpy(&input->facing, facing, sizeof(vector3f));
	memcpy(&input->facing_goal, facing_goal, sizeof(vector3f));
	memcpy(&input->body_velocity, body_velocity, sizeof(vector3f));
	// The caller passes the standing shape's address as a long, or zero to skip the test.
	input->requested_shape = (c_shape_kind_view *)requested_shape;
	memcpy(&input->velocity, g_real_math_zero_vector3d, sizeof(vector3f));
	input->acceleration = k_default_movement_acceleration;
	input->airborne_acceleration = 0.0f;
	input->mode_input_ready = false;

	// A death pose contributes neither speed nor turning.
	if (animation->graph_tag_index != NONE && animation->channels[_animation_channel_base].graph_tag_index != NONE &&
		animation->channels[_animation_channel_base].animation_id.index != NONE && !holds_death_pose)
	{
		vector3f movement;
		real turn_rate;
		animation->movement_rate_get(object_index, &movement, &turn_rate);
		vector3f_scale(&movement, input->scale, &input->velocity);
		// Apply one tick of turning around the character's up axis.
		if (!(fabs(turn_rate) < k_minimum_rotation_rate))
		{
			vector3f rotated;
			memcpy(&rotated, &input->forward, sizeof(vector3f));
			real rotation = turn_rate * g_game_time_globals->seconds_per_tick;
			real sine = (real)sin(rotation);
			real cosine = (real)cos(rotation);
			rotate_direction(&rotated, &input->up, sine, cosine);
			if (snap_to_facing_goal && turning)
			{
				real alignment = dot3f(facing_goal, &input->forward);
				/* Snap if this tick's turn about the up axis touches or passes the goal direction,
				   or if it turns away from the goal when nearly aligned. */
				if (alignment > k_facing_snap_cosine_limit)
				{
					vector3f old_cross;
					vector3f new_cross;
					cross3f(facing_goal, &input->forward, &old_cross);
					cross3f(facing_goal, &rotated, &new_cross);
					bool moved_away = false;
					if (alignment > k_facing_near_aligned_cosine && alignment > dot3f(facing_goal, &rotated))
						moved_away = true;
					if (dot3f(&input->up, &old_cross) * dot3f(&input->up, &new_cross) <= 0.0f || moved_away)
					{
						memcpy(&rotated, facing_goal, sizeof(vector3f));
						input->flags |= k_movement_input_facing_goal_reached_flag;
					}
				}
			}
			memcpy(&input->forward, &rotated, sizeof(vector3f));
		}
	}
}

/* Turns the character's forward and up vectors according to its physics mode, despite the const qualifiers.
   Animation tracking and lunging leave both axes alone. The order of the parameters matches
   the calls in the original. */
// @retail 0x1e5af0
void character_physics_update_orientation(void *physics, vector3f const *forward, vector3f const *up,
	s_biped_movement_input *movement_input)
{
	switch (((s_character_physics_component *)physics)->header.mode)
	{
	case _biped_physics_walking:
		character_physics_orient_walker(
			&((s_character_physics_component *)physics)->mode_state.walker,
			(vector3f *)up, (vector3f *)forward, movement_input);
		break;
	case _biped_physics_flying:
		character_physics_orient_flyer((vector3f *)forward, (vector3f *)up, movement_input,
			(s_character_flight_recovery *)&((s_character_physics_component *)physics)->mode_state.flight_recovery_ticks);
		break;
	case _biped_physics_fallen:
		biped_ragdoll_align_to_ground((vector3f *)forward, (vector3f *)up, movement_input);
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
