// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_1E67A0.CPP: character physics update input datum setters */

#include "unknown_11c920.h"
#include "bit_vector.h"
#include "globals.h"
#include "unknown_0259d0.h"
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
struct s_state_c570;
#if 0 // Disabled: retail shape type virtuals and capsule construction need complete shared interfaces.
// These declarations describe the missing interfaces without installing shortened vtables.
struct c_movement_shape { long type(); };
struct __declspec(align(16)) c_movement_capsule {
	c_movement_capsule(void const *first, void const *second, real radius);
	~c_movement_capsule();
	byte storage[0x30];
};
struct s_shape_carrier_contact;
struct s_motion_adjustment_result;
struct s_motion_adjustment;
struct s_ease_input;
struct s_ease_output;
struct s_ease_state;
struct s_tracking_state;
struct s_tracking_output;
struct s_tracked_point;
struct s_contact_dispatch_output;
struct s_biped_physics_move;
struct s_havok_component;
extern real g_47f05c;
void __stdcall function_1f0450(s_shape_state *state, byte *out, s_shape_carrier_contact const *input);
void __stdcall function_1fa810(long *ticks, s_motion_adjustment_result *out, s_motion_adjustment const *input);
void function_1ec690(byte const *input, s_state_c570 *state, byte *output);
void function_1eb6f0(s_ease_input *input, s_ease_state *state, s_ease_output *output);
void function_1fc4b0(s_tracked_point *state, s_tracking_output *output, s_tracking_state const *input);
void function_1e5b50(byte const *state, s_contact_dispatch_output *output, byte const *input);
void function_b7740(long object_index, vector3f const *linear, vector3f const *angular, bool skip);
void function_1c4b00(long object_index, void *linear, void *angular, bool force);
void __stdcall function_b9b90(long object_index, bool disable);
void function_b7360(long object_index);
void function_bba20(long object_index);
void __stdcall function_b87b0(long object_index);
void __stdcall function_b8600(long object_index, long mode);
void function_1c4a80(long object_index, bool first, bool second);
void function_b58c0(long object_index, dword mask);
void function_1d08e0(short index, s_havok_component *component, transform4x3f *matrix);
bool function_1c5210(transform4x3f const *matrix, void *shape, long component, long filter);

