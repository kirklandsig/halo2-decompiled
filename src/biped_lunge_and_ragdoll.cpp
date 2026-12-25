// @flags /O2 /Ob1 /arch:SSE /Gr
/* Two physics modes of a biped: the lunge towards a melee target (mode 6), and the fallen body (mode 3) with
   its support on the ground, its ride on moving platforms and the rules for its ragdoll. The file also holds
   the kill volumes of a map. */

#include "havok_components.h"
#include "character_physics_records.h"
#include "object_tag_definitions.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "game_state_memory.h"
#include "kill_volumes.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector2f_normalize.h"
#include <math.h>
#include <string.h>

#include "render_light_setup.h"
#include "fullscreen_passes.h"
#include "moving_platform_velocity.h"
#include "trigger_volumes.h"
#include "object_transforms.h"
#include "game_havok_world.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"
#include "havok_component_main_body.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "polygon_clip_and_projection.h"
#include "impacts.h"

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* The state of a lunge. Times are in ticks. counter runs from 0 towards duration. impulse is how far the
   target is expected to move during the lunge, and alignment is the target's speed along the biped's facing.
   limit is the greatest length of the lunge (0 for none), and limited tells that it cuts this lunge short.
   settled is set while the lunge brakes; settle_distance is then the speed that it has to lose, in units per
   tick. */
struct s_ease_state
{
	long ticks_left;
	long counter;
	long duration;
	bool fast;
	bool active;
	bool limited;
	byte pad0f;
	point3f start;
	vector3f impulse;
	real alignment;
	real distance;
	point3f target;
	vector3f direction;
	real limit;
	bool settled;
	byte pad4d[3];
	real settle_distance;
	real settle_minimum;
	vector3f initial_aim;
};

// Called when a biped enters the lunge mode.
// @retail 0x1eb640
void biped_lunge_reset(s_ease_state *state)
{
	state->distance = 0.0f;
	state->counter = 0;
	state->duration = 0;
	state->ticks_left = 0;
	state->fast = false;
	state->active = false;
	state->limited = false;
	state->impulse = *g_real_math_zero_vector3d;
	state->alignment = 0.0f;
	state->target = *g_real_math_origin3d;
	state->direction = *g_real_math_zero_vector3d;
	state->settled = false;
	state->settle_distance = 0.0f;
	state->settle_minimum = 0.0f;
	state->start = *g_real_math_origin3d;
	state->limit = 0.0f;
	state->initial_aim = *g_real_math_forward3d;
}

/* The lunge writes the flags and velocity of s_biped_physics_move. */
struct s_ease_output
{
	dword flags;
	byte unknown04[8];
	vector3f velocity;
};

/* In this view of s_biped_movement_input, direction is the support normal. */
struct s_direction_rotation_input
{
	byte field_0[0x14];
	dword flags;
	byte field_18[0xac - 0x18];
	vector3f direction;
	byte field_b8[0xf4 - 0xb8];
	vector3f forward;
	vector3f up;
};

/* Rotates the vector about a unit axis using the sine and cosine of the angle. */
PRIVATE __forceinline void rotate_direction(vector3f *vector, const vector3f *axis, real sine, real cosine)
{
	real dot = dot3f(vector, axis);
	real projected = dot * (1.0f - cosine);
	real cross_i = vector->j * axis->k - vector->k * axis->j;
	real cross_j = vector->k * axis->i - vector->i * axis->k;
	real cross_k = vector->i * axis->j - vector->j * axis->i;
	vector->i = vector->i * cosine + projected * axis->i - cross_i * sine;
	vector->j = vector->j * cosine + projected * axis->j - cross_j * sine;
	vector->k = vector->k * cosine + projected * axis->k - cross_k * sine;
}

// Rotates both axes to align up with the support normal. Nearly aligned or exactly opposite vectors
// leave the outputs unchanged. When rotation is unlocked (bit 6), the input axes are copied directly.
// @retail 0x1ecf50
void biped_ragdoll_align_to_ground(vector3f *forward, vector3f *up, s_direction_rotation_input *input)
{
	if (!(input->flags & 0x40))
	{
		real dot = dot3f(&input->up, &input->direction);
		dot = PIN(dot, -1.0f, 1.0f);
		if (!(fabs(dot - 1.0f) < 0.0001f))
		{
			real cosine = PIN(dot, -1.0f, 1.0f);
			real angle = (real)acos(cosine);
			if (angle != 0.0f)
			{
				vector3f axis;
				cross3f(&input->up, &input->direction, &axis);
				if (vector3f_normalize_get_length(&axis) != 0.0f)
				{
					*up = input->up;
					*forward = input->forward;
					rotate_direction(up, &axis, (real)sin(angle), (real)cos(angle));
					rotate_direction(forward, &axis, (real)sin(angle), (real)cos(angle));
					vector3f_normalize_get_length(up);
					vector3f_normalize_get_length(forward);
				}
			}
		}
	}
	else
	{
		*forward = input->forward;
		*up = input->up;
	}
}

/* In this view of s_biped_movement_input, velocity belongs to the target and reference_velocity
   is the biped's velocity at the start of the lunge step. */
struct s_ease_input
{
	byte field_0[0xc];
	long object_index;
	byte field_10[0xbc - 0x10];
	bool update;
	byte field_bd[3];
	point3f target;
	vector3f velocity;
	real target_distance;
	byte field_dc[0xe8 - 0xdc];
	point3f position;
	byte field_f4[0x118 - 0xf4];
	vector3f direction;
	vector3f reference_velocity;
};

