// @flags /O2 /arch:SSE /Gr
/* The physics of a character by its mode: 1 walking, 2 flying, 3 ragdoll, 4 and 5 moved by its animation (5
   vertically), 6 lunging. The functions here change the mode, call the code of the current mode, and fill in
   the input of the contact test and of the next move. character_physics_move.cpp computes the move. */

#include "base_definitions.h"
#include "bit_vector.h"
#include "globals.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "axis_rotation.h"
#include "reciprocal_normalize.h"

struct s_shape_contact;
struct s_shape_side;
struct s_contact;
struct s_contact_result;
struct s_tracking_result;
struct s_tracking_source;
struct s_tracking_target;
struct s_unknown_object;
struct s_unknown_output;

struct s_biped_physics_output;
struct s_biped_physics_input;
struct s_biped_physics_result
{
	long object_index;
	dword flags;
	long contact_index;
	long other_index;
};
struct s_shape_state;
struct s_biped_ragdoll_state;
void character_physics_update_ground_contact(byte const *request, s_shape_state *history, byte *out);
void biped_ragdoll_update_support(s_biped_ragdoll_state *state, dword *output, byte const *input);
struct s_ease_state;
struct s_tracked_point;
void character_physics_reset_walker(s_shape_state *state);
void biped_ragdoll_reset(s_biped_ragdoll_state *state);
void biped_lunge_reset(s_ease_state *state);
void character_physics_begin_animation_tracking(s_tracked_point *tracked, point3f const *point, bool unknown);
void character_physics_end_animation_tracking(long object_index, s_tracked_point *tracked);
point3f *object_get_world_position(long object_index, point3f *result);
void __stdcall havok_object_rebuild_component(long object_index, dword flags);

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

	byte local_792ecd_2 = physics_state[0];

	if (old_mode != local_792ecd_2 &&
		(old_mode == 3 || local_792ecd_2 == 3 ||
		 old_mode == 4 || old_mode == 5 ||
		 local_792ecd_2 == 4 || local_792ecd_2 == 5))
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
	result->other_index = NONE;
	result->object_index = NONE;
	result->flags = 1;
	switch (*state)
	{
	case 1: character_physics_update_ground_contact((byte const *)input, (s_shape_state *)(state + 0x10), (byte *)result); break;
	case 2: break;
	case 3: biped_ragdoll_update_support((s_biped_ragdoll_state *)(state + 0x10), (dword *)result, (byte const *)input); break;
	case 4:
	case 5: *(vector3f *)(state + 0x10) = *(vector3f const *)((byte const *)input + 0x4c); break;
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

struct s_physics_movement_definition
{
	dword flags;
};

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

/* s_biped_physics_output, as the walking and flight input fill it */
struct s_physics_movement_output
{
	long field_0;
	bool enabled;
	byte field_5[3];
	s_physics_movement_definition *definition;
	byte field_c[8];
	dword flags;
	byte field_18[0x54 - 0x18];
	long index;
	transform4x3f matrix;
	vector3f vector;
	real rate;
	vector3f direction;
	bool has_external_force;
	byte field_a9[0xdc - 0xa9];
	vector3f control;
	byte field_e8[0xc];
	vector3f default_direction;
	byte field_100[0xc];
	vector3f active_direction;
	byte field_118[0x138 - 0x118];
	vector3f velocity;
	real speed;
	long airborne_acceleration;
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

// Fills in the input for walking. If bit 2 of the definition's flags is set and the character is not
// airborne, the control sets a velocity between the standing and the crouching speeds (crouch from 0 to 1);
// limited allows only walking forward at one speed. mode is stored as has_external_force.
// @retail 0x1e6120
void character_physics_set_walking_input(s_biped_physics_output *output, void *physics,
	bool airborne, bool limited, bool mode, real rate, real crouch)
{
	s_physics_movement_output *state = (s_physics_movement_output *)output;
	bool is_limited = limited;
	s_physics_movement_input *input = (s_physics_movement_input *)physics;
	state->index = input->index;
	state->matrix = input->matrix;
	state->vector = input->vector;
	state->rate = rate;
	state->has_external_force = mode;
	state->direction = state->default_direction;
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
		state->direction = state->active_direction;
	}
	else if (!(state->flags & 8) && !(state->flags & 4))
		state->speed = 3.4028234663852886e+38f;
}

void character_physics_select_step_direction(s_shape_side *side, const s_shape_contact *contact);
void character_physics_select_flight_direction(const s_contact *contact, s_contact_result *result);
void character_physics_choose_vertical_direction(s_tracking_result *result, const s_tracking_source *source, const s_tracking_target *target);
void biped_lunge_set_step_direction(s_unknown_object *object, s_unknown_output *output);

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
		case 2: character_physics_select_flight_direction((const s_contact *)contact, (s_contact_result *)output); break;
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
	point3f pointac;
	byte can_expand_shape;
	byte keeps_small_shape;
	byte unknownba[2];
	byte has_lunge_target;
	byte unknownbd[3];
	point3f lunge_target;
	point3f pointcc;
	real lunge_distance;
};

