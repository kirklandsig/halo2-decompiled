// @flags /O2 /arch:SSE /Gr
/* The physics of a character by its mode: 1 walking, 2 flying, 3 ragdoll, 4 and 5 moved by its animation (5
   vertically), 6 lunging. The functions here change the mode, call the code of the current mode, and fill in
   the input of the contact test and of the next move. character_physics_move.cpp computes the move. */

#include "havok_components.h"
#include "character_physics_records.h"
#include "object_tag_definitions.h"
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

struct s_shape_contact;
struct s_shape_side;
struct s_flight_control_input;
struct s_flight_direction_result;
struct s_tracking_result;
struct s_tracking_source;
struct s_tracking_target;
struct s_unknown_object;
struct s_unknown_output;

struct s_biped_movement_input;
struct s_biped_physics_input;
struct s_shape_state;

/* Changes the physics mode of a character. The state starts with the mode, has the object at +4 and the
   data of the mode from +0x10 on. Going into or out of the modes 3, 4 and 5 builds the physics body anew. */
// @retail 0x1e54d0
void character_physics_set_mode(void *state, long mode)
{
	byte *physics_state = (byte *)state;
	byte old_mode_byte = physics_state[0];
	long old_mode = old_mode_byte;

	if (old_mode_byte != 0)
	{
		switch (old_mode)
		{
		case 1:
			break;

		case 2:
			break;

		case 3:
			break;

		case 4:
		case 5:
			character_physics_end_animation_tracking(*(long *)(physics_state + 4), (s_tracked_point *)(physics_state + 0x10));
			break;

		case 6:
			break;

		default:
			__assume(0);
		}
	}

	byte new_mode_byte = (byte)mode;
	physics_state[0] = new_mode_byte;

	switch (new_mode_byte)
	{
	case 1:
		character_physics_reset_walker((s_shape_state *)(physics_state + 0x10));
		break;

	case 2:
		*(long *)(physics_state + 0x10) = 0;
		*(vector3f *)(physics_state + 0x14) = *g_real_math_zero_vector3d;
		break;

	case 3:
		biped_ragdoll_reset((s_biped_ragdoll_state *)(physics_state + 0x10));
		break;

	case 6:
		biped_lunge_reset((s_ease_state *)(physics_state + 0x10));
		break;

	case 4:
	case 5:
	{
		point3f point;
		object_get_world_position(*(long *)(physics_state + 4), &point);
		character_physics_begin_animation_tracking((s_tracked_point *)(physics_state + 0x10), &point, new_mode_byte == 5);
		break;
	}

	default:
		__assume(0);
	}

	byte current_mode = physics_state[0];

	if (old_mode != current_mode &&
		(old_mode == 3 || current_mode == 3 ||
		 old_mode == 4 || old_mode == 5 ||
		 current_mode == 4 || current_mode == 5))
	{
		havok_object_rebuild_component(*(long *)(physics_state + 4), 0);
	}
}

// Finds what the character stands on, or notes the position of the body in the modes 4 and 5. When the object
// found is the one already stored at +8 of the state, it is stored at +0xc as well. With none at +8, +0xc
// becomes NONE too.
// @retail 0x1e5a60
void character_physics_update_contacts(void *physics, s_biped_physics_result *result, s_biped_physics_input const *input)
{
	byte *state = (byte *)physics;
	result->contact_index = NONE;
	result->supporting_object_index = NONE;
	result->object_index = NONE;
	result->flags = 1;
	switch (*state)
	{
	case 1: character_physics_update_ground_contact((byte const *)input, (s_shape_state *)(state + 0x10), (byte *)result); break;
	case 2: break;
	case 3: biped_ragdoll_update_support((s_biped_ragdoll_state *)(state + 0x10), (dword *)result, (byte const *)input); break;
	case 4:
	case 5: *(vector3f *)(state + 0x10) = input->offset; break;
	case 6: break;
	default: __assume(0);
	}
	long old_index = *(long *)(state + 8);
	long object_index = result->object_index;
	if (object_index == old_index)
		*(long *)(state + 0xc) = object_index;
	else if (old_index == NONE)
		*(long *)(state + 0xc) = old_index;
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
	real speed;
	real crouched_forward;
	real crouched_backward;
	real crouched_sideways;
	real crouched_speed;
	long airborne_acceleration;
};

struct s_physics_movement_globals
{
	byte field_0[0x134];
	s_physics_movement_settings *settings;
};