void biped_lunge_step(s_ease_state *s, bool update, vector3f *a, point3f *b,
	s_ease_output *out, real target_distance, vector3f *d, vector3f *q, point3f *pos);

// Steps the lunge relative to the moving platform at object_index, if there is one, and adds the platform's
// velocity to the result. The target's own speed counts for at most 2.5 units per second.
// @retail 0x1eb6f0
inline void biped_lunge_update_velocity(s_ease_input *input, s_ease_state *state, s_ease_output *output)
{
	/* Written this way to match the original's code. */
	s_ease_state *const *state_reference = &state;
	vector3f velocity = input->velocity;
	vector3f reference = input->reference_velocity;
	vector3f object_velocity;
	bool relative = platform_get_velocity(input->object_index, &object_velocity);
	if (relative == true)
	{
		reference.i -= object_velocity.i;
		reference.j -= object_velocity.j;
		reference.k -= object_velocity.k;
		velocity.i -= object_velocity.i;
		velocity.j -= object_velocity.j;
		velocity.k -= object_velocity.k;
	}
	real squared = velocity.k * velocity.k + velocity.j * velocity.j + velocity.i * velocity.i;
	if (squared > 6.25f)
	{
		double scale = 2.5f / sqrt(squared);
		velocity.i = (real)(velocity.i * scale);
		velocity.j = (real)(velocity.j * scale);
		velocity.k = (real)(velocity.k * scale);
	}
	biped_lunge_step(*state_reference, input->update, &velocity, &input->target,
		output, input->target_distance, &input->direction, &reference, &input->position);
	if (relative)
	{
		s_ease_output *result = output;
		result->velocity.i += object_velocity.i;
		result->velocity.j += object_velocity.j;
		result->velocity.k += object_velocity.k;
	}
}

static inline real distance_squared(point3f const *a, point3f const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	real dz = a->z - b->z;
	return dz * dz + dy * dy + dx * dx;
}

