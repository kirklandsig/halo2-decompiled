#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_123b30.h"
#include "kill_volumes.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector2f_normalize.h"
#include <math.h>
#include <string.h>

// @flags /O2 /Ob1 /arch:SSE /Gr

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* a timed follow/ease state: counts ticks (counter) towards a duration */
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
	vector3f field58;
};

// @retail 0x1eb640
void function_1eb640(s_ease_state *state)
{
	state->distance = 0.0f;
	state->counter = 0;
	state->duration = 0;
	state->ticks_left = 0;
	state->fast = false;
	state->active = false;
	state->limited = false;
	state->impulse = *g_4687a4;
	state->alignment = 0.0f;
	state->target = *g_468788;
	state->direction = *g_4687a4;
	state->settled = false;
	state->settle_distance = 0.0f;
	state->settle_minimum = 0.0f;
	state->start = *g_468788;
	state->limit = 0.0f;
	state->field58 = *g_4687a8;
}

struct s_ease_output
{
	dword flags;
	byte unknown04[8];
	vector3f position;
};

real function_30bf0(vector3f *v);
real magnitude3d(vector3f const *v);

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

// @retail 0x1ecf50
void function_1ecf50(vector3f *forward, vector3f *up, s_direction_rotation_input *input)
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
				if (function_30bf0(&axis) != 0.0f)
				{
					*up = input->up;
					*forward = input->forward;
					rotate_direction(up, &axis, (real)sin(angle), (real)cos(angle));
					rotate_direction(forward, &axis, (real)sin(angle), (real)cos(angle));
					function_30bf0(up);
					function_30bf0(forward);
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

struct s_ease_input
{
	byte field_0[0xc];
	long object_index;
	byte field_10[0xbc - 0x10];
	bool update;
	byte field_bd[3];
	point3f target;
	vector3f velocity;
	real time;
	byte field_dc[0xe8 - 0xdc];
	point3f position;
	byte field_f4[0x118 - 0xf4];
	vector3f direction;
	vector3f reference_velocity;
};

bool function_109fd0(long object_index, vector3f *velocity);
void function_1eb8a0(s_ease_state *s, bool update, vector3f *a, point3f *b,
	s_ease_output *out, real dt, vector3f *d, vector3f *q, point3f *pos);

// @retail 0x1eb6f0
inline void function_1eb6f0(s_ease_input *input, s_ease_state *state, s_ease_output *output)
{
	s_ease_state *const *state_reference = &state;
	vector3f velocity = input->velocity;
	vector3f reference = input->reference_velocity;
	vector3f object_velocity;
	bool relative = function_109fd0(input->object_index, &object_velocity);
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
	function_1eb8a0(*state_reference, input->update, &velocity, &input->target,
		output, input->time, &input->direction, &reference, &input->position);
	if (relative)
	{
		s_ease_output *result = output;
		result->position.i += object_velocity.i;
		result->position.j += object_velocity.j;
		result->position.k += object_velocity.k;
	}
}

/* the text 0xd6c80, 0x120220 and 0x1b3c60 expand from their own files */
static inline real distance_squared(point3f const *a, point3f const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	real dz = a->z - b->z;
	return dz * dz + dy * dy + dx * dx;
}

// @retail 0x1eb8a0
void function_1eb8a0(
	s_ease_state *s,
	bool update,
	vector3f *a,
	point3f *b,
	s_ease_output *out,
	real dt,
	vector3f *d,
	vector3f *q,
	point3f *pos)
{
	bool failed = false;

	if (update)
	{
		if (!s->active && dt > 0.001f)
		{
			real distance = s->limit != 0.0f ? MIN(dt, s->limit) : dt;
			real speed = s->fast ? 12.0f : 8.0f;
			real step = PIN(distance * 0.375f, 0.001f, g_510c54->rate * speed);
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
				vector3f_scale(&delta, dt / length, &delta);
			vector3f_scale(a, (g_510c54->rate * ticks) * lead, &s->impulse);
			vector3f_add(&delta, &s->impulse, &delta);

			real length2 = magnitude3d(&delta);
			real distance2 = s->limit != 0.0f ? MIN(length2, s->limit) : length2;
			speed = s->fast ? 12.0f : 8.0f;
			step = PIN(distance2 * 0.375f, 0.001f, g_510c54->rate * speed);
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
			if (function_30bf0(&s->direction) == 0.0f)
				s->direction = *d;
		}
		if (s->active)
		{
			if (!s->limited)
			{
				point_offset_along_vector(pos, &s->direction, dt, &s->target);
				point_offset_along_vector(&s->target, &s->direction, PIN(s->alignment, 0.0f, 2.5f) * 0.2f, &s->target);
			}
			vector3d_from_points3d(pos, &s->target, &s->direction);
			if (function_30bf0(&s->direction) == 0.0f)
				s->direction = *d;
		}
		if (dot3f(&s->direction, d) < 0.8660254f)
			s->direction = *d;
	}

	out->position = *q;
	if (s->active)
	{
		real distance = s->distance;
		real speed = s->fast ? 12.0f : 8.0f;
		real step = PIN(distance * 0.375f, 0.001f, g_510c54->rate * speed);
		real gain = step * (1.0f / 3.0f);
		real drop = step * (1.0f / 3.0f);
		real count = (real)s->counter;
		real along = dot3f(q, &s->direction) * g_510c54->rate;
		real settle = 0.5f * ((step - drop) * 3.0f);
		vector3f base = s->counter == 0 ? *g_4687a4 : *q;
		real stop = 0.5f * ((along - drop) * 3.0f);
		stop = MAX(0.0f, stop);
		vector3f_scale(&base, g_510c54->rate, &base);
		real remaining = (real)sqrt(distance_squared(&s->target, pos));

		if (step <= 0.001f)
		{
			s->settled = true;
			failed = true;
			s->ticks_left = 0;
		}
		else if (!(s->settled || stop > remaining || (real)(s->duration - s->counter) <= 4.0f))
		{
			if (count < 5.0f)
			{
				vector3f_add_scaled(&base, &s->direction, MIN(gain, MAX(0.0f, step - MAX(0.0f, along))), &out->position);
				vector3f_scale(&out->position, (real)g_510c54->field_2_3, &out->position);
				s->ticks_left = (long)(0.5f + ((remaining - (((3.0f - count) - 0.5f) * step * 0.5f + settle)) / step + (3.0f - count) + 3.0f));
			}
			else
			{
				out->position = base;
				vector3f_scale(&out->position, (real)g_510c54->field_2_3, &out->position);
				s->ticks_left = (long)(((remaining - settle) / step + 3.0f) - 0.5f);
			}
		}
		else
		{
			real slow = PIN(s->alignment * 1.5, 0.75, 3.5) * g_510c54->rate;
			vector3f heading = base;
			real base_speed = magnitude3d(&base);
			real heading_length = function_30bf0(&heading);
			if (!s->settled)
			{
				s->settled = true;
				s->settle_distance = MAX(slow, base_speed - slow);
				s->settle_minimum = MAX(0.001f, remaining);
			}
			if (dot3f(d, &heading) > base_speed * 0.087155744f && heading_length != 0.0f)
			{
				real quarter = s->settle_distance * 0.25f;
				if (base_speed > 0.001f)
				{
					vector3f_add_scaled(&base, &heading, 0.0f - MIN(quarter, base_speed), &out->position);
					vector3f_scale(&out->position, (real)g_510c54->field_2_3, &out->position);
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
				vector3f_add_scaled(&base, &heading, 0.0f - MIN(brake, base_speed), &out->position);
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

struct s_unknown_object
{
	byte unknown00[0xbc];
	bool flag_bc;
	byte unknownbd[0x1b];
	real value_d8;
};

struct s_unknown_output
{
	long unknown00;
	long mode;
};

// @retail 0x1ec3f0
void function_1ec3f0(s_unknown_object *object, s_unknown_output *output)
{
	if (object->flag_bc && object->value_d8 >= 0.1f)
		output->mode = 4;
}

s_kill_volume_globals *g_51e9c8;

// @retail 0x1ec420
void function_1ec420(void)
{
	s_kill_volume_globals *globals = (s_kill_volume_globals *)function_123d40("unknown", "unknown", sizeof(s_kill_volume_globals));
	g_51e9c8 = globals;
	globals->enabled = false;
}

// @retail 0x1ec470
void function_1ec470(void)
{
	g_51e9c8 = 0;
}

// @retail 0x1ec480
void function_1ec480(void)
{
	s_kill_volume_globals *globals = g_51e9c8;
	memset(globals->bits, 0, sizeof(globals->bits));
	globals->enabled = true;
}

// @retail 0x1ec4b0
void function_1ec4b0(void)
{
	g_51e9c8->enabled = false;
}

struct s_unknown_entry
{
	byte unknown00[0x40];
	short bit_index;
	byte unknown42[2];
};

// @retail 0x1ec4c0
void function_1ec4c0(long index)
{
	if (index != NONE)
	{
		s_unknown_entry *entry = g_4e0350->entries + index;
		if (entry->bit_index != NONE)
		{
			g_51e9c8->bits[entry->bit_index >> 5] &= ~(1 << (entry->bit_index & 0x1f));
		}
	}
}

struct s_state_c570
{
	point3f position;
	byte field_0c;
	byte field_0d;
	byte field_0e;
	byte field_0f;
	byte field_10;
	byte field_11;
	byte field_12;
	byte field_13;
	long field_14;
	long field_18;
	byte field_1c[0x50 - 0x1c];
	vector3f field_50;
	long time;
	long field_60;
	long field_64;
	vector3f field_68;
};

// @retail 0x1ec570
void function_1ec570(s_state_c570 *state)
{
	state->position = *(point3f *)g_4687b0;
	state->field_0d = 0;
	state->field_0c = 0;
	state->field_0e = 0;
	state->field_0f = 0;
	state->field_10 = 0;
	state->field_11 = 0;
	state->field_13 = 0;
	state->field_14 = NONE;
	state->field_18 = NONE;
	state->field_50 = *g_4687a4;
	state->field_12 = 0;
	state->field_60 = NONE;
	state->field_64 = NONE;
	state->field_68 = *g_4687a4;
	state->time = NONE;
}

// @retail 0x1ec5f0
real function_1ec5f0(void *data)
{
	s_state_c570 *state = (s_state_c570 *)data;
	real result = 1.0f;
	if (state->time != NONE)
	{
		real elapsed = (g_510c54->game_time - state->time) * g_510c54->rate * 0.8f;
		result = PIN(elapsed, 0.0f, 1.0f);
	}
	return result;
}

// @retail 0x1ec640
real function_1ec640(void *data)
{
	s_state_c570 *state = (s_state_c570 *)data;
	real result = 0.0f;
	if (state->time != NONE)
	{
		result = (g_510c54->game_time - state->time) * g_510c54->rate * 6.6666665f;
		result = PIN(1.0f - result, 0.0f, 1.0f);
	}
	return result;
}

struct s_movement_query_state
{
	byte field_0[0xc];
	bool flag_c;
	byte field_d;
	bool flag_e;
	byte field_f;
	byte ticks;
	bool active;
	bool disabled;
	byte field_13[0x60 - 0x13];
	long time;
	long value;
	vector3f direction;
};

__forceinline long movement_round_ticks(real value)
{
	long result;
	__asm
	{
		fld value
		fistp result
	}
	return result;
}

// @retail 0x1ecef0
bool function_1ecef0(void *ragdoll)
{
	s_movement_query_state *state = (s_movement_query_state *)ragdoll;
	return state->active && !state->disabled &&
		((state->flag_c && state->flag_e) ||
		state->ticks > movement_round_ticks(g_510c54->field_2_3 * 0.2f));
}

// @retail 0x1ed430
bool function_1ed430(void *ragdoll, vector3f *direction, long *value)
{
	bool result = false;
	s_movement_query_state *state = (s_movement_query_state *)ragdoll;
	if (state->time != NONE)
	{
		long current_time = g_510c54->game_time;
		long limit = movement_round_ticks(g_510c54->field_2_3 * 0.1f);
		if (current_time - state->time <= limit)
		{
			*value = state->value;
			*direction = state->direction;
			result = true;
		}
	}
	return result;
}

struct s_volume_list_view
{
 byte field_0[0x230];
 long count;
 short *volumes;
};
bool function_11c5b0(long object_index, long trigger_volume_index);

// @retail 0x1ec500
bool function_1ec500(long object_index)
{
 s_volume_list_view *scenario = (s_volume_list_view *)g_4e0350;
 bool result = false;
 if (scenario->count > 0)
 {
  long index = (g_510c54->game_time + (object_index & 0xffff)) % scenario->count;
  if (!(g_51e9c8->bits[index >> 5] & (1 << (index & 31))))
  {
   short const *const volume_reference = &scenario->volumes[index];
   short const *const *reference = &volume_reference;
   word volume = **reference;
   if (volume != 0xffff)
    result = function_11c5b0(object_index, (short)volume);
  }
 }
 return result;
}


struct s_havok_component;
void havok_component_rigid_bodies_activate(s_havok_component *component);
bool function_109e00(long object_index, vector3f *velocity, bool definition_flag_required);
void function_b7740(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity, bool skip_update);
void function_1c4b00(long object_index, void *linear, void *angular, bool force);
void __stdcall function_b9b90(long object_index, bool disable);
void function_b7360(long object_index);
void function_bba20(long object_index);
void __stdcall function_b8890(long object_index);

// @retail 0x1ed340
void __stdcall function_1ed340(void *physics, long object_index)
{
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
  word flag6 : 1;
  word remaining : 9;
 };
 s_release_object_view *object = *(s_release_object_view **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
 *(long *)((byte *)physics + 0x14) = NONE;
 *(long *)((byte *)physics + 0x18) = NONE;
 if (!TEST_FIELD_BIT(object->flag6))
 {
  s_havok_component *component = (s_havok_component *)(g_51e9b8->data + (*(long volatile *)((byte *)object + 0xb4) & 0xffff) * 0xa0);
  vector3f velocity;
  if (function_109e00(*input_reference, &velocity, false))
  {
   function_b7740(object_index, &velocity, NULL, false);
   function_1c4b00(object_index, &velocity, NULL, 1);
   if (velocity.k * velocity.k + velocity.j * velocity.j + velocity.i * velocity.i > 0.0001f)
   {
    function_b9b90(object_index, false);
    function_b7360(object_index);
    function_bba20(object_index);
   }
  }
  function_b8890(object_index);
  havok_component_rigid_bodies_activate(component);
 }
}


#include "object_default_placement.h"
#include "object_queries.h"
#include <float.h>
struct s_small_index;
short function_0b67a0(s_small_index const *data);
struct s_object;
s_object *function_badc0(long object_index, dword type_mask);
transform4x3f *function_ba160(long object_index, transform4x3f *matrix);
void function_141590(transform4x3f const *matrix, transform4x3f *inverse);
int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
real function_1201a0(vector3f *vector, vector3f const *fallback);
bool havok_component_any_rigid_body_active(s_havok_component *component);

struct s_movement_contact_1ed4a0
{
 byte field_0[0x14];
 long field_14;
 long field_18;
 byte field_1c[0x28 - 0x1c];
 vector3f direction;
 byte field_34[0x46 - 0x34];
 signed char node;
 byte field_47;
};

PRIVATE __forceinline long movement_counter_increment(byte value)
{
 long next = value + 1;
 if (next > 254) next = 254;
 return next;
}

/* whether a direction lies within 60 degrees of the world up vector */
PRIVATE inline bool direction_faces_up(vector3f const *direction)
{
 vector3f const *up = g_4687b0;
 return dot3f(up, direction) > 0.5f;
}

// @retail 0x1ed4a0
void function_1ed4a0(s_state_c570 *state, dword *output, byte const *input)
{
 byte *component = g_51e9b8->data + (*(long *)(input + 0x40) & 0xffff) * 0xa0;
 bool disabled = *(byte *)(*(byte **)(component + 0x70) + 0x44) != 0;
 long selected = NONE;
 state->field_11 = 0;
 if (state->field_14 != NONE && !function_badc0(state->field_14, (dword)NONE))
  function_1ed340(state, *(long *)(g_51e9b8->data + (*(long *)(input + 0x40) & 0xffff) * 0xa0 + 8));
 if (state->field_14 != NONE)
 {
  component = g_51e9b8->data + (*(long *)(input + 0x40) & 0xffff) * 0xa0;
  long object_index = *(long *)(component + 8);
  byte *object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
  if (!(bool)((*(word *)(object + 0xc0) >> 6) & 1))
  {
   byte *other = *(byte **)(g_4e0300->data + (state->field_14 & 0xffff) * 12 + 8);
   transform4x3f matrix;
   function_142a60((transform4x3f *)(other + *(short *)(other + 0x116) + (short)state->field_18 * 0x34),
    (transform4x3f *)state->field_1c, &matrix);
   state->field_0c = direction_faces_up(&matrix.up) ? movement_counter_increment(state->field_0c) : 0;
   if (state->field_0c)
   {
    real projection = dot3f(&matrix.forward, &matrix.up);
    vector3f projected_up;
    vector3f_scale(&matrix.up, projection, &projected_up);
    vector3d_from_points3d((point3f *)&projected_up, (point3f *)&matrix.forward, &matrix.forward);
    if (function_30bf0(&matrix.up) == 0.0f) matrix.up = *g_4687b0;
    if (function_30bf0(&matrix.forward) != 0.0f)
    {
     function_b75a0(object_index, &matrix.position, &matrix.forward, &matrix.up, NULL, false);
     state->position = *(point3f *)&matrix.up;
    }
    else
     function_1ed340(state, object_index);
   }
   else
    function_1ed340(state, object_index);
  }
  else
   function_1ed340(state, object_index);
 }
 if (state->field_14 == NONE)
 {
  dword flags = *(dword *)(input + 0x18);
  if (!(flags & 0x40))
  {
   component = g_51e9b8->data + (*(long *)(input + 0x40) & 0xffff) * 0xa0;
   long count = *(long *)(component + 0x8c);
   real best = -FLT_MAX;
   for (long i = 0; i < count; i++)
   {
    if ((*(s_movement_contact_1ed4a0 **)(component + 0x88))[i].direction.k > 0.70710677f &&
     (*(s_movement_contact_1ed4a0 **)(component + 0x88))[i].direction.k > best)
    {
     selected = i;
     best = (*(s_movement_contact_1ed4a0 **)(component + 0x88))[i].direction.k;
    }
   }
   bool found;
   s_movement_contact_1ed4a0 *contact;
   if (selected != NONE)
   {
    contact = &(*(s_movement_contact_1ed4a0 **)(component + 0x88))[selected];
    if (flags & 2) state->position = *(point3f *)&contact->direction;
    else
    {
     state->position.x += contact->direction.i;
     state->position.y += contact->direction.j;
     state->position.z += contact->direction.k;
    }
    function_1201a0((vector3f *)&state->position, g_4687b0);
    found = true;
    state->field_11 = contact->field_14 == NONE;
   }
   else { state->position = *(point3f *)g_4687b0; found = false; }
   if (havok_component_any_rigid_body_active((s_havok_component *)component) && !found) goto clear_counters;
   if (*(dword *)(input + 0x18) & 1)
   {
    state->field_0c = movement_counter_increment(state->field_0c);
    goto increment_duration;
   }
   state->field_0c = direction_faces_up((vector3f *)&state->position) ? movement_counter_increment(state->field_0c) : 0;
   if (!state->field_0c || state->field_0d < movement_round_ticks(g_510c54->field_2_3 * 0.15f)) goto increment_duration;
   long other_index = *(long *)(input + 0xc);
   if (other_index == NONE || selected == NONE) goto increment_duration;
   component = g_51e9b8->data + (*(long *)(input + 0x40) & 0xffff) * 0xa0;
   contact = &(*(s_movement_contact_1ed4a0 **)(component + 0x88))[selected];
   if (contact->field_18 != other_index) goto increment_duration;
   long object_index = *(long *)(component + 8);
   byte *object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
   if (*(long *)(object + 0x14) != NONE) goto increment_duration;
   byte *other = *(byte **)(g_4e0300->data + (other_index & 0xffff) * 12 + 8);
   word definition_flags = *(word *)(g_4e3b44[*(long *)other & 0xffff].bytes + 2);
   if (!(bool)((definition_flags >> 6) & 1) || (bool)((definition_flags >> 11) & 1)) goto increment_duration;
   long other_component_index = *(long *)(other + 0xb4);
   if (other_component_index == NONE) goto increment_duration;
   byte *other_component = g_51e9b8->data + (other_component_index & 0xffff) * 0xa0;
   long node_index = *(signed char *)(other_component + 0x19);
   if (node_index == NONE || function_0b67a0((s_small_index *)other_component) != contact->node) goto increment_duration;
   transform4x3f const *node_matrix = function_b8bd0(other_index, (short)node_index);
   state->position = *(point3f *)&contact->direction;
   function_1201a0((vector3f *)&state->position, g_4687b0);
   transform4x3f matrix;
   function_ba160(object_index, &matrix);
   matrix.up = *(vector3f *)&state->position;
   matrix.forward.i -= matrix.up.i;
   matrix.forward.j -= matrix.up.j;
   matrix.forward.k -= matrix.up.k;
   if (function_30bf0(&matrix.forward) != 0.0f)
   {
    matrix.left.i = matrix.forward.k * matrix.up.j - matrix.up.k * matrix.forward.j;
    matrix.left.j = matrix.up.k * matrix.forward.i - matrix.forward.k * matrix.up.i;
    matrix.left.k = matrix.forward.j * matrix.up.i - matrix.up.j * matrix.forward.i;
    transform4x3f inverse;
    function_141590(node_matrix, &inverse);
    function_142a60(&inverse, &matrix, (transform4x3f *)state->field_1c);
    state->field_14 = *(long *)(input + 0xc);
    state->field_18 = node_index;
    function_b8840(object_index);
   }
increment_duration:
   state->field_0d = movement_counter_increment(state->field_0d);
   goto counters_done;
  }
clear_counters:
  state->field_0c = 0;
  state->field_0d = 0;
 }
counters_done:
 state->field_12 = disabled;
 if (!state->field_0c && state->field_10 <= movement_round_ticks(g_510c54->field_2_3 * 0.2f)) output[1] |= 1;
 else output[1] &= ~1;
}


// 0x1ec690's probe loop sits in function_1ec690_clear_probe below, not in the body: its `__m128` locals, declared in
// the body, mark the function for the whole-program pass (see "Aligned locals block register arguments" in
// docs/DECOMPILING.md); the mark passes on through 0x1ed340 (this file, /Ob1) and 0x1c4b00 stops taking an argument in
// ebx, which is what lost matched 0x2901e0 and 0xfa100 (callers of 0x1c4b00's callers 0x119020 and 0xf8eb0) when the
// body was enabled. With the locals in the inline helper nothing is lost in the full check (body 601, 2049 of 2140 bytes;
// open 0x1e55d0, its caller, moves 319 -> 348 against the live body's convention). The helper is the marked function now,
// so what it calls itself cannot take an ebx argument: that is 0x1c5210, whose only register argument in retail is eax,
// and the sphere's constructor 0x2def90 (Havok, standard convention).
#include "unknown_1efac0.h"
#include "unknown_1eb550.h"
#include "unknown_1cec30.h"
#include "unknown_11cc90.h"
#include <xmmintrin.h>
extern real g_47f05c;
void havok_component_rigid_body_point_velocity_get(vector3f *velocity, long rigid_body_index, s_havok_component *component, point3f const *point);
void __stdcall function_1c3770(long object_index, dword flags);
bool function_1c5210(transform4x3f const *matrix, void *shape, long excluded_component, long filter);

class c_2def90 : public c_a
{
public:
 c_2def90(real radius);
 long field_8;
 real radius;
};

/* the last of the remaining probe spheres that is clear at the input's position (NONE when every one is blocked) */
static __forceinline long function_1ec690_clear_probe(byte const *input, s_state_c570 *state)
{
  real extra = g_47f05c + 0.001f;
  long selected = NONE;
  hkTransform transform;
  transform.m_rotation.m_col0.m_quad = _mm_setzero_ps();
  transform.m_rotation.m_col1.m_quad = _mm_setzero_ps();
  transform.m_rotation.m_col2.m_quad = _mm_setzero_ps();
  for (long index = state->field_13 + 1; index < 3; index++)
  {
   byte *shape = *(byte **)(*(byte **)(input + 8) + 0x24) + index * 0x80;
   real radius = MAX(g_47f05c, *(real *)(shape + 0x2c) - extra);
   c_2def90 sphere(radius);
   transform.m_translation.set(*(real *)(input + 0xe8), *(real *)(input + 0xec), *(real *)(input + 0xf0));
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
   if (!function_1c5210(&matrix, &sphere, *(long *)(input + 0x18), *(long *)(input + 0x24))) selected = index;
  }
  return selected;
}

static inline bool movement_body_slot(short index, long *slot)
{
 if (index == NONE) return false;
 *slot = index;
 return true;
}

static inline bool movement_point_sample(s_havok_component *component,
 point3f const *point, vector3f *velocity)
{
 long index;
 if (!movement_body_slot(havok_component_main_rigid_body_index_get(component), &index)) return false;
 havok_component_rigid_body_point_velocity_get(velocity, index, component, point);
 return true;
}

// @retail 0x1ec690
inline void function_1ec690(byte const *input, s_state_c570 *state, byte *output)
{
 bool changed = false;
 byte *component = g_51e9b8->data + (*(long *)(input + 0x18) & 0xffff) * 0xa0;
 bool disabled = *(byte *)(*(byte **)(component + 0x70) + 0x44) != 0;
 ((s_ease_output *)output)->position = *(vector3f *)(input + 0x124);
 vector3f change;
 vector3f inherited;
 if (disabled)
 {
  vector3f const *source_velocity = (vector3f const *)(*(byte **)(component + 0x70) + 0x30);
  inherited.i = source_velocity->i;
  inherited.j = source_velocity->j;
  inherited.k = source_velocity->k;
  inherited.i *= 0.4f;
  inherited.j *= 0.4f;
  inherited.k *= 0.4f;
  vector3d_from_points3d((point3f const *)&inherited, (point3f const *)&((s_ease_output *)output)->position, &((s_ease_output *)output)->position);
 }
 if (state->field_14 != NONE)
 {
  if (!function_badc0(state->field_14, (dword)NONE))
   function_1ed340(state, *(long *)(g_51e9b8->data + (*(long *)(input + 0x18) & 0xffff) * 0xa0 + 8));
 }
 else if (*(long *)(input + 0xc) != NONE)
 {
  byte *object = *(byte **)(g_4e0300->data + (*(long *)(input + 0xc) & 0xffff) * 12 + 8);
  s_havok_component *other_component = havok_component_get(*(long *)(object + 0xb4));
  vector3f current;
  if (movement_point_sample(other_component, (point3f *)(input + 0xe8), &current))
  {
   vector3d_from_points3d((point3f const *)&state->field_50, (point3f const *)&current, &change);
   changed = length_sq3f(&state->field_50) > 0.0f;
   state->field_50 = current;
  }
 }
 else state->field_50 = *g_4687a4;
 if (state->field_0c && (0.01f > ((s_ease_output *)output)->position.k || 0.01f > *(real *)(input + 0x12c)))
 {
  real a = ((s_ease_output *)output)->position.j;
  real b = ((s_ease_output *)output)->position.i;
  real magnitude = (real)sqrt(b * b + a * a);
  real decrement = component_time_step() * 2.0f;
  if (magnitude > decrement)
  {
   real scale = 1.0f - decrement / magnitude;
   ((s_ease_output *)output)->position.i *= scale;
   ((s_ease_output *)output)->position.j *= scale;
  }
  else { ((s_ease_output *)output)->position.i = 0.0f; ((s_ease_output *)output)->position.j = 0.0f; }
 }
 vector3f const *target = (vector3f *)(input + 0x138);
 if (target->i * target->i + target->j * target->j + target->k * target->k > 9.99999905e-9f)
 {
  if (((s_ease_output *)output)->flags & 1) ((s_ease_output *)output)->flags |= 1;
  else ((s_ease_output *)output)->flags &= ~1;
  point2f desired;
  desired.x = *(real *)(input + 0xf4) * *(real *)(input + 0x138) - *(real *)(input + 0xf8) * *(real *)(input + 0x13c);
  desired.y = *(real *)(input + 0x138) * *(real *)(input + 0xf8) + *(real *)(input + 0xf4) * *(real *)(input + 0x13c);
  vector2f delta;
  vector2d_from_points2d((point2f const *)(input + 0x124), &desired, (point2f *)&delta);
  real length = magnitude2d(&delta);
  real acceleration = (input[0x14] & 4) ? *(real *)(input + 0x148) : *(real *)(input + 0x144);
  real maximum = component_time_step() * acceleration;
  if (length > maximum)
   planar_scale(&delta, maximum / length, &delta);
  ((s_ease_output *)output)->position.i += delta.i;
  ((s_ease_output *)output)->position.j += delta.j;
 }
 if (!(input[0x14] & 2) && !(2.25f > length_sq3f(&((s_ease_output *)output)->position)))
 {
  state->field_0e = 0;
  state->field_0f = movement_counter_increment(state->field_0f);
 }
 else
 {
  state->field_0e = movement_counter_increment(state->field_0e);
  state->field_0f = 0;
 }
 if (input[0xb9]) state->field_13 = 0;
 else if (input[0xb8] && state->field_13 < 2)
 {
  long selected = function_1ec690_clear_probe(input, state);
  if (selected != NONE)
  {
   byte *current = g_51e9b8->data + (*(long *)(input + 0x18) & 0xffff) * 0xa0;
   state->field_13 = (byte)selected;
   function_1c3770(*(long *)(current + 8), 0);
  }
 }
 long count = *(long *)(component + 0x8c);
 if (count)
 {
  long rigid_body_index = havok_component_main_rigid_body_index_get((s_havok_component *)component);
  bool valid = true;
  for (long i = 0; i < count; i++)
  {
   s_movement_contact_1ed4a0 *contact = &(*(s_movement_contact_1ed4a0 **)(component + 0x88))[i];
   if (contact->field_14 != NONE && contact->field_18 != *(long *)(input + 0xc))
   {
    valid = false;
    break;
   }
  }
  if (valid && rigid_body_index != NONE)
  {
   if (PIN(((s_ease_output *)output)->position.i, -0.05f, 0.05f) == ((s_ease_output *)output)->position.i)
   {
    if (PIN(((s_ease_output *)output)->position.j, -0.05f, 0.05f) == ((s_ease_output *)output)->position.j)
    {
     real minimum = 0.0f - g_51e9c4->unknown0 - 0.05f;
     if (PIN(((s_ease_output *)output)->position.k, minimum, 0.05f) == ((s_ease_output *)output)->position.k)
      state->field_10 = movement_counter_increment(state->field_10);
    }
   }
  }
  else state->field_10 = 0;
 }
 else state->field_10 = 0;
 if (changed)
  vector3f_add(&change, &((s_ease_output *)output)->position, &((s_ease_output *)output)->position);
 if (disabled)
  vector3f_add(&((s_ease_output *)output)->position, &inherited, &((s_ease_output *)output)->position);
}