// With definition bit 2 set and airborne false, scales the controls by walking speeds blended from
// standing to crouching (crouch from 0 to 1). Movement flag bit 2 forces standing speeds.
// The limited setting scales only positive forward input by limited_speed.
// @retail 0x1e6120
void character_physics_set_walking_input(s_biped_movement_input *movement_input, void *physics,
	bool airborne, bool limited, bool has_external_force, real rate, real crouch)
{
	s_biped_movement_input *state = movement_input;
	bool is_limited = limited;
	s_physics_movement_input *input = (s_physics_movement_input *)physics;
	state->support_component_index = input->index;
	state->matrix = input->matrix;
	state->support_normal = input->vector;
	state->rate = rate;
	state->has_external_force = has_external_force;
	state->direction = state->forward;
	state->enabled = true;
	real blend = (state->flags & 4) ? 0.0f : crouch;
	if ((bool)((state->definition->flags >> 2) & 1) && !airborne)
	{
		s_physics_movement_settings *settings = ((s_physics_movement_globals *)g_globals_tag)->settings;
		vector3f control = state->control;
		real squared = control.k * control.k;
		squared += control.j * control.j;
		squared += control.i * control.i;
		if (squared > 1.0f)
		{
			real scale = 1.0f / (real)sqrt(squared);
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
		state->speed = settings->speed * remaining + settings->crouched_speed * blend;
		state->airborne_acceleration = settings->airborne_acceleration;
		if (is_limited)
		{
			state->velocity.i = control.i > 0.0f ? settings->limited_speed : 0.0f;
			state->velocity.j = 0.0f;
		}
		state->velocity.i *= control.i;
		state->velocity.j *= control.j;
		state->direction = state->facing_goal;
	}
	else if (!(state->flags & 8) && !(state->flags & 4))
		state->speed = 3.4028234663852886e+38f;
}

/* the start of the move that the character physics computes */
struct s_contact_dispatch_output
{
	long field_0;
	long direction;
	bool forced;
};

// Chooses the direction of the movement animation for the current mode. Once the turn toward the facing goal
// is finished (bit 5 of the input's flags), the direction is idle (1) and forced.
// @retail 0x1e5b50
void character_physics_select_animation_direction(const byte *state, s_contact_dispatch_output *output, const byte *contact)
{
	if (contact[0x14] & 0x20)
	{
		output->direction = 1;
		output->forced = true;
	}
	else
	{
		switch (*state)
		{
		case 1: character_physics_select_step_direction((s_shape_side *)output, (const s_shape_contact *)contact); break;
		case 2: character_physics_select_flight_direction((const s_flight_control_input *)contact, (s_flight_direction_result *)output); break;
		case 3: break;
		case 6: biped_lunge_set_step_direction((s_unknown_object *)contact, (s_unknown_output *)output); break;
		case 4: character_physics_choose_vertical_direction((s_tracking_result *)output, (const s_tracking_source *)(state + 0x10), (const s_tracking_target *)contact); break;
		case 5: character_physics_choose_vertical_direction((s_tracking_result *)output, (const s_tracking_source *)(state + 0x10), (const s_tracking_target *)contact); break;
		default: __assume(0);
		}
	}
}

struct s_character_physics_component
{
	byte unknown00[0x10];
	point3f position;
	byte unknown1c;
	byte has_position;
};

#include "animation_graph_lookups.h"

struct s_character_physics_motion_input
{
	long unknown00;
	byte enabled;
	byte unknown05[0x27];
	point3f physics_origin;
	point3f target_position;
	point3f target_velocity;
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
};

struct s_character_physics_state_header
{
	byte mode;
	byte unknown01[7];
	long support_object_index;
	long carrier_object_index;
};

// Uses the ragdoll's support direction on static ground and world up otherwise.
// @retail 0x1e67a0
void character_physics_set_ragdoll_input(s_character_physics_component *component, s_character_physics_motion_input *datum, byte can_expand_shape, byte keeps_small_shape)
{
	byte has_position = component->has_position;
	/* The parameter itself takes the chosen address, to match the original's code. */
	component = (s_character_physics_component *)&component->position;
	if (!has_position)
		component = (s_character_physics_component *)g_real_math_up3d;
	datum->support_direction = *(point3f *)component;
	datum->can_expand_shape = can_expand_shape;
	datum->keeps_small_shape = keeps_small_shape;
	datum->enabled = 1;
}

// Tracks the position and velocity requested by the animation.
// @retail 0x1e67f0
void character_physics_set_tracking_input(s_character_physics_motion_input *datum, s_character_physics_component *component, c_animation_in_graph animation_id, point3f *physics_origin, point3f *target_position, point3f *target_velocity)
{
	datum->animation_id = animation_id;
	datum->physics_origin = *physics_origin;
	datum->target_position = *target_position;
	datum->target_velocity = *target_velocity;
	datum->enabled = 1;
}

// Records the target motion and distance for a lunge.
// @retail 0x1e6850
void character_physics_set_lunge_target(s_character_physics_motion_input *datum, byte has_lunge_target, point3f *target_position, point3f *target_velocity, real lunge_distance)
{
	datum->has_lunge_target = has_lunge_target;
	datum->lunge_target = *target_position;
	datum->lunge_target_velocity = *target_velocity;
	datum->lunge_distance = lunge_distance;
	datum->enabled = 1;
}

// The caller marks the contact request valid after filling in the mode-specific data.
// @retail 0x1e68a0
void character_physics_initialize_contact_input(s_character_physics_contact_input *datum, s_character_physics_state_header *source, long settings_address, long component_index, long platform_index, bool b0, bool is_airborne, bool b2, bool b3, bool b4, point3f *body_position, point3f *facing_point, point3f *control_point)
{
	datum->support_object_index = source->support_object_index;
	datum->carrier_object_index = source->carrier_object_index;
	datum->platform_object_index = platform_index;
	long source_mode = source->mode;
	datum->movement_settings = settings_address;
	datum->havok_component_index = component_index;
	datum->physics_mode = source_mode;
	datum->flags = 0;
	datum->is_valid = 0;
	if (b0) datum->flags |= 1; else datum->flags &= ~1;
	if (is_airborne) datum->flags |= 2; else datum->flags &= ~2;
	if (b2) datum->flags |= 4; else datum->flags &= ~4;
	if (b3) datum->flags |= 8; else datum->flags &= ~8;
	if (b4) datum->flags |= 16; else datum->flags &= ~16;
	datum->body_position = *body_position;
	datum->facing_point = *facing_point;
	datum->control_point = *control_point;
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
 real input_fraction = 1.0f - (magnitude3d(&state->control) < 1.0f ? magnitude3d(&state->control) : 1.0f);
 real factor = 1.0f;
 if (definition->flying_physics.crouch_velocity_modifier > 0.0f)
 {
  if (crouch == 1.0f) factor = definition->flying_physics.crouch_velocity_modifier;
  else if (crouch > 0.0f) factor = (definition->flying_physics.crouch_velocity_modifier - 1.0f) * crouch + 1.0f;
 }
 factor *= state->boost;
 vector3f limits;
 limits.i = (definition->flying_physics.max_velocity * state->scale) * factor;
 limits.j = (definition->flying_physics.max_sidestep_velocity * state->scale) * factor;
 limits.k = (definition->flying_physics.max_sidestep_velocity * state->scale) * factor;
 state->speed = ((1.0f - input_fraction) * definition->flying_physics.acceleration +
  definition->flying_physics.deceleration * input_fraction) * state->scale * factor;
 /* The separate factors and the read back from speed match the original's code. */
 state->direct_acceleration = state->speed;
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
 if (g_character_flight_jitter_enabled)
 {
  /* The tick and component index select a signed offset of 0, 10 or 20 percent of each axis limit. */
  long bits = g_game_time_globals->game_time * state->component_index;
  vector3f offset;
  offset.i = (bits & 1) ? 1.0f : 0.0f;
  offset.j = (bits & 2) ? 1.0f : 0.0f;
  offset.k = (bits & 4) ? 1.0f : 0.0f;
  real sign_x = (bits & 8) ? 1.0f : -1.0f;
  offset.i = sign_x * offset.i;
  real sign_y = (bits & 16) ? 1.0f : -1.0f;
  offset.j = sign_y * offset.j;
  real sign_z = (bits & 32) ? 1.0f : -1.0f;
  offset.k = sign_z * offset.k;
  real scale_x = (bits & 64) ? 1.0f : 0.5f;
  offset.i = scale_x * offset.i;
  real scale_y = (bits & 128) ? 1.0f : 0.5f;
  offset.j = scale_y * offset.j;
  real scale_z = (bits & 256) ? 1.0f : 0.5f;
  offset.k = scale_z * offset.k;
  offset.i *= 0.2f;
  offset.j *= 0.2f;
  offset.k *= 0.2f;
  offset.i *= limits.i;
  offset.j *= limits.j;
  offset.k *= limits.k;
  vector3f_add(&state->velocity, &offset, &state->velocity);
 }
}

// Landing suppresses animation motion. When c and turning are set, a turn near the facing goal can snap to it
// and set flag bit 5. The copies with memcpy match the original's code.
// @retail 0x1e5bb0
void character_physics_initialize_movement_input(s_biped_movement_input *state, void *physics, void *animation_state, real speed_scale,
 long component_index, long object_index, void const *definition, long value, bool is_physics_active, bool turning,
 bool c, bool landing, bool d, bool is_airborne, bool is_slipping, bool is_stunned, real gravity, real boost,
 vector3f const *control, point3f const *position, vector3f const *forward, vector3f const *up,
 vector3f const *facing_goal, vector3f const *facing, vector3f const *ground_velocity, long requested_shape)
{
 s_animation_state *animation = (s_animation_state *)animation_state;
 s_havok_component *component = (s_havok_component *)(g_havok_components->data + (component_index & 0xffff) * 0xa0);
 state->mode = *(byte *)physics;
 state->definition = (s_biped_movement const *)definition;
 state->component_index = component_index;
 state->support_object_index = *(long *)((byte *)physics + 8);
 state->carrier_object_index = *(long *)((byte *)physics + 0xc);
 state->value = value;
 state->flags = 0;
 state->animation = animation;
 state->scale = speed_scale;
 if (is_physics_active) state->flags |= 1; else state->flags &= ~1;
 bit_vector_set(&state->flags, 1, d);
 bit_vector_set(&state->flags, 2, is_airborne);
 bit_vector_set(&state->flags, 3, is_slipping);
 bit_vector_set(&state->flags, 4, is_stunned);
 if (!((bool)((component->flags >> 1) & 1))) state->flags |= 64;
 else state->flags &= ~64;
 state->gravity = gravity;
 state->boost = boost;
 memcpy(&state->control, control, sizeof(vector3f));
 memcpy(&state->position, position, sizeof(point3f));
 memcpy(&state->forward, forward, sizeof(vector3f));
 memcpy(&state->up, up, sizeof(vector3f));
 memcpy(&state->facing, facing, sizeof(vector3f));
 memcpy(&state->facing_goal, facing_goal, sizeof(vector3f));
 memcpy(&state->ground_velocity, ground_velocity, sizeof(vector3f));
 state->requested_shape = (c_z_shape_view *)requested_shape;
 memcpy(&state->velocity, g_real_math_zero_vector3d, sizeof(vector3f));
 state->speed = 4.8f;
 state->direct_acceleration = 0.0f;
 state->enabled = false;
 if (animation->graph_tag_index != NONE && *(long *)animation != NONE &&
  *(short *)((byte *)animation + 6) != NONE && !landing)
 {
  vector3f movement;
  real angle;
  animation->movement_rate_get(object_index, &movement, &angle);
  vector3f_scale(&movement, state->scale, &state->velocity);
  if (!(fabs(angle) < 0.0001f))
  {
   vector3f rotated;
   memcpy(&rotated, &state->forward, sizeof(vector3f));
   real rotation = angle * g_game_time_globals->seconds_per_tick;
   real sine = (real)sin(rotation);
   real cosine = (real)cos(rotation);
   rotate_direction(&rotated, &state->up, sine, cosine);
   if (c && turning)
   {
    real alignment = dot3f(facing_goal, &state->forward);
    /* Snap on crossing the goal, or on turning away when already nearly aligned. */
    if (alignment > 0.5f)
    {
     vector3f old_cross, new_cross;
     cross3f(facing_goal, &state->forward, &old_cross);
     cross3f(facing_goal, &rotated, &new_cross);
     bool moved_away = false;
     if (alignment > 0.99f && alignment > dot3f(facing_goal, &rotated))
      moved_away = true;
     if (dot3f(&state->up, &old_cross) * dot3f(&state->up, &new_cross) <= 0.0f || moved_away)
     {
      memcpy(&rotated, facing_goal, sizeof(vector3f));
      state->flags |= 32;
     }
    }
   }
   memcpy(&state->forward, &rotated, sizeof(vector3f));
  }
 }
}

struct s_shape_state;
struct s_shape_carrier_contact;

/* Turns the forward and up vectors of a character for its mode, and writes them in spite of the const. The
   modes 4 to 6 leave them alone. The order of the parameters matches the calls in the original. */
// @retail 0x1e5af0
void character_physics_update_orientation(void *physics, vector3f const *forward, vector3f const *up, s_biped_movement_input *movement_input)
{
 switch (*(byte *)physics)
 {
 case 1: character_physics_orient_walker((s_shape_state *)((byte *)physics + 0x10), (vector3f *)up, (vector3f *)forward, (s_shape_carrier_contact *)movement_input); break;
 case 2: character_physics_orient_flyer((vector3f *)forward, (vector3f *)up, (byte *)movement_input, (long *)((byte *)physics + 0x10)); break;
 case 3: biped_ragdoll_align_to_ground((vector3f *)forward, (vector3f *)up, (s_direction_rotation_input *)movement_input); break;
 case 4: break;
 case 5: break;
 case 6: break;
 default: __assume(0);
 }
}