// Advances a lunge by one tick. When update is set, a and b give the target velocity and position
// used to lead the target. The biped faces d, moves at velocity q and starts the tick at pos.
// Output bit 2 marks the end of the lunge.
// @retail 0x1eb8a0
void biped_lunge_step(
	s_ease_state *s,
	bool update,
	vector3f *a,
	point3f *b,
	s_ease_output *out,
	real target_distance,
	vector3f *d,
	vector3f *q,
	point3f *pos)
{
	bool failed = false;

	if (update)
	{
		if (!s->active && target_distance > 0.001f)
		{
			/* Estimate the travel time to lead a receding target, then recompute it with the lead.
			   The planned step is 3/8 of the distance, capped at 8 units per second or 12 for a fast lunge.
			   The estimate allows six ticks for acceleration and braking. */
			real distance = s->limit != 0.0f ? MIN(target_distance, s->limit) : target_distance;
			real speed = s->fast ? 12.0f : 8.0f;
			real step = PIN(distance * 0.375f, 0.001f, g_game_time_globals->seconds_per_tick * speed);
			real up = 0.5f * (step * 4.0f);
			real third = step * (1.0f / 3.0f);
			real down = 0.5f * ((step - third) * 3.0f);
			real ticks = 6.0f;
			real rest = MAX(0.0f, distance - up - down);
			if (step > 0.001f)
			{
				real level = rest / step;

				ticks = level + 6.0f;
			}

			s->alignment = dot3f(a, d);
			vector3f delta;
			vector3d_from_points3d(pos, b, &delta);
			real lead = PIN(s->alignment * 1.5f, 0.0f, 2.5f) * 0.4f;
			real length = magnitude3d(&delta);
			if (length > 0.001f)
				vector3f_scale(&delta, target_distance / length, &delta);
			vector3f_scale(a, (g_game_time_globals->seconds_per_tick * ticks) * lead, &s->impulse);
			vector3f_add(&delta, &s->impulse, &delta);

			real length2 = magnitude3d(&delta);
			real distance2 = s->limit != 0.0f ? MIN(length2, s->limit) : length2;
			speed = s->fast ? 12.0f : 8.0f;
			step = PIN(distance2 * 0.375f, 0.001f, g_game_time_globals->seconds_per_tick * speed);
			up = 0.5f * (step * 4.0f);
			real down2 = 0.5f * ((step - step * (1.0f / 3.0f)) * 3.0f);
			real ticks2 = 6.0f;
			real rest2 = MAX(0.0f, distance2 - up - down2);
			if (step > 0.001f)
				ticks2 = rest2 / step + 6.0f;

			s->limited = s->limit != 0.0f && length2 > s->limit;
			s->start = *pos;
			s->distance = s->limited ? s->limit : length2;
			s->active = true;
			s->duration = (long)(ticks2 + (s->fast ? 7 : 1));
			if (length2 > 0.001f)
				point_offset_along_vector(pos, &delta, s->distance / length2, &s->target);
			else
				s->target = *pos;
			vector3d_from_points3d(pos, &s->target, &s->direction);
			if (vector3f_normalize_get_length(&s->direction) == 0.0f)
				s->direction = *d;
		}
		if (s->active)
		{
			if (!s->limited)
			{
				point_offset_along_vector(pos, &s->direction, target_distance, &s->target);
				point_offset_along_vector(&s->target, &s->direction, PIN(s->alignment, 0.0f, 2.5f) * 0.2f, &s->target);
			}
			vector3d_from_points3d(pos, &s->target, &s->direction);
			if (vector3f_normalize_get_length(&s->direction) == 0.0f)
				s->direction = *d;
		}
		/* The biped lunges straight ahead if the direction differs from its facing by over 30 degrees. */
		if (dot3f(&s->direction, d) < 0.8660254f)
			s->direction = *d;
	}

	out->velocity = *q;
	if (s->active)
	{
		real distance = s->distance;
		real speed = s->fast ? 12.0f : 8.0f;
		real step = PIN(distance * 0.375f, 0.001f, g_game_time_globals->seconds_per_tick * speed);
		real gain = step * (1.0f / 3.0f);
		real drop = step * (1.0f / 3.0f);
		real count = (real)s->counter;
		real along = dot3f(q, &s->direction) * g_game_time_globals->seconds_per_tick;
		real settle = 0.5f * ((step - drop) * 3.0f);
		vector3f base = s->counter == 0 ? *g_real_math_zero_vector3d : *q;
		real stop = 0.5f * ((along - drop) * 3.0f);
		stop = MAX(0.0f, stop);
		vector3f_scale(&base, g_game_time_globals->seconds_per_tick, &base);
		real remaining = (real)sqrt(distance_squared(&s->target, pos));

		if (step <= 0.001f)
		{
			s->settled = true;
			failed = true;
			s->ticks_left = 0;
		}
		/* Braking starts inside the stopping distance or in the last four planned ticks.
		   Until then, each of the first five ticks can add up to a third of the planned speed. */
		else if (!(s->settled || stop > remaining || (real)(s->duration - s->counter) <= 4.0f))
		{
			if (count < 5.0f)
			{
				vector3f_add_scaled(&base, &s->direction, MIN(gain, MAX(0.0f, step - MAX(0.0f, along))), &out->velocity);
				vector3f_scale(&out->velocity, (real)g_game_time_globals->ticks_per_second, &out->velocity);
				s->ticks_left = (long)(0.5f + ((remaining - (((3.0f - count) - 0.5f) * step * 0.5f + settle)) / step + (3.0f - count) + 3.0f));
			}
			else
			{
				out->velocity = base;
				vector3f_scale(&out->velocity, (real)g_game_time_globals->ticks_per_second, &out->velocity);
				s->ticks_left = (long)(((remaining - settle) / step + 3.0f) - 0.5f);
			}
		}
		else
		{
			real slow = PIN(s->alignment * 1.5, 0.75, 3.5) * g_game_time_globals->seconds_per_tick;
			vector3f heading = base;
			real base_speed = magnitude3d(&base);
			real heading_length = vector3f_normalize_get_length(&heading);
			if (!s->settled)
			{
				s->settled = true;
				s->settle_distance = MAX(slow, base_speed - slow);
				s->settle_minimum = MAX(0.001f, remaining);
			}
			/* Forward motion loses up to a quarter of settle_distance per tick. The stronger brake
			   below leaves the result in units per tick instead of converting it back to units per second. */
			if (dot3f(d, &heading) > base_speed * 0.087155744f && heading_length != 0.0f)
			{
				real quarter = s->settle_distance * 0.25f;
				if (base_speed > 0.001f)
				{
					vector3f_add_scaled(&base, &heading, 0.0f - MIN(quarter, base_speed), &out->velocity);
					vector3f_scale(&out->velocity, (real)g_game_time_globals->ticks_per_second, &out->velocity);
					s->ticks_left = (long)(remaining / settle - 0.5f);
				}
				else
				{
					failed = true;
					s->ticks_left = 0;
				}
			}
			else
			{
				real brake = (s->settle_distance + slow) * (1.0f / 3.0f);
				vector3f_add_scaled(&base, &heading, 0.0f - MIN(brake, base_speed), &out->velocity);
				if (base_speed - brake + 0.001f < slow)
				{
					failed = true;
					s->ticks_left = 0;
				}
			}
		}
	}

	s->counter++;
	if (!failed && s->ticks_left > 0 && s->counter < s->duration + 6)
		out->flags &= ~4;
	else
		out->flags |= 4;
}

/* These fields describe the lunge target in s_biped_movement_input. */
struct s_unknown_object
{
	byte unknown00[0xbc];
	bool has_lunge_target;
	byte unknownbd[0x1b];
	real target_distance;
};

/* In this view of s_biped_physics_move, mode selects the animation's movement direction. */
struct s_unknown_output
{
	long unknown00;
	long mode;
};

// Lets the animation step forward (4) while the lunge target is at least 0.1 units away.
// @retail 0x1ec3f0
void biped_lunge_set_step_direction(s_unknown_object *object, s_unknown_output *output)
{
	if (object->has_lunge_target && object->target_distance >= 0.1f)
		output->mode = 4;
}

/* Each set bit in bits disables the corresponding kill volume. */
s_kill_volume_globals *g_kill_volume_globals;

// Reserves the state in the game state memory. It is inactive until a map starts.
// @retail 0x1ec420
void kill_volumes_initialize(void)
{
	s_kill_volume_globals *globals = (s_kill_volume_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_kill_volume_globals));
	g_kill_volume_globals = globals;
	globals->enabled = false;
}

// @retail 0x1ec470
void kill_volumes_dispose(void)
{
	g_kill_volume_globals = 0;
}

// Every kill volume of a new map starts switched on.
// @retail 0x1ec480
void kill_volumes_begin_map(void)
{
	s_kill_volume_globals *globals = g_kill_volume_globals;
	memset(globals->bits, 0, sizeof(globals->bits));
	globals->enabled = true;
}

// @retail 0x1ec4b0
void kill_volumes_end_map(void)
{
	g_kill_volume_globals->enabled = false;
}