struct s_character_physics_update_input_datum_a
{
	long movement_settings;
	long support_object_index;
	long carrier_object_index;
	long platform_object_index;
	long physics_mode;
	byte is_valid;
	byte unknown15[3];
	unsigned long flags;
	point3f position;
	point3f facing;
	point3f control;
	long havok_component_index;
};

struct s_source_a
{
	byte mode;
	byte unknown01[7];
	long support_object_index;
	long carrier_object_index;
};

/* a request of a player: the game time in ticks, the type (a) and the result (b) */
struct s_time_entry
{
	long time;
	short a;
	short b;
};

// Fills in the input for a ragdoll: the vector kept in the physics state if it has one, otherwise the world's
// up. a tells whether the shape can expand, b whether it stays small.
// @retail 0x1e67a0
void character_physics_set_ragdoll_input(s_character_physics_component *component, s_character_physics_motion_input *datum, byte a, byte b)
{
	byte has_position = component->has_position;
	/* The parameter itself takes the chosen address, to match the original's code. */
	component = (s_character_physics_component *)&component->position;
	if (!has_position)
		component = (s_character_physics_component *)g_real_math_up3d;
	datum->pointac = *(point3f *)component;
	datum->can_expand_shape = a;
	datum->keeps_small_shape = b;
	datum->enabled = 1;
}

// Fills in the input for movement by animation: the position of the body (p1), and the position (p2) and the
// velocity (p3) that the animation has.
// @retail 0x1e67f0
void character_physics_set_tracking_input(s_character_physics_motion_input *datum, s_character_physics_component *component, c_animation_in_graph animation_id, point3f *p1, point3f *p2, point3f *p3)
{
	datum->animation_id = animation_id;
	datum->physics_origin = *p1;
	datum->target_position = *p2;
	datum->target_velocity = *p3;
	datum->enabled = 1;
}

// Fills in the input for a lunge: whether there is a target (a), its position (p1), its velocity (p2) and the
// distance (v).
// @retail 0x1e6850
void character_physics_set_lunge_target(s_character_physics_motion_input *datum, byte a, point3f *p1, point3f *p2, real v)
{
	datum->has_lunge_target = a;
	datum->lunge_target = *p1;
	datum->pointcc = *p2;
	datum->lunge_distance = v;
	datum->enabled = 1;
}

// Fills in the input of the contact test: position (p1), facing (p2), control (p3), and b0 to b4 as the
// bits 0 to 4 of the flags. b1 is set while the character is airborne. The caller sets is_valid once the
// part for the mode is filled in as well.
// @retail 0x1e68a0
void character_physics_initialize_contact_input(s_character_physics_update_input_datum_a *datum, s_source_a *source, long settings_address, long component_index, long platform_index, bool b0, bool b1, bool b2, bool b3, bool b4, point3f *p1, point3f *p2, point3f *p3)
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
	if (b1) datum->flags |= 2; else datum->flags &= ~2;
	if (b2) datum->flags |= 4; else datum->flags &= ~4;
	if (b3) datum->flags |= 8; else datum->flags &= ~8;
	if (b4) datum->flags |= 16; else datum->flags &= ~16;
	datum->position = *p1;
	datum->facing = *p2;
	datum->control = *p3;
}