// @retail 0x1e55d0 disabled
void __stdcall function_1e55d0(s_biped_physics_move *move, void *physics, s_biped_physics_output *output)
{
	byte *out = (byte *)move;
	byte *state = (byte *)physics;
	byte const *input = (byte const *)output;
	*(long *)out = 0;
	*(vector3f *)(out + 0x24) = *(vector3f const *)(input + 0x100);
	*(vector3f *)(out + 0x18) = *(vector3f const *)(input + 0xf4);
	vector3f &velocity = *(vector3f *)(out + 0xc);
	velocity = *g_4687a4;
	*(long *)(out + 4) = 0;
	out[8] = false;
	out[0x54] = false;
	*(vector3f *)(out + 0x58) = *(vector3f *)g_468788;
	*(vector3f *)(out + 0x64) = *g_4687a4;
	if (state[1] > 0) --state[1];
	switch (*state)
	{
	case 1: function_1f0450((s_shape_state *)(state + 0x10), out, (s_shape_carrier_contact const *)input); break;
	case 2: function_1fa810((long *)(state + 0x10), (s_motion_adjustment_result *)out, (s_motion_adjustment const *)input); break;
	case 3: function_1ec690(input, (s_state_c570 *)(state + 0x10), out); break;
	case 4:
	case 5: function_1fc4b0((s_tracked_point *)(state + 0x10), (s_tracking_output *)out, (s_tracking_state const *)input); break;
	case 6:
		state[1] = (byte)real_to_long((real)g_510c54->field_2_3 * 0.3f);
		function_1eb6f0((s_ease_input *)input, (s_ease_state *)(state + 0x10), (s_ease_output *)out);
		break;
	default: __assume(0);
	}
	function_1e5b50(state, (s_contact_dispatch_output *)out, input);
	c_movement_shape *shape = *(c_movement_shape **)(input + 0x14c);
	if (shape)
	{
		byte *component = g_51e9b8->data + (*(long *)(input + 0x18) & 0xffff) * 0xa0;
		byte *body = *(byte **)(*(byte **)(component + 0x70) + 0x40);
		c_movement_shape *current = *(c_movement_shape **)(body + 0xc);
		bool same = current == shape;
		if (current->type() == 0x17) same = same || *(c_movement_shape **)((byte *)current + 0x30) == shape;
		if (same) *(dword *)out |= 2;
		else if (shape->type() == 7)
		{
			real margin = g_47f05c + 0.001f;
			real radius = *(real *)((byte *)shape + 0xc) - margin;
			if (g_47f05c > radius) radius = g_47f05c;
			c_movement_capsule capsule((byte *)shape + 0x10, (byte *)shape + 0x20, radius);
			transform4x3f matrix;
			function_1d08e0(0, (s_havok_component *)component, &matrix);
			matrix.position.z += margin * 0.5f;
			if (!function_1c5210(&matrix, &capsule, *(long *)(input + 0x18), *(long *)(input + 0x24))) *(dword *)out |= 2;
			else *(dword *)out &= ~2;
		}
		else if (shape->type() == 4 || (shape->type() == 0x15 && (*(c_movement_shape **)((byte *)shape + 0xc))->type() == 4)) *(dword *)out |= 2;
		else *(dword *)out &= ~2;
	}
	if (**(dword const **)(input + 8) & 0x20)
	{
		long object_index = *(long *)(state + 4);
		function_b7740(object_index, &velocity, NULL, false);
		function_1c4b00(object_index, &velocity, NULL, 1);
		if (&velocity && velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k > 0.0001f)
		{
			function_b9b90(object_index, false);
			function_b7360(object_index);
			function_bba20(object_index);
		}
		point3f position;
		position.x = g_510c54->rate * velocity.i + *(real *)(input + 0xe8);
		position.y = g_510c54->rate * velocity.j + *(real *)(input + 0xec);
		position.z = g_510c54->rate * velocity.k + *(real *)(input + 0xf0);
		byte *object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
		bool active = (*(dword *)(object + 4) & 0x100) != 0;
		if (active) function_b87b0(object_index);
		if (*(long *)(object + 0x14) != NONE ||
			!(position.x < -32768.0f || 32768.0f < position.x || position.y < -32768.0f ||
			32768.0f < position.y || position.z < -32768.0f || 32768.0f < position.z))
		{
			*(point3f *)(object + 0x64) = position;
			object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
			if (*(long *)(object + 0xd4) != NONE) function_b58c0(*(long *)(object + 0xd4), 2);
		}
		function_1c4a80(object_index, false, false);
		if (active) function_b8600(object_index, 0);
		function_bba20(object_index);
	}
}
#endif
void function_1f19c0(byte const *request, s_shape_state *history, byte *out);
void function_1ed4a0(s_state_c570 *state, dword *output, byte const *input);
struct s_ease_state;
struct s_tracked_point;
void function_1f03e0(s_shape_state *state);
void function_1ec570(s_state_c570 *state);
void function_1eb640(s_ease_state *state);
void function_1fc2f0(s_tracked_point *tracked, point3f const *point, bool unknown);
void function_1fc350(long object_index, s_tracked_point *tracked);
point3f *function_b9dd0(long object_index, point3f *result);
void __stdcall function_1c3770(long object_index, dword flags);

/* Cleans up the previous state mode, initializes the new mode, and handles mode-transition updates. */
// @retail 0x1e54d0
void function_1e54d0(void *state, long mode)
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
			function_1fc350(*(long *)(physics_state + 4), (s_tracked_point *)(physics_state + 0x10));
			break;

		case 6:
			break;

		default:
			__assume(0);
		}
	}

	byte local_27f376 = (byte)mode;
	physics_state[0] = local_27f376;

	switch (local_27f376)
	{
	case 1:
		function_1f03e0((s_shape_state *)(physics_state + 0x10));
		break;

	case 2:
		*(long *)(physics_state + 0x10) = 0;
		*(vector3f *)(physics_state + 0x14) = *g_4687a4;
		break;

	case 3:
		function_1ec570((s_state_c570 *)(physics_state + 0x10));
		break;

	case 6:
		function_1eb640((s_ease_state *)(physics_state + 0x10));
		break;

	case 4:
	case 5:
	{
		point3f point;
		function_b9dd0(*(long *)(physics_state + 4), &point);
		function_1fc2f0((s_tracked_point *)(physics_state + 0x10), &point, local_27f376 == 5);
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
		function_1c3770(*(long *)(physics_state + 4), 0);
	}
}

// @retail 0x1e5a60
void function_1e5a60(void *physics, s_biped_physics_result *result, s_biped_physics_input const *input)
{
	byte *state = (byte *)physics;
	result->contact_index = NONE;
	result->other_index = NONE;
	result->object_index = NONE;
	result->flags = 1;
	switch (*state)
	{
	case 1: function_1f19c0((byte const *)input, (s_shape_state *)(state + 0x10), (byte *)result); break;
	case 2: break;
	case 3: function_1ed4a0((s_state_c570 *)(state + 0x10), (dword *)result, (byte const *)input); break;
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

struct s_physics_movement_input
{
	byte field_0[0x2c];
	long index;
	byte field_30[4];
	transform4x3f matrix;
	byte field_68[0xc];
	vector3f vector;
};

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
	bool field_a8;
	byte field_a9[0xdc - 0xa9];
	vector3f control;
	byte field_e8[0xc];
	vector3f default_direction;
	byte field_100[0xc];
	vector3f active_direction;
	byte field_118[0x138 - 0x118];
	vector3f velocity;
	real speed;
	long field_148;
};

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
	long field_4c;
};