/* A scenario trigger volume stores its kill volume index in bit_index, or NONE if it has none. */
struct s_unknown_entry
{
	byte unknown00[0x40];
	short bit_index;
	byte unknown42[2];
};

// Switches on the kill volume that belongs to a trigger volume, for hs_evaluate_kill_volume_enable.
// @retail 0x1ec4c0
void kill_volume_clear_disable_flag(long index)
{
	if (index != NONE)
	{
		s_unknown_entry *entry = g_scenario->entries + index;
		if (entry->bit_index != NONE)
		{
			g_kill_volume_globals->bits[entry->bit_index >> 5] &= ~(1 << (entry->bit_index & 0x1f));
		}
	}
}

/* A fallen biped stores its ground normal and its transform relative to the supporting platform's
   node. time is the tick when the ragdoll started. */
struct s_biped_ragdoll_state
{
	point3f ground_normal;
	byte grounded_ticks;
	byte contact_ticks;
	byte slow_ticks;
	byte fast_ticks;
	byte settled_ticks;
	byte is_on_static_ground;
	byte has_surface_velocity;
	byte sphere_shape_index;
	long platform_object_index;
	long platform_node_index;
	byte platform_local_transform[0x50 - 0x1c];
	vector3f previous_platform_velocity;
	long time;
	long hit_time;
	long hit_node_index;
	vector3f hit_direction;
};

// Called when a biped enters the mode of a fallen body. The ground normal starts as straight up.
// @retail 0x1ec570
void biped_ragdoll_reset(s_biped_ragdoll_state *state)
{
	state->ground_normal = *(point3f *)g_real_math_up3d;
	state->contact_ticks = 0;
	state->grounded_ticks = 0;
	state->slow_ticks = 0;
	state->fast_ticks = 0;
	state->settled_ticks = 0;
	state->is_on_static_ground = 0;
	state->sphere_shape_index = 0;
	state->platform_object_index = NONE;
	state->platform_node_index = NONE;
	state->previous_platform_velocity = *g_real_math_zero_vector3d;
	state->has_surface_velocity = 0;
	state->hit_time = NONE;
	state->hit_node_index = NONE;
	state->hit_direction = *g_real_math_zero_vector3d;
	state->time = NONE;
}

// Rises from 0 to 1 in the 1.25 seconds after the ragdoll started; biped_ragdoll_scale_joints widens the
// joint limits by what is left. Returns 1 if no ragdoll has started.
// @retail 0x1ec5f0
real biped_ragdoll_get_settle_fraction(void *data)
{
	s_biped_ragdoll_state *state = (s_biped_ragdoll_state *)data;
	real result = 1.0f;
	if (state->time != NONE)
	{
		real elapsed = (g_game_time_globals->game_time - state->time) * g_game_time_globals->seconds_per_tick * 0.8f;
		result = PIN(elapsed, 0.0f, 1.0f);
	}
	return result;
}

// The weight falls from 1 to 0 over 0.15 seconds. biped_ragdoll_get_node_offset multiplies it by
// -0.125 to place the nodes below the bodies as the ragdoll starts.
// @retail 0x1ec640
real biped_ragdoll_node_offset_weight(void *data)
{
	s_biped_ragdoll_state *state = (s_biped_ragdoll_state *)data;
	real result = 0.0f;
	if (state->time != NONE)
	{
		result = (g_game_time_globals->game_time - state->time) * g_game_time_globals->seconds_per_tick * 6.6666665f;
		result = PIN(1.0f - result, 0.0f, 1.0f);
	}
	return result;
}

/* This view of s_biped_ragdoll_state reads nonzero contact counters as booleans.
   The last hit supplies the tick, node and direction. */
struct s_movement_query_state
{
	byte field_0[0xc];
	bool grounded_ticks;
	byte field_d;
	bool slow_ticks;
	byte field_f;
	byte settled_ticks;
	bool is_on_static_ground;
	bool has_surface_velocity;
	byte field_13[0x60 - 0x13];
	long hit_time;
	long hit_node_index;
	vector3f hit_direction;
};

// Whether a fallen biped may become a ragdoll: it lies on static ground that has no velocity of its own, and
// it either rests on it and is slow or has been settled for more than 0.2 seconds.
// @retail 0x1ecef0
bool biped_ragdoll_can_start(void *ragdoll)
{
	s_movement_query_state *state = (s_movement_query_state *)ragdoll;
	return state->is_on_static_ground && !state->has_surface_velocity &&
		((state->grounded_ticks && state->slow_ticks) ||
		state->settled_ticks > real_to_long(g_game_time_globals->ticks_per_second * 0.2f));
}

// Gives the direction and the node (value) of a hit within the last 0.1 seconds; returns false if there was
// none.
// @retail 0x1ed430
bool biped_ragdoll_has_recent_hit(void *ragdoll, vector3f *direction, long *value)
{
	bool result = false;
	s_movement_query_state *state = (s_movement_query_state *)ragdoll;
	if (state->hit_time != NONE)
	{
		long current_time = g_game_time_globals->game_time;
		long limit = real_to_long(g_game_time_globals->ticks_per_second * 0.1f);
		if (current_time - state->hit_time <= limit)
		{
			*value = state->hit_node_index;
			*direction = state->hit_direction;
			result = true;
		}
	}
	return result;
}

/* Each scenario kill volume names a trigger volume by index. */
struct s_volume_list_view
{
 byte field_0[0x230];
 long count;
 short *volumes;
};