// Replaces the oldest of a player's last four requests with one of now, by its type (a) and result (b).
// @retail 0x1e6980
void player_request_history_record(s_time_entry *entries, short a, byte b)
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
	entries[index].a = a;
	entries[index].b = b;
}

#include "animation_state.h"
#include "normalize3d.h"
#include <math.h>
#include <string.h>
#include <xmmintrin.h>

real magnitude3d(vector3f const *v);

bool g_character_physics_flight_animation_enabled = true;
bool g_character_flight_jitter_enabled;

// Fills in the input for flying: the wanted velocity and the acceleration, both scaled by crouching
// (blend), boost and the speed scale. Without control the deceleration takes the place of the acceleration.
// The movement of the animation replaces the velocity along its direction. rate is the bank angle. The
// speed that is stored and read back and the factors applied one by one match the original's code.
// @retail 0x1e6360
void character_physics_set_flight_input(s_biped_physics_output *output, real rate, long object_index, real blend)
{
 s_physics_movement_output *state = (s_physics_movement_output *)output;
 *(real *)((byte *)state + 0x28) = rate;
 state->enabled = true;
 byte *definition = (byte *)state->definition;
 real input_fraction = 1.0f - (magnitude3d(&state->control) < 1.0f ? magnitude3d(&state->control) : 1.0f);
 real factor = 1.0f;
 if (*(real *)(definition + 0x90) > 0.0f)
 {
  if (blend == 1.0f) factor = *(real *)(definition + 0x90);
  else if (blend > 0.0f) factor = (*(real *)(definition + 0x90) - 1.0f) * blend + 1.0f;
 }
 factor *= *(real *)((byte *)state + 0x134);
 vector3f limits;
 limits.i = (*(real *)(definition + 0x78) * *(real *)((byte *)state + 0x20)) * factor;
 limits.j = (*(real *)(definition + 0x7c) * *(real *)((byte *)state + 0x20)) * factor;
 limits.k = (*(real *)(definition + 0x7c) * *(real *)((byte *)state + 0x20)) * factor;
 state->speed = ((1.0f - input_fraction) * *(real *)(definition + 0x80) +
  *(real *)(definition + 0x84) * input_fraction) * *(real *)((byte *)state + 0x20) * factor;
 *(real *)&state->airborne_acceleration = state->speed;
 state->velocity.i = state->control.i * limits.i;
 state->velocity.j = state->control.j * limits.j;
 state->velocity.k = state->control.k * limits.k;
 if (g_character_physics_flight_animation_enabled)
 {
  vector3f movement;
  real angular;
  ((s_animation_state *)*(long *)((byte *)state + 0x1c))->movement_rate_get(object_index, &movement, &angular);
  real scale = *(real *)((byte *)state + 0x20);
  movement.i *= scale;
  movement.j *= scale;
  movement.k *= scale;
  vector3f direction = movement;
  real squared = length_sq3f(&direction);
  if (squared != 0.0f)
  {
   real inverse = inverse_sqrt_2b96(squared);
   scale_particle_vector_2b(inverse, &direction);
  }
  vector3f_add_scaled(&state->velocity, &direction, 0.0f - dot3f(&state->velocity, &direction), &state->velocity);
  vector3f_add(&state->velocity, &movement, &state->velocity);
 }
 if (g_character_flight_jitter_enabled)
 {
  /* adds a push of up to a fifth of the speed limits that changes each tick, with a pattern of its own for
     each character */
  long bits = g_game_time_globals->game_time * *(long *)((byte *)state + 0x18);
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

/* The input of a character's next move. Bits of flags: 2 the character is airborne, 4 a biped is stunned, 5
   the turn has reached the facing goal. */
struct s_biped_physics_output
{
 long mode;
 bool enabled;
 byte field_5[3];
 const void *definition;
 long physics8;
 long physicsc;
 dword flags;
 long component_index;
 s_animation_state *animation;
 real scale;
 long value;
 real height;
 byte field_2c[0xdc - 0x2c];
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
 real direct_acceleration;
 long material;
};

void rotate_direction(vector3f *vector, vector3f const *axis, real sine, real cosine);

// Fills in the input that all modes share and takes over the movement of the animation, except while landing.
// The turn of the animation moves the forward vector, but with c and turning set it stops at the facing goal
// (bit 5 of the flags). grounded is true while the character is airborne. The copies with memcpy match the
// original's code.
// @retail 0x1e5bb0
void character_physics_initialize_movement_input(s_biped_physics_output *state, void *physics, void *animation_state, real speed_scale,
 long component_index, long object_index, void const *definition, long value, bool b, bool turning,
 bool c, bool landing, bool d, bool grounded, bool e, bool f, real gravity, real boost,
 vector3f const *control, point3f const *position, vector3f const *forward, vector3f const *up,
 vector3f const *facing_goal, vector3f const *facing, vector3f const *ground_velocity, long material)
{
 s_animation_state *animation = (s_animation_state *)animation_state;
 byte *component = g_havok_components->data + (component_index & 0xffff) * 0xa0;
 state->mode = *(byte *)physics;
 state->definition = definition;
 state->component_index = component_index;
 state->physics8 = *(long *)((byte *)physics + 8);
 state->physicsc = *(long *)((byte *)physics + 0xc);
 state->value = value;
 state->flags = 0;
 state->animation = animation;
 state->scale = speed_scale;
 if (b) state->flags |= 1; else state->flags &= ~1;
 bit_vector_set(&state->flags, 1, d);
 bit_vector_set(&state->flags, 2, grounded);
 bit_vector_set(&state->flags, 3, e);
 bit_vector_set(&state->flags, 4, f);
 if (!((bool)((*(dword *)(component + 4) >> 1) & 1))) state->flags |= 64;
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
 state->material = material;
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
   real rotation = angle * g_game_time_globals->rate;
   real sine = (real)sin(rotation);
   real cosine = (real)cos(rotation);
   rotate_direction(&rotated, &state->up, sine, cosine);
   if (c && turning)
   {
    real alignment = dot3f(facing_goal, &state->forward);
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
struct s_direction_rotation_input;
void character_physics_orient_walker(s_shape_state const *ground, vector3f *up, vector3f *forward, s_shape_carrier_contact const *state);
void character_physics_orient_flyer(vector3f *forward, vector3f *up, byte const *state, long *ticks);
void biped_ragdoll_align_to_ground(vector3f *forward, vector3f *up, s_direction_rotation_input *input);

/* Turns the forward and up vectors of a character for its mode, and writes them in spite of the const. The
   modes 4 to 6 leave them alone. The order of the parameters matches the calls in the original. */
// @retail 0x1e5af0
void character_physics_update_orientation(void *physics, vector3f const *forward, vector3f const *up, s_biped_physics_output *output)
{
 switch (*(byte *)physics)
 {
 case 1: character_physics_orient_walker((s_shape_state *)((byte *)physics + 0x10), (vector3f *)up, (vector3f *)forward, (s_shape_carrier_contact *)output); break;
 case 2: character_physics_orient_flyer((vector3f *)forward, (vector3f *)up, (byte *)output, (long *)((byte *)physics + 0x10)); break;
 case 3: biped_ragdoll_align_to_ground((vector3f *)forward, (vector3f *)up, (s_direction_rotation_input *)output); break;
 case 4: break;
 case 5: break;
 case 6: break;
 default: __assume(0);
 }
}