struct s_physics_movement_globals
{
	byte field_0[0x134];
	s_physics_movement_settings *settings;
};

// @retail 0x1e6120
void function_1e6120(s_biped_physics_output *output, void *physics, real rate,
	bool airborne, bool limited, bool mode, real crouch)
{
	s_physics_movement_output *state = (s_physics_movement_output *)output;
	bool is_limited = limited;
	s_physics_movement_input *input = (s_physics_movement_input *)physics;
	state->index = input->index;
	state->matrix = input->matrix;
	state->vector = input->vector;
	state->rate = rate;
	state->field_a8 = mode;
	state->direction = state->default_direction;
	state->enabled = true;
	real blend = (state->flags & 4) ? 0.0f : crouch;
	if ((bool)((state->definition->flags >> 2) & 1) && !airborne)
	{
		s_physics_movement_settings *settings = ((s_physics_movement_globals *)g_4e034c)->settings;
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
		state->field_148 = settings->field_4c;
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

void function_1f1930(s_shape_side *side, const s_shape_contact *contact);
void function_1faeb0(const s_contact *contact, s_contact_result *result);
void function_1fc620(s_tracking_result *result, const s_tracking_source *source, const s_tracking_target *target);
void function_1ec3f0(s_unknown_object *object, s_unknown_output *output);

struct s_contact_dispatch_output
{
	long field_0;
	long direction;
	bool forced;
};

// @retail 0x1e5b50
void function_1e5b50(const byte *state, s_contact_dispatch_output *output, const byte *contact)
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
		case 1: function_1f1930((s_shape_side *)output, (const s_shape_contact *)contact); break;
		case 2: function_1faeb0((const s_contact *)contact, (s_contact_result *)output); break;
		case 3: break;
		case 6: function_1ec3f0((s_unknown_object *)contact, (s_unknown_output *)output); break;
		case 4: function_1fc620((s_tracking_result *)output, (const s_tracking_source *)(state + 0x10), (const s_tracking_target *)contact); break;
		case 5: function_1fc620((s_tracking_result *)output, (const s_tracking_source *)(state + 0x10), (const s_tracking_target *)contact); break;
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

#include "unknown_1dacb0.h"

struct s_type_94656b
{
	long unknown00;
	byte unknown04;
	byte unknown05[0x27];
	point3f point2c;
	point3f point38;
	point3f point44;
	c_type_709360 unknown50;
	byte unknown54[0x58];
	point3f pointac;
	byte byteb8;
	byte byteb9;
	byte unknownba[2];
	byte bytebc;
	byte unknownbd[3];
	point3f pointc0;
	point3f pointcc;
	real valued8;
};

struct s_character_physics_update_input_datum_a
{
	long unknown00;
	long unknown04;
	long unknown08;
	long unknown0c;
	long unknown10;
	byte unknown14;
	byte unknown15[3];
	unsigned long flags;
	point3f point1c;
	point3f point28;
	point3f point34;
	long unknown40;
};

struct s_source_a
{
	byte unknown00;
	byte unknown01[7];
	long unknown08;
	long unknown0c;
};

struct s_time_entry
{
	long time;
	short a;
	short b;
};

// @retail 0x1e67a0
void function_1e67a0(s_character_physics_component *component, s_type_94656b *datum, byte a, byte b)
{
	byte has_position = component->has_position;
	/* the parameter itself moves on to the selected position */
	component = (s_character_physics_component *)&component->position;
	if (!has_position)
		component = (s_character_physics_component *)g_4687b0;
	datum->pointac = *(point3f *)component;
	datum->byteb8 = a;
	datum->byteb9 = b;
	datum->unknown04 = 1;
}

// @retail 0x1e67f0
void function_1e67f0(s_type_94656b *datum, s_character_physics_component *component, c_type_709360 animation_id, point3f *p1, point3f *p2, point3f *p3)
{
	datum->unknown50 = animation_id;
	datum->point2c = *p1;
	datum->point38 = *p2;
	datum->point44 = *p3;
	datum->unknown04 = 1;
}

// @retail 0x1e6850
void function_1e6850(s_type_94656b *datum, byte a, point3f *p1, point3f *p2, real v)
{
	datum->bytebc = a;
	datum->pointc0 = *p1;
	datum->pointcc = *p2;
	datum->valued8 = v;
	datum->unknown04 = 1;
}

// @retail 0x1e68a0
void function_1e68a0(s_character_physics_update_input_datum_a *datum, s_source_a *source, long a1, long a2, long a3, bool b0, bool b1, bool b2, bool b3, bool b4, point3f *p1, point3f *p2, point3f *p3)
{
	datum->unknown04 = source->unknown08;
	datum->unknown08 = source->unknown0c;
	datum->unknown0c = a3;
	long source_mode = source->unknown00;
	*(long volatile *)&datum->unknown00 = a1;
	datum->unknown40 = a2;
	datum->unknown10 = source_mode;
	*(dword volatile *)&datum->flags = 0;
	datum->unknown14 = 0;
	if (b0) datum->flags = 1; else datum->flags = 0;
	if (b1) datum->flags |= 2; else datum->flags &= ~2;
	if (b2) datum->flags |= 4; else datum->flags &= ~4;
	if (b3) datum->flags |= 8; else datum->flags &= ~8;
	if (b4) datum->flags |= 16; else datum->flags &= ~16;
	datum->point1c = *p1;
	datum->point28 = *p2;
	datum->point34 = *p3;
}

// @retail 0x1e6980
void function_1e6980(s_time_entry *entries, short a, byte b)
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
	entries[index].time = g_510c54->game_time;
	entries[index].a = a;
	entries[index].b = b;
}

#include "unknown_1cafc0.h"
#include "normalize3d.h"
#include <math.h>
#include <string.h>
#include <xmmintrin.h>

real magnitude3d(vector3f const *v);

bool g_46fcc4 = true;
bool g_51e9bc;

// The operand orders here follow the count of named locals and inlined calls: the speed is stored and read back,
// the projection goes straight into the scaled add, the squared length is one expression and the jitter's 0.2
// factor is applied per component (not through vector3f_scale); each of these is needed for the byte match.
// @retail 0x1e6360
void function_1e6360(s_biped_physics_output *output, real rate, long object_index, real blend)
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
 *(real *)&state->field_148 = state->speed;
 state->velocity.i = state->control.i * limits.i;
 state->velocity.j = state->control.j * limits.j;
 state->velocity.k = state->control.k * limits.k;
 if (g_46fcc4)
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
 if (g_51e9bc)
 {
  long bits = g_510c54->game_time * *(long *)((byte *)state + 0x18);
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
 real field_148;
 long material;
};


void rotate_direction(vector3f *vector, vector3f const *axis, real sine, real cosine); /* forced inline in src/unknown_1eb8a0.cpp */
// The copies as memcpy, the named sine and cosine and the scale read in the call are match-only.
// @retail 0x1e5bb0
void function_1e5bb0(s_biped_physics_output *state, void *physics, void *animation_state, real speed_scale,
 long component_index, long object_index, void const *definition, long value, bool b, bool turning,
 bool c, bool landing, bool d, bool grounded, bool e, bool f, real gravity, real boost,
 vector3f const *control, point3f const *position, vector3f const *forward, vector3f const *up,
 vector3f const *facing_goal, vector3f const *facing, vector3f const *ground_velocity, long material)
{
 s_animation_state *animation = (s_animation_state *)animation_state;
 byte *component = g_51e9b8->data + (component_index & 0xffff) * 0xa0;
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
 memcpy(&state->velocity, g_4687a4, sizeof(vector3f));
 state->speed = 4.8f;
 state->field_148 = 0.0f;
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
   real rotation = angle * g_510c54->rate;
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
void function_1f1460(s_shape_state const *ground, vector3f *up, vector3f *forward, s_shape_carrier_contact const *state);
void function_1faa20(vector3f *forward, vector3f *up, byte const *state, long *ticks);
void function_1ecf50(vector3f *forward, vector3f *up, s_direction_rotation_input *input);

/* parameter order from retail's call setups, which load the register
   arguments last to first after pushing forward: 0xe3c90 and 0x118700 load
   output (EAX), up (ECX), then physics (EDX); 0xdd360 loads up before output */
// @retail 0x1e5af0
void function_1e5af0(void *physics, vector3f const *forward, vector3f const *up, s_biped_physics_output *output)
{
 switch (*(byte *)physics)
 {
 case 1: function_1f1460((s_shape_state *)((byte *)physics + 0x10), (vector3f *)up, (vector3f *)forward, (s_shape_carrier_contact *)output); break;
 case 2: function_1faa20((vector3f *)forward, (vector3f *)up, (byte *)output, (long *)((byte *)physics + 0x10)); break;
 case 3: function_1ecf50((vector3f *)forward, (vector3f *)up, (s_direction_rotation_input *)output); break;
 case 4: break;
 case 5: break;
 case 6: break;
 default: __assume(0);
 }
}