// Tests an object against one kill volume per tick, so a result of false says nothing about the others. The
// tick and the object's index choose the volume. Volumes that are switched off are skipped.
// @retail 0x1ec500
bool kill_volume_is_object_inside(long object_index)
{
 s_volume_list_view *scenario = (s_volume_list_view *)g_scenario;
 bool result = false;
 if (scenario->count > 0)
 {
  long index = (g_game_time_globals->game_time + (object_index & 0xffff)) % scenario->count;
  if (!(g_kill_volume_globals->bits[index >> 5] & (1 << (index & 31))))
  {
   /* Written this way to match the original's code. */
   short const *const volume_reference = &scenario->volumes[index];
   short const *const *reference = &volume_reference;
   word volume = **reference;
   if (volume != 0xffff)
    result = trigger_volume_contains_object(object_index, (short)volume);
  }
 }
 return result;
}


struct s_havok_component;
void havok_component_rigid_bodies_activate(s_havok_component *component);

// Releases a fallen biped from its platform. If its body left the physics world for the ride, it
// returns with the platform's velocity at the biped's position when that velocity is available.
// @retail 0x1ed340
void __stdcall biped_ragdoll_detach_platform(void *physics, long object_index)
{
 /* Written this way to match the original's code. */
 long const *input_reference = &object_index;
 struct s_release_object_view
 {
  byte unknown00[0xb4];
  long component_index;
  byte unknownb8[8];
  word flag0 : 1;
  word flag1 : 1;
  word flag2 : 1;
  word flag3 : 1;
  word flag4 : 1;
  word flag5 : 1;
  word physics_active : 1;
  word remaining : 9;
 };
 s_release_object_view *object = (s_release_object_view *)OBJECT_DATUM_AT(object_index);
 *(long *)((byte *)physics + 0x14) = NONE;
 *(long *)((byte *)physics + 0x18) = NONE;
 if (!TEST_FIELD_BIT(object->physics_active))
 {
  s_havok_component *component = (s_havok_component *)(g_havok_components->data + (object->component_index & 0xffff) * 0xa0);
  vector3f velocity;
  if (object_get_platform_velocity(*input_reference, &velocity, false))
  {
   object_store_velocities(object_index, &velocity, NULL, false);
   havok_object_set_velocity(object_index, &velocity, NULL, 1);
   if (velocity.k * velocity.k + velocity.j * velocity.j + velocity.i * velocity.i > 0.0001f)
   {
    object_set_physics_at_rest(object_index, false);
    object_wake_with_parents(object_index);
    object_request_late_update(object_index);
   }
  }
  object_physics_add_to_world(object_index);
  havok_component_rigid_bodies_activate(component);
 }
}


#include "object_default_placement.h"
#include "object_queries.h"
#include <float.h>
bool havok_component_any_rigid_body_active(s_havok_component *component);

/* Tick counters stop at 254. */
PRIVATE __forceinline long movement_counter_increment(byte value)
{
 long next = value + 1;
 if (next > 254) next = 254;
 return next;
}

/* Tests for an angle of less than 60 degrees from world up. */
PRIVATE inline bool direction_faces_up(vector3f const *direction)
{
 vector3f const *up = g_real_math_up3d;
 return dot3f(up, direction) > 0.5f;
}

// Tracks support for a fallen biped using s_character_physics_contact_input.
// While attached, the biped follows its stored pose relative to a platform node. It detaches if the
// platform disappears or the biped's up axis tilts at least 60 degrees from vertical.
// input is cast at each use: with a typed local the original compiler makes other code.
// @retail 0x1ed4a0
void biped_ragdoll_update_support(s_biped_ragdoll_state *state, dword *output, byte const *input)
{
 s_havok_component *component = (s_havok_component *)(g_havok_components->data +
  (((s_biped_physics_input const *)input)->havok_component_index & 0xffff) * 0xa0);
 bool has_surface_velocity = component->rigid_bodies.data->surface_velocity_mode != 0;
 long selected = NONE;
 state->is_on_static_ground = 0;
 if (state->platform_object_index != NONE && !object_try_get(state->platform_object_index, (dword)NONE))
  biped_ragdoll_detach_platform(state, ((s_havok_component *)(g_havok_components->data +
   (((s_biped_physics_input const *)input)->havok_component_index & 0xffff) * 0xa0))->object_index);
 if (state->platform_object_index != NONE)
 {
  component = (s_havok_component *)(g_havok_components->data +
   (((s_biped_physics_input const *)input)->havok_component_index & 0xffff) * 0xa0);
  long object_index = component->object_index;
  byte *object = (byte *)OBJECT_DATUM_AT(object_index);
  if (!(bool)((((s_object_common_datum *)object)->rigid_body_flags >> 6) & 1))
  {
   byte *other = (byte *)OBJECT_DATUM_AT(state->platform_object_index);
   transform4x3f matrix;
   matrix4x3_concatenate((transform4x3f *)(other + *(short *)(other + 0x116) + (short)state->platform_node_index * 0x34),
    (transform4x3f *)state->platform_local_transform, &matrix);
   state->grounded_ticks = direction_faces_up(&matrix.up) ? movement_counter_increment(state->grounded_ticks) : 0;
   if (state->grounded_ticks)
   {
    real projection = dot3f(&matrix.forward, &matrix.up);
    vector3f projected_up;
    vector3f_scale(&matrix.up, projection, &projected_up);
    vector3d_from_points3d((point3f *)&projected_up, (point3f *)&matrix.forward, &matrix.forward);
    if (vector3f_normalize_get_length(&matrix.up) == 0.0f) matrix.up = *g_real_math_up3d;
    if (vector3f_normalize_get_length(&matrix.forward) != 0.0f)
    {
     object_set_position_and_axes(object_index, &matrix.position, &matrix.forward, &matrix.up, NULL, false);
     state->ground_normal = *(point3f *)&matrix.up;
    }
    else
     biped_ragdoll_detach_platform(state, object_index);
   }
   else
    biped_ragdoll_detach_platform(state, object_index);
  }
  else
   biped_ragdoll_detach_platform(state, object_index);
 }
 if (state->platform_object_index == NONE)
 {
  dword flags = ((s_biped_physics_input const *)input)->flags;
  if (!(flags & 0x40))
  {
   component = (s_havok_component *)(g_havok_components->data +
    (((s_biped_physics_input const *)input)->havok_component_index & 0xffff) * 0xa0);
   long count = component->contacts.size;
   /* Choose the most upright contact normal less than 45 degrees from vertical. */
   real best = -FLT_MAX;
   for (long i = 0; i < count; i++)
   {
    if (component->contacts.data[i].normal.k > 0.70710677f &&
     component->contacts.data[i].normal.k > best)
    {
     selected = i;
     best = component->contacts.data[i].normal.k;
    }
   }
   bool found;
   s_havok_component_contact *contact;
   if (selected != NONE)
   {
    contact = &component->contacts.data[selected];
    if (flags & 2) state->ground_normal = *(point3f *)&contact->normal;
    else
    {
     state->ground_normal.x += contact->normal.i;
     state->ground_normal.y += contact->normal.j;
     state->ground_normal.z += contact->normal.k;
    }
    vector3f_normalize_or_default((vector3f *)&state->ground_normal, g_real_math_up3d);
    found = true;
    state->is_on_static_ground = contact->component_b == NONE;
   }
   else { state->ground_normal = *(point3f *)g_real_math_up3d; found = false; }
   if (havok_component_any_rigid_body_active(component) && !found) goto clear_counters;
   if (((s_biped_physics_input const *)input)->flags & 1)
   {
    state->grounded_ticks = movement_counter_increment(state->grounded_ticks);
    goto increment_duration;
   }
   state->grounded_ticks = direction_faces_up((vector3f *)&state->ground_normal) ? movement_counter_increment(state->grounded_ticks) : 0;
   /* After 0.15 seconds of accumulated contact, a grounded biped can attach to the platform
      if the selected contact is on its main body. The counter does not track which object it touched. */
   if (!state->grounded_ticks || state->contact_ticks < real_to_long(g_game_time_globals->ticks_per_second * 0.15f)) goto increment_duration;
   long other_index = ((s_biped_physics_input const *)input)->platform_object_index;
   if (other_index == NONE || selected == NONE) goto increment_duration;
   component = (s_havok_component *)(g_havok_components->data +
    (((s_biped_physics_input const *)input)->havok_component_index & 0xffff) * 0xa0);
   contact = &component->contacts.data[selected];
   if (contact->object_index_b != other_index) goto increment_duration;
   long object_index = component->object_index;
   byte *object = (byte *)OBJECT_DATUM_AT(object_index);
   if (((s_object_common_datum *)object)->parent_index != NONE) goto increment_duration;
   byte *other = (byte *)OBJECT_DATUM_AT(other_index);
   word definition_flags = *(word *)(g_tag_instances[*(long *)other & 0xffff].bytes + 2);
   if (!(bool)((definition_flags >> 6) & 1) || (bool)((definition_flags >> 11) & 1)) goto increment_duration;
   long other_component_index = *(long *)(other + 0xb4);
   if (other_component_index == NONE) goto increment_duration;
   s_havok_component *other_component = (s_havok_component *)(g_havok_components->data + (other_component_index & 0xffff) * 0xa0);
   long node_index = other_component->signed_main_body_node_index;
   if (node_index == NONE || havok_component_main_body_index((s_small_index *)other_component) != contact->signed_rigid_body_index_b) goto increment_duration;
   transform4x3f const *node_matrix = object_node_transform(other_index, (short)node_index);
   state->ground_normal = *(point3f *)&contact->normal;
   vector3f_normalize_or_default((vector3f *)&state->ground_normal, g_real_math_up3d);
   transform4x3f matrix;
   object_compute_world_transform(object_index, &matrix);
   matrix.up = *(vector3f *)&state->ground_normal;
   matrix.forward.i -= matrix.up.i;
   matrix.forward.j -= matrix.up.j;
   matrix.forward.k -= matrix.up.k;
   if (vector3f_normalize_get_length(&matrix.forward) != 0.0f)
   {
    matrix.left.i = matrix.forward.k * matrix.up.j - matrix.up.k * matrix.forward.j;
    matrix.left.j = matrix.up.k * matrix.forward.i - matrix.forward.k * matrix.up.i;
    matrix.left.k = matrix.forward.j * matrix.up.i - matrix.up.j * matrix.forward.i;
    transform4x3f inverse;
    matrix4x3_invert(node_matrix, &inverse);
    matrix4x3_concatenate(&inverse, &matrix, (transform4x3f *)state->platform_local_transform);
    state->platform_object_index = ((s_biped_physics_input const *)input)->platform_object_index;
    state->platform_node_index = node_index;
    /* The platform node now moves the biped in place of its physics body. */
    object_physics_remove_from_world(object_index);
   }
increment_duration:
   state->contact_ticks = movement_counter_increment(state->contact_ticks);
   goto counters_done;
  }
clear_counters:
  state->grounded_ticks = 0;
  state->contact_ticks = 0;
 }
counters_done:
 state->has_surface_velocity = has_surface_velocity;
 /* Bit 0 of output[1] marks an ungrounded biped with at most 0.2 seconds of settled time. */
 if (!state->grounded_ticks && state->settled_ticks <= real_to_long(g_game_time_globals->ticks_per_second * 0.2f)) output[1] |= 1;
 else output[1] &= ~1;
}

#include "havok_object_base.h"
#include "physics_globals.h"
#include "havok_components.h"
#include "vector_magnitudes.h"
#include <xmmintrin.h>

class c_havok_sphere_shape : public c_havok_object_base
{
public:
 c_havok_sphere_shape(real radius);
 long field_8;
 real radius;
};

/* Tests the remaining collision spheres after the current one, up to index 2, at their own offsets
   with a reduced test radius bounded below by the contact margin. Returns the last clear index or NONE.
   Kept separate from biped_ragdoll_update_motion to match the original's code. */
static __forceinline long biped_ragdoll_find_clear_sphere(byte const *input, s_biped_ragdoll_state *state)
{
 s_biped_movement_input const *movement = (s_biped_movement_input const *)input;
  real extra = g_havok_contact_margin + 0.001f;
  long selected = NONE;
  hkTransform transform;
  transform.m_rotation.m_col0.m_quad = _mm_setzero_ps();
  transform.m_rotation.m_col1.m_quad = _mm_setzero_ps();
  transform.m_rotation.m_col2.m_quad = _mm_setzero_ps();
  for (long index = state->sphere_shape_index + 1; index < 3; index++)
  {
   byte *shape = (byte *)movement->definition->dead_sphere_shapes.address + index * 0x80;
   real radius = MAX(g_havok_contact_margin, *(real *)(shape + 0x2c) - extra);
   c_havok_sphere_shape sphere(radius);
   transform.m_translation.set(movement->position.x, movement->position.y, movement->position.z);
   transform.m_translation.m_quad = _mm_add_ps(transform.m_translation.m_quad, *(__m128 *)(shape + 0x70));
   transform4x3f matrix;
   matrix.scale = 1.0f;
   matrix.forward.i = 1.0f;
   matrix.forward.j = transform.m_rotation.m_col0(1);
   matrix.forward.k = transform.m_rotation.m_col0(2);
   matrix.left.i = transform.m_rotation.m_col1(0);
   matrix.left.j = 1.0f;
   matrix.left.k = transform.m_rotation.m_col1(2);
   matrix.up.i = transform.m_rotation.m_col2(0);
   matrix.up.j = transform.m_rotation.m_col2(1);
   matrix.up.k = 1.0f;
   matrix.position.x = transform.m_translation(0);
   matrix.position.y = transform.m_translation(1);
   matrix.position.z = transform.m_translation(2);
   if (!havok_shape_has_contact(&matrix, &sphere, movement->component_index, movement->value)) selected = index;
  }
  return selected;
}

static inline bool movement_body_slot(short index, long *slot)
{
 if (index == NONE) return false;
 *slot = index;
 return true;
}

/* Samples the main body's velocity at a point. Returns false if there is no main body. */
static inline bool movement_point_sample(s_havok_component *component,
 point3f const *point, vector3f *velocity)
{
 long index;
 if (!movement_body_slot(havok_component_main_rigid_body_index_get(component), &index)) return false;
 havok_component_rigid_body_point_velocity_get(velocity, index, component, point);
 return true;
}

// Converts s_biped_movement_input into the fallen biped's velocity in s_biped_physics_move.
// Ground friction and animation steering act before the platform velocity change is added.
// The calculation sets aside 40 percent of the surface velocity and restores it at the end.
// input is cast at each use: with a typed local the original compiler makes other code.
// @retail 0x1ec690
inline void biped_ragdoll_update_motion(byte const *input, s_biped_ragdoll_state *state, byte *output)
{
 bool changed = false;
 s_havok_component *component = (s_havok_component *)(g_havok_components->data +
  (((s_biped_movement_input const *)input)->component_index & 0xffff) * 0xa0);
 bool has_surface_velocity = component->rigid_bodies.data->surface_velocity_mode != 0;
 ((s_ease_output *)output)->velocity = ((s_biped_movement_input const *)input)->ground_velocity;
 vector3f change;
 vector3f inherited;
 if (has_surface_velocity)
 {
  vector3f const *source_velocity = (vector3f const *)&component->rigid_bodies.data->conveyor_motion;
  inherited.i = source_velocity->i;
  inherited.j = source_velocity->j;
  inherited.k = source_velocity->k;
  inherited.i *= 0.4f;
  inherited.j *= 0.4f;
  inherited.k *= 0.4f;
  vector3d_from_points3d((point3f const *)&inherited, (point3f const *)&((s_ease_output *)output)->velocity, &((s_ease_output *)output)->velocity);
 }
 if (state->platform_object_index != NONE)
 {
  if (!object_try_get(state->platform_object_index, (dword)NONE))
   biped_ragdoll_detach_platform(state, ((s_havok_component *)(g_havok_components->data +
    (((s_biped_movement_input const *)input)->component_index & 0xffff) * 0xa0))->object_index);
 }
 else if (((s_biped_movement_input const *)input)->support_object_index != NONE)
 {
  s_object_common_datum *object = OBJECT_DATUM_AT(((s_biped_movement_input const *)input)->support_object_index);
  s_havok_component *other_component = havok_component_get(object->havok_component_index);
  vector3f current;
  if (movement_point_sample(other_component, (point3f *)&((s_biped_movement_input const *)input)->position, &current))
  {
   vector3d_from_points3d((point3f const *)&state->previous_platform_velocity, (point3f const *)&current, &change);
   changed = length_sq3f(&state->previous_platform_velocity) > 0.0f;
   state->previous_platform_velocity = current;
  }
 }
 else state->previous_platform_velocity = *g_real_math_zero_vector3d;
 /* Ground friction removes 2 units per second of horizontal speed each second unless both the
    original and adjusted upward speeds reach 0.01 units per second. */
 if (state->grounded_ticks && (0.01f > ((s_ease_output *)output)->velocity.k ||
  0.01f > ((s_biped_movement_input const *)input)->ground_velocity.k))
 {
  real a = ((s_ease_output *)output)->velocity.j;
  real b = ((s_ease_output *)output)->velocity.i;
  real magnitude = (real)sqrt(b * b + a * a);
  real decrement = component_time_step() * 2.0f;
  if (magnitude > decrement)
  {
   real scale = 1.0f - decrement / magnitude;
   ((s_ease_output *)output)->velocity.i *= scale;
   ((s_ease_output *)output)->velocity.j *= scale;
  }
  else { ((s_ease_output *)output)->velocity.i = 0.0f; ((s_ease_output *)output)->velocity.j = 0.0f; }
 }
 vector3f const *target = &((s_biped_movement_input const *)input)->velocity;
 if (target->i * target->i + target->j * target->j + target->k * target->k > 9.99999905e-9f)
 {
  /* This leaves bit 0 unchanged. Written this way to match the original's code. */
  if (((s_ease_output *)output)->flags & 1) ((s_ease_output *)output)->flags |= 1;
  else ((s_ease_output *)output)->flags &= ~1;
  point2f desired;
  desired.x = ((s_biped_movement_input const *)input)->forward.i * ((s_biped_movement_input const *)input)->velocity.i -
   ((s_biped_movement_input const *)input)->forward.j * ((s_biped_movement_input const *)input)->velocity.j;
  desired.y = ((s_biped_movement_input const *)input)->velocity.i * ((s_biped_movement_input const *)input)->forward.j +
   ((s_biped_movement_input const *)input)->forward.i * ((s_biped_movement_input const *)input)->velocity.j;
  vector2f delta;
  vector2d_from_points2d((point2f const *)&((s_biped_movement_input const *)input)->ground_velocity, &desired, (point2f *)&delta);
  real length = magnitude2d(&delta);
  real acceleration = (((s_biped_movement_input const *)input)->low_flags & 4) ?
   ((s_biped_movement_input const *)input)->direct_acceleration : ((s_biped_movement_input const *)input)->speed;
  real maximum = component_time_step() * acceleration;
  if (length > maximum)
   planar_scale(&delta, maximum / length, &delta);
  ((s_ease_output *)output)->velocity.i += delta.i;
  ((s_ease_output *)output)->velocity.j += delta.j;
 }
 /* A biped at rest or moving below 1.5 units per second counts as slow. */
 if (!(((s_biped_movement_input const *)input)->low_flags & 2) && !(2.25f > length_sq3f(&((s_ease_output *)output)->velocity)))
 {
  state->slow_ticks = 0;
  state->fast_ticks = movement_counter_increment(state->fast_ticks);
 }
 else
 {
  state->slow_ticks = movement_counter_increment(state->slow_ticks);
  state->fast_ticks = 0;
 }
 /* Reset to the first sphere or switch to a later one if it has room. */
 if (((s_biped_movement_input const *)input)->keeps_small_shape) state->sphere_shape_index = 0;
 else if (((s_biped_movement_input const *)input)->can_expand_shape && state->sphere_shape_index < 2)
 {
  long selected = biped_ragdoll_find_clear_sphere(input, state);
  if (selected != NONE)
  {
   s_havok_component *current = (s_havok_component *)(g_havok_components->data +
    (((s_biped_movement_input const *)input)->component_index & 0xffff) * 0xa0);
   state->sphere_shape_index = (byte)selected;
   havok_object_rebuild_component(current->object_index, 0);
  }
 }
 long count = component->contacts.size;
 if (count)
 {
  long rigid_body_index = havok_component_main_rigid_body_index_get(component);
  bool valid = true;
  for (long i = 0; i < count; i++)
  {
   s_havok_component_contact *contact = &component->contacts.data[i];
   if (contact->component_b != NONE && contact->object_index_b != ((s_biped_movement_input const *)input)->support_object_index)
   {
    valid = false;
    break;
   }
  }
  /* Losing contact, touching another body besides the support or lacking a main body resets
     settled_ticks. Excess speed alone pauses the count. */
  if (valid && rigid_body_index != NONE)
  {
   if (PIN(((s_ease_output *)output)->velocity.i, -0.05f, 0.05f) == ((s_ease_output *)output)->velocity.i)
   {
    if (PIN(((s_ease_output *)output)->velocity.j, -0.05f, 0.05f) == ((s_ease_output *)output)->velocity.j)
    {
     real minimum = 0.0f - g_physics_globals->gravity - 0.05f;
     if (PIN(((s_ease_output *)output)->velocity.k, minimum, 0.05f) == ((s_ease_output *)output)->velocity.k)
      state->settled_ticks = movement_counter_increment(state->settled_ticks);
    }
   }
  }
  else state->settled_ticks = 0;
 }
 else state->settled_ticks = 0;
 if (changed)
  vector3f_add(&change, &((s_ease_output *)output)->velocity, &((s_ease_output *)output)->velocity);
 if (has_surface_velocity)
  vector3f_add(&((s_ease_output *)output)->velocity, &inherited, &((s_ease_output *)output)->velocity);
}
