// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_1E67A0.CPP: character physics update input datum setters */

#include "unknown_11c920.h"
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

struct s_physics_initial_state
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


// MiniMax S (11-20): no new form, no lower score (114): the first difference is inside the inlined rotation helper, whose body lives in src/unknown_1eb8a0.cpp, a file this lane may not edit; the block copies, the side crosses and the snap exit's copy follow from it.
// MiniMax B (11-18): no new form, no lower score (114): the first difference is still inside the shared inlined rotation helper, whose source is in another lane's file, so the block copies, the side crosses and the small-turn exit remain.
// MiniMax B (11-19): no new form, no lower score (114): the first difference is still inside the shared rotation
// helper, whose source is in src/unknown_1eb8a0.cpp, so the block copies, the side crosses and the small-turn exit are
// not this file's to change; the reduced image omits that file, so the fast score also carries that caveat.
// MiniMax G (11-19): no new form, no lower score (114), body unchanged. The score depends on the reduced image: alone the
// function reads 409 (1167 B against retail's 1382) because the rotation helper is not inlined; with an address from the
// helper's own file (0x1eb640) in the same check it reads 114 (1389 B) with the helper inlined. The first difference is
// inside that inlined helper (its source is in src/unknown_1eb8a0.cpp, which this lane may not edit): retail copies the
// vector's component with `movaps` and multiplies the axis from memory, ours loads the axis and multiplies by the vector's
// register, and that swap moves the whole rotation block's register roles.
// MiniMax I (11-20): no new form, no lower score (114): the first difference is still inside the shared rotation helper, whose source lives in another file, so the block copies and the side crosses are not this file's to change.
// score 75 (was 111): frame 0x18, sample home and both exits agree; rotation products, side crosses, moved_away and side-dot order remain.
// M3 lane 8 r261 (control 111 with 0x1eb640 in the image): the alignment test as `!(alignment <= 0.5f)` 138; the up
// vector through a named const pointer for the rotation call and both side dots 144; the rotated alignment named
// before moved_away 151; the velocity rows reading the scale field at each use 194; the velocity copied from the
// movement and scaled in place 210. The first difference is still inside the inlined rotation helper, whose file
// was another lane's this round (BLOCKED-BY 0x1ecf50's file).
// M3 lane 11 r123 (compile-only screen with the rotation helper pasted in, which reproduces this body's rotation; the
// axis products' sides as a signature, retail j/k-with-j/k copy-first, ours load-first): no-code reads of the rotated
// vector's or the axis's components before the call, all 64 subsets: the axis reads change nothing, any vector read
// turns more products load-first; 0-7 extra referenced locals: never copy-first; the rotated copy built field by field,
// through vector3f_assign or assigned after its declaration, or declared at the function top: same or worse; the seven
// input copies in 60 random orders: identical rotation; four helper bodies (crosses first, an input copy, a cross
// aggregate, a staged result): none gives retail's sides. So the sides follow the helper body (BLOCKED-BY 0x1ecf50's file,
// which holds the helper), not this caller. Fast: the rotated copy taken from the forward parameter 194.
// Earlier header detail: 114 at r76): Frame 0x18 and sample home agree; rotation products, side-dot and exit scheduling remain.
// Earlier copy of the first line (114, was 114; 114 at r76): Frame 0x18 and sample home agree; rotation products, side-dot and exit scheduling remain.
// MiniMax D (11-16): no new form, no lower score (114): the permuter searched this file for 303 s (31 tries, 5 worse
// variants taken, 1 restart; the reduced image's baseline 108 equals the full image's 108) and found no improvement; the
// first difference is still the inlined rotation's dot, where retail copies the vector's component into the destination
// with `movaps` and multiplies the axis from memory while ours loads the axis and multiplies by the vector's register -
// that body sits in src/unknown_1eb8a0.cpp, which this lane may not edit, and every other form measured above 114.
// MiniMax A (11-12): no new form, no lower score (114, the reduced image and the full build agree): naming the
// sine and the cosine before the rotation call scores 150 (1382 bytes) against 114, so the call keeps its
// expressions; the first difference is still the inlined rotation's dot and cross products, whose body is in
// another file: retail multiplies the vector's component by the axis's from memory and sums the terms j, k, i,
// ours multiplies the axis's component by the vector's and sums them i, j, k.
// MiniMax S (11-07): no new form, no lower score; the crosses declared apart, declared at first use or
// declared at the top of the body give 114, the two cross calls swapped give 124 and the goal copy by
// components gives 120, so the body stays; the rotation products, the side-dot order and the exit copies differ.
// MiniMax R (11-05): no new form, no lower score; writing the two turn-block crosses out with retail's
// differing third terms gives 140 at retail length (the rotation block is re-generated), so the body stays.
// MiniMax S (11-10): no new form, no lower score (114); the reduced image lays this function out differently from retail as well (fast 409,
// 1167 bytes against 1382), and the rotation products, the side-dot and the exit scheduling are unchanged; the full check agrees with the
// queue (114, ours 1389 bytes against retail's 1382).
// Earlier 114 (was 114), merged from a second score line: Frame 0x18 and sample home agree; rotation products, side-dot and exit scheduling remain.
// Round 16: retail takes the animation state in EAX, the component index in EDX, the physics
// pointer in ECX and the output pointer in EDI, then the object index, the definition, the value
// and the flags on the stack; this file's declaration describes another order and the callers are
// in other files. Retail keeps the axis pointer in EBP, the sampled vector at [esp+0xc] and the
// sine and the cosine in the dead argument slots.
// Earlier 114 (was 155): 1389 bytes against 1382, aligned 61 against the old body's 97. The existing rotate_direction on a
// Then (was 155): 1389 bytes against 1382, aligned 61 against the old body's 97. The existing rotate_direction on a
// separate copy of forward, with sin and cos as direct arguments and `!(fabs(angle) < 0.0001f)`, gives retail's sample
// slot, guard, schedule and rotation registers except four products: retail copies v.j/v.k and multiplies by axis.j/axis.k
// from memory, ours loads the axis (the same for goal.j against rotated.j/k in the turn block, and from them the
// last dot's order). Tried on this body (fast with a local copy of the helper, the plain build inlines the existing one
// the same): `moved_away` preset false and set in the test 92 at 1387 bytes (retail's `xor dl, dl`/`mov dl, 1`; a flag set in a
// test, match only); the side dots as (up, new) * (up, old) 106 (aligned 51; NOT kept: an operand order picked by score, retail
// forms the old-cross dot first at 0x1e607d; body restored at 114), (new, up) * (up, old) 107 (aligned 44), (old, up) * (new, up) 111,
// named side values 150 (1382 bytes, the rotation products all load first), moved_away computed before the crosses 190, the
// crosses declared apart or swapped 106 (same). Compile-only: parameter orders of the helper, cross or dot orders and
// operand sides, component locals, named sine/cosine (worse), a named rotation or rate, `angle *= rate`, a named axis,
// helper-returned pointers, indexed or cast access, by-value vector: about 6000 forms, none gives the four products with
// retail's registers. Past a size limit of the tail block (15 extra one-field reads, diagnostic) the products come out
// as retail's, but v.j/v.k take XMM1/XMM2 where retail has XMM5/XMM6.
// Earlier: Frame 0x18 agrees; sampled-vector slot and rotation/output scheduling remain.
// MiniMax R (10-31): shared sample/forward vector 160 with retail's `!(0.0001f > fabs(angle))` guard, 198 with `>=`; in-place rotated 166, old-body retail guard 173; turn block on the axis 227/210, cross dots on facing_goal 194; no lower score.
// movement/rotation homes and cross/result lifetimes still differ.
// Frame 0x18 agrees; sampled movement/rotation homes and SSE/output scheduling still differ.
// Frame 0x18 agrees; sampled-vector homes and x87/SSE rotation scheduling remain.
// Earlier: movement/rotation homes and cross/result lifetimes still differ.
// early side products 249f; single turn cross 249f.
// rotation cross as old 155f; rotation cross as new 153f.
// one rotation cross for both 245f; saved forward reads 220f.
// saved forward plus shared cross 232f; indexed equal rotation rows 181f.
// movement/original stack homes and rotation scheduling remain; forward scalar
// inputs early/late 201/216; shared cross/forward/both scales 206/190/190; projected axis 214;
// projected axis plus cross scale 212; common forward vector result 234.
// movement slot and rotation/output allocation still differ.
// Existing velocity scale 185; scale from field 186; first dot products commuted 155;
// side projection values 166; rotated alignment value 166; axis field reference 155;
// output record reference 155; scale plus dot flow 185. Opening body retained.
// movement/rotation homes and scalar scheduling remain;
// i/j/k/all cosine terms 168/177/192/208;
// i/j/k/all axis projection terms 186/168/168/218. Opening body retained.
// Complementary cosine 166; guarded early alignment 205; early moved-away result 231;
// completed side product 169; complement with early result 231; indexed velocity scale 220;
// actual animation reference 155; actual forward-field reference 248. Movement/rotation homes remain.
// sampled-vector slot and rotation/exit schedule still differ.
// Cross before projection 201; late axis 185; split axis projection 166; goal snapshot 247;
// direct selection tests 204; turn-first guard 156; scalar final writes 192; library copies 155.
// sampled-vector slot and scalar/rotation/output scheduling remain.
// Native cross/rotation/both coordinate initializers; immutable original, cross,
// rotation, both computed vectors and all three vector values
// Fast scores 155/155/155/155/155/155/155/155; original body retained.
// Round 361: complete/row-local additive sums 174/174; complete/row-local compound rows 218/185;
// aggregate additive construction 174; complete/row-local additive and weighted parts 185/185;
// additive vector plus plain subtraction loop 204 (fast). Complete opening body restored.
// Cross before/between trigonometric values 202/200; direct axis fields 247; immutable rotation scalars 155; native scaled velocity 214; with early cross 238; early/mid cross plus direct axis 261/236.
// Projection through private dot / uniform private sums / uniform shared dot / shared turn
// dot 185/185/185/155; those four with all three shared crosses 185/185/185/157. All restored.
// All-row cosine/axis/sine multiplicand orders, seven nonempty combinations, 155 each; rate-first
// rotation product 155. Existing private dot/cross/both force-inline declarations 155/155/155,
// without replacing the rotation cross. Original products, helpers and declarations retained.
// double scale 237; double scale helper 223; movement inline 155; movement noinline 155; movement inline
// noinline 155; inline double helper 223; noinline double helper 223; inline noinline double helper 223.
// Round 330: Native rotation 155; paired double trig 281; rotation plus trig 281; double projection 276;
// rotation/projection 276; trig/projection 281; all native precision 281; native output velocity sampling
// 246. Exact-match-only forms restored.
// Native float scale to output/in-place/returned output 186/206/248;
// the same three with sample scope 186/206/248; uniform axis value with direct/in-place scale
// 266/288. Direct native scale reaches retail length but regresses; original sampled scaling retained.
// Round 332: Sample-angle, turn-angle and paired trig scalar home names, each
// and every combination, 155; all with projected-axis scalar home 155. All restored.
// Round 150: Existing cross producer first/second value inputs and returned output, seven combinations 305/307/379/273/234/228/261; both input references 155. All restored.
// Sampled-vector slot and rotation/output allocation remain.
// Native rotation producer with value/reference/pointer direction and pointer/reference axis,
// output forms 220/220/220/220; returned vector forms 258/256/256/258. All restored.
// Round 220: Five/all input flag packing 382/387; five/all flags from native ordered tests
// into a real result word 368/398; corresponding conditional result words 391/374;
// complete result at entry with either role name 398/398. Earlier initialization now differs;
// original field-by-field flag production, sampled vectors and all rotation expressions restored.
// Round 199: Canonical turn-result byte/short/long 155/161/159; side-test outputs and
// result declared before sampling, bool/byte/short/long 155/155/161/159; all vector
// workspaces declared before sampling with distinct side-output names 155.
// Round 201: Shared sample/rotation-cross workspace 201; with original-side/rotated-side/sequential
// side reuse 207/199/246; the same four with existing rotation-cross helper 201/207/199/246. Original
// workspaces restored.
// Round 227: Original fields at use, compound projection/cross, their pairs/all,
// direct fields plus compound projection and existing cross helper 202/171/185/200/204/153/195/262. Restored.
// Complete rotation rows jki/jik/kij/kji/ikj 204/202/204/206/167;
// complete rotation and cross rows jki/kij/kji 206/200/203. All restored;
// sampled-vector slot and rotation/output scheduling remain.
// Round 56: Sample/forward workspace 187 (sample home and length agree); with ordered guard 178;
// ordered guard alone 173; sampled_movement/direction names 155/155; single sample/forward/rotated
// workspace with scalar inputs 195; reversed angle comparison 155; sample/forward workspace with
// existing cross helper 187. Original body restored.
// Round 194: dot producer first/second/both value inputs 320/385/525;
// first/second/both input references 155/155/155; value/reference and
// reference/value inputs 320/385. Original dot interface and body restored.
// Round 111 (fast): 25 name pairs for the sampled vector and the forward copy 155 each; the sample in
// its own closed block 155; one shared vector for sample and forward copy 187 (retail slot and length),
// plus `!(fabs(angle) < 0.0001f)` 178, plus an in-place rotate of it 155 at 1382 B (retail re-reads
// each axis component and puts cosine in the angle's dead slot +0x34, sine at +0x44; ours caches the
// axis and swaps them); cosine declared first 155; five sine/cosine name pairs 155. Original restored.
// Round 206: Complete scalar first/second cross inputs and rotation-axis observations, seven subsets
// [194, 202, 192, 298, 339, 306, 336]; all with immutable original 336. Original restored.
// Round 308: Complete three-row indexed rotation, original/projection-first additive operands with long,
// unsigned-long, short and byte coordinates: 176/176/176/176/296/296/296/296. Original rows and
// body restored; sampled-vector homes and rotation/output scheduling remain.
// Round 430: staged rotation cross/paired side crosses/both 184/153/184; those with common
// completion 184/153/184; both with early side-output storage, with/without common completion 184/184.
// Two-point side-product gains rejected; original helpers, storage, ordered guard and body restored.
// Round 207: completed sample copied to velocity then scaled in place, original/rate-angle/
// per-use scale/both 208/265/211/262; the same four through the shared float scale
// 220/207/220/207. Original sample, field stores, angle storage and includes restored.
// Round 53 (lane 9, fast; the score is a lockstep count, so a one-instruction shift in a region costs
// the rest of it): `!(fabs(angle) < 0.0001f)` 173 (retail's exact `fld; fcompi; ja` test at 1382 bytes;
// the rotation is then one instruction short and the turn block two short of retail); with moved_away
// preset false and set in the test 176 (retail's `xor dl, dl` ... `mov dl, 1`; flag form, needs a match);
// with the rotation done in place on the forward copy 178; with sin/cos of `angle * rate` and no rotation
// local 156, the same on the original body 169. A /FAs frame probe (compile only) groups movement with
// new_cross at -12 and original/rotated at -24 (retail: movement with original/rotated, new_cross alone);
// declaration order and names never move it, one extra early read of original swaps movement and original.
// Extra arithmetic tuples anywhere rotate the turn-block dot sums toward retail's j,k,i / j,i,k orders.
// Round 26 (lane 14, fast): the sampled vector's slot follows reference counts: two extra reads of it
// (diagnostic only) put it at retail's [esp+0xc], sharing the forward copy's slot, 236 at 1415 B. Side
// cross names cross_a/cross_b and z_ names, and the two crosses declared apart, 155 each (slot unchanged);
// existing vector3f_scale into velocity 186 (1382 B, slot unchanged); vector3f_scale in place then a
// copy 206 (slot fixed, the scale goes through memory); the same by hand 203; in place plus
// `!(fabs(angle) < 0.0001f)` 200; copy then scale in place 220; `moved_away = false` set inside the
// test 159 (retail's `xor dl, dl` ... `mov dl, 1`, a flag set in a test: only with a match).
// Round 56 (m3 lane 1, fast): the sample vector in its own block closed after the velocity stores (angle outside)
// 155 (same code: scope does not place the slot); that with `!(0.0001f > fabs(angle))` 173 (the test and the
// forward copy then retail's, the sample still at +0x18); one vector for the sample, the forward copy and the
// rotation done in place (cross and projection first) with that test 155 at 1382 bytes (everything up to the
// rotation is then retail's: sample at +0xc, test, copy; left the axis read into registers where retail uses
// memory operands, and sine in the angle's dead slot +0x34 where retail puts cosine there and sine at +0x44);
// on that, cosine before sine 156, the moved-away flag preset false and set in its test 178.
// Round 191 (lane 3, fast): on the 1382-byte shared sample/forward vector with the
// `!(fabs(angle) < 0.0001f)` guard and an in-place rotation (155, everything before the rotation
// matches): rows assigned j, i, k 149 (a compile-only screen of the rotation block also ranks j,i,k
// first; dot term/operand orders, cross component orders and sine/cosine order change nothing);
// with dot3f for the four turn-block dots 149 (VC still forms the alignment dot k, j, i; retail j,
// k, i); plus dot3f for the projection 154; plus cross3f for the turn crosses 154, and for the
// rotation cross 154. The shared-vector in-place rotation through the sibling 0x1ecf50's rotate form
// 176 (1385 bytes); a separate forward local rotated in place with the sample in its own block 169
// (the slot is not shared). Retail keeps the vector components in XMM and multiplies by the axis from
// memory; ours loads the axis into the destination registers.
// Round 293: Complete scalar velocity-product schedules ijk/ikj/jik/jki/kij/kji
// 219 each (frame 0x24, retail length); all-input then all-product and per-row compound
// producers 213/213. Original sampled-vector, frame 0x18 and full body restored.
// DL220: Native scalar rotation-cross storage, crossed with original/axis scalar observations and complementary cosine:
// 196/203/248/236/196/221/247/228. Sample home and rotation/output scheduling remain. Original body restored.
// DL224: Final direction decision in bool/long/byte storage, bit before/after publication:
// 173/166/173/166/173/166; selected direction pointer consumed twice, bit before/after publication
// 213/215. All restored; sampled-vector slot and rotation/output schedule remain.
// Round 76 (lane 12, fast, 0x24590 listed; al = aligned count against this body's 97): the sample and rotated vector as
// one local, with an in-place rotate helper (projection first or cross_i first) and the `up` parameter as axis,
// `!(0.0001f > fabs(angle))` 204/204, `>=` 215/215; with `&state->up` as axis 165/165 (1383 bytes, al 123), `>=`
// 197/197; retail still reads v.j/v.k into registers and multiplies by memory for the axis.j/k products. 120 random
// spellings of that helper (sum order, operand sides, cross order, compile-only) stay flat: 37 of the 78 rotation lines differ. None kept.
// DL226: Existing complete vector setter at goal output, rotated output and original-input
// copy boundaries, subsets 1..7 then all with the complete rotated producer: 164/201/193/218/210/224/216/213.
// Both output setters reach 1382 bytes at 193; all restored. Sample/rotation/output homes remain.
// DL235: Native output bitfields at input/support/turn boundaries, subsets 1..7,
// then all with word bit storage: 372/206/398/155/372/206/398/396.
// Original record and body restored; sampled-vector and rotation/output homes remain.
// Round 510: overlap-safe original-input/goal-output/rotated-output library-copy subsets
// 202/162/222/155/225/168/228; all plus initial native copies 386. Rotated-output-only reaches retail
// length but ties 155; broad copies raise the unmatched caller. Original body restored; sample home
// and rotation/output schedule remain.
// DL237: Existing complete scalar setter at sampled velocity, crossed with complete
// cross/rotation setters and uniform live scale: 186/155/186/157/209/182/187/182. All restored;
// sample home and rotation/output scheduling remain.
// DL239: Complete native up-vector for rotation and side tests, four acquisition phases with
// original/multiply-used uniform forward ownership: 266/268/268/268/255/256/256/256. Original
// complete body, observations, arithmetic and ordered angle guard restored; sampled-vector and
// rotation/output homes remain.
// J242: Final direction pointer record/scalar 199/193; final bool/byte/long decision 184 each,
// delayed publication arms 140; native vector result/common exit 114/114; coherent rotation
// inline/force-inline 114/114. NOT kept: no gain. Original body and every declaration restored; j/k
// rotation ownership and turn/output scheduling remain.
// Earlier: 1389 bytes against 1382, aligned 61 against the old body's 97. The existing rotate_direction on a
// separate copy of forward, with sin and cos as direct arguments and `!(fabs(angle) < 0.0001f)`, gives retail's sample
// slot, guard, schedule and rotation registers except four products: retail copies v.j/v.k and multiplies by axis.j/axis.k
// from memory, ours loads the axis (the same for goal.j against rotated.j/k in the turn block, and from them the
// last dot's order). Tried on this body (fast with a local copy of the helper, the plain build inlines the existing one
// the same): `moved_away` preset false and set in the test 92 at 1387 bytes (retail's `xor dl, dl`/`mov dl, 1`; a flag set in a
// test, match only); the side dots as (up, new) * (up, old) 106 (aligned 51; NOT kept: an operand order picked by score, retail
// forms the old-cross dot first at 0x1e607d; body restored at 114), (new, up) * (up, old) 107 (aligned 44), (old, up) * (new, up) 111,
// named side values 150 (1382 bytes, the rotation products all load first), moved_away computed before the crosses 190, the
// crosses declared apart or swapped 106 (same). Compile-only: parameter orders of the helper, cross or dot orders and
// operand sides, component locals, named sine/cosine (worse), a named rotation or rate, `angle *= rate`, a named axis,
// helper-returned pointers, indexed or cast access, by-value vector: about 6000 forms, none gives the four products with
// retail's registers. Past a size limit of the tail block (15 extra one-field reads, diagnostic) the products come out
// as retail's, but v.j/v.k take XMM1/XMM2 where retail has XMM5/XMM6.
// B384: Current rotation-helper input with shared sample/rotation workspace, native/CRT/forward/backward
// copies; independent CRT/forward/backward/setter copies: 176/176/193/189/114/188/188/205. Original helper input,
// separate sample and rotated values and complete body restored; rotation product allocation remains.
// AC502: Three nested animation admissions, four independent failure-prefix lengths and
// complete admission with small-angle failure: 114 each. Original guard, shared rotation call,
// vector storage and complete body restored; rotation multiplicands and exit scheduling remain.
// F351: Exhaustive nested/conjunction moved-away results, bool/byte/short/long
// 114/114/119/118/114/114/119/118. NOT kept: no match for result/domain forms;
// original rotation graph and complete body restored; j/k products and output scheduling remain.
// Lane 17 r37 (plain): `moved_away` as `alignment > 0.99f ? ... : false` 114; its dot as (rotated, goal) 114; the
// side crosses declared with the sampled vector 114; both side crosses through the existing cross3f_staged 112 (1389
// bytes, same cross schedule; gain 2, not kept); on that, `dot < alignment` 112. Body restored.
// B394: Native first-channel fields, direct/reference/pointer ownership 114/140/140;
// those with existing native physics input 140/150/150; native fields/output reference 114;
// channel/input/output identities 150. NOT kept: ties or regressions; original complete body restored.
// DH319: Complete final turn-test stop/continue results in bool/byte/short/long
// storage: 140/140/140/140/140/140/140/140, all 1382 bytes. Original expression
// restored; native j/k products, side-dot and output scheduling remain.
// Round 66 (m3 lane 11, fast with 0x24590, 0x1cd6c0 and 0x1ecf50 listed): `turning && c` 116; the
// alignment dot as (forward, goal) 116; `if (c) if (turning)` 114; `rate * angle` 114; the side crosses
// declared at the top of the turn block 114; `0.5f < alignment` 114. Unused-local probes (1-8, diagnostic,
// same counts anywhere before the rotation): 140/150/150/139/163/166/144/112, 1-6 at 1382 bytes; with the
// moved-away flag preset and set in its test 94 (probes 145-167). Both exits: retail loads all three
// forward dwords (ESI/EDX/EAX, flags in EBX) before its stores, ours copies interleaved.
// Y562: Native real absolute/sine/cosine APIs, subsets 1/2/4/3/5/6/7, then all
// with a double angle producer: 201/196/196/106/106/101/131/131. NOT kept: combined API gains need a byte match; isolated APIs regress. Original body restored.
// Y564: Existing complete vector setter on the current rotation graph at goal/rotated/initial
// copy boundaries, subsets 1/2/4/3/5/6/7: 122/176/205/171/197/203/195.
// Both final overlap-safe library copies 99 at 1382 bytes (plain 99). NOT kept: adds
// library calls where retail copies three components inline. Original entire body restored.
// P298: Actual turn admission at entry/sample/scaled/rotation boundaries, short-circuit
// 382/335/203/192; eager Boolean inputs 336/183/183/183. All restored; rotation
// multiplicands and exit scheduling remain. NOT kept: early decision lifetimes did not match.
// F371: Uniform side-cross row-local leading/trailing/both product parts
// 112/112/93; complete product phases 112/112/93; complete i/j/k
// component results mutable/const 112/112. NOT kept: the 93 product-lifetime
// forms still miss native rotation multiplicands, side-product residence
// and final load-all copies; allocation-only gain requires equality. Original
// private producer and full body restored; rotation provider stays exact.
// B422: Actual goal-alignment cutoff admission, bool/byte/short/long, positive/complementary:
// 142/142/142/142/142/142/142/142, all 1382 bytes. NOT kept: no byte match; decision residence worsens rotation allocation.
// Original complete body restored; vector/axis products, side dots and final copy scheduling remain.
// F373: High-alignment predicate bool/byte/short/long, after/before
// the side crosses: 140/140/140/140/172/172/176/175. NOT kept: no match;
// original body restored, rotation multiplicands, side-dot residence and
// final load-all copies remain.
// F379: Isolated oriented-side crossing/complement outcomes, bool/byte/short/long,
// 140/140/140/140/140/140/140/140 at retail length. NOT kept: regressions;
// original complete body restored, native j/k multiplicands and final copy scheduling remain.
// N366: Native direction-output copy ranges at goal/rotated/initial-forward boundaries and complete
// backward ranges do not recover eager inline copies. The 100-point output forms add out-of-line copy
// calls absent from retail, including the retail-length form. Original direction copies, shared rotation
// and full body restored; j/k products, side-dot and exit scheduling remain. Scores
// 100/110/100/303/308/307/312/318. NOT kept: unmatched result-ownership forms.
// Round 588: Complete scalar captures at goal/turned final copies and rotation input,
// seven subsets then all immutable: 150/174/192/181/206/223/221/221. NOT kept: one-use
// input captures miss equality. Original shared rotation and complete body restored;
// j/k rotation products, side-dot residence and final load-all copies remain.
// P337: Complementary moved-away bool/byte/short/long, complete logical producers
// 95/95/101/99; exhaustive arms 115/115/119/118. NOT kept: inverted result/test
// branches miss native early zero; j/k multiplicands and eager final copies remain.
// Original complete body and every existing helper restored.
// P339: Complete absolute-angle producer at sample/scale boundaries, mutable/const
// real/double: 144/144/172/172/144/144/172/172. NOT kept: all regress;
// original complete body restored. Native rotation multiplicands, side dots and
// eager final copies remain; shared rotation and movement providers stay exact.
// P341: Existing native component getter/support input, pointer/reference and mutable/read-only, shifted
// word/native bitfield: 114/114/114/114/114/114/114/114. NOT kept: no native rotation-product or
// side/output allocation recovery; original raw input, include set and complete body restored.
// Round 64 (m3 lane 14, fast with 0x24590, 0x1cd6c0, 0x1ecf50 listed; masked aligned 55 at 114): the goal copy by components 120
// (aligned 51; direct [edi+N] stores, retail keeps ECX), the rotated copy by components 169 (aligned 129, forwards the products),
// both with the preset flag 176; memcpy for either or both exits 114 (identical to the struct copy); dead reads ahead of the turn test
// 8/15/20/30/45 112/144/150/140/140, ahead of the crosses 8/15/30 112/145/140 (the axis loads first in all of them). Retail's exits load
// all three dwords into ESI/EDX/EAX before any store; no copy form gives three registers. Body unchanged.
// T72: Existing side-cross pointer/reference output and ignored pointer/reference results,
// reference-output consumed results and all-reference input/output contracts:
// 114/114/114/114/114/150/114/114. NOT kept: no native rotation/side/output equality;
// original private helper, both invocations and complete body restored.
// Lane 9 r98 (fast, 0x24590/0x1cd6c0/0x1ecf50 listed, control 114): the flags store before the goal copy 107 (1384 bytes; ours
// then ORs the flags in memory, retail loads them into EBX among the goal loads; a statement order picked by score, gain 7, not
// kept); the side crosses through the existing cross3f 114 (same code); diagnostic only, that flags order with the moved-away flag
// preset and set in its test and the side dots as (up, new) * (up, old) 90 at 1382 bytes (rotation products, the turn crosses'
// registers, the alignment and side dots and the load-all exits left); the moved-away test written inline in the condition 160 (1367);
// a named `axis` pointer for the rotation and both side dots 148 (1382). Body restored.
// T77: Complete goal-output record staging mutable/read-only, immediate or flags-between
// input capture and publication 140/134/140/134; turned-output record staging or full
// coordinate initializer, mutable/read-only 140/189/140/189. NOT kept: eager copy-boundary
// diagnostics miss equality; original full body and shared rotation call restored.
// Lane 1 r83 (fast, 0x24590/0x1cd6c0/0x1ecf50 listed; al = aligned lines left / the same with registers masked, control 114, al 61/37).
// LEAD, both exit tails then retail's (ESI/EDX/EAX loaded before the stores, flags in EBX, last 32 lines equal): the goal copied into the
// rotated local (`rotated = *facing_goal; state->flags |= 32;`) with no early return and one `state->forward = rotated;` at the end:
// 114 (1389 bytes), al 47/31. Not kept (the count ties). On that form: the moved-away flag preset false and set in its test 77 (1387, al
// 45/29, a flag form), plus the side dots as (up, new) * (up, old) 75 (al 35/27); the side dots alone 106 (al 37/29), their arguments swapped
// 111; the side test in a named bool 123 (1382), named before moved_away 205, after it with moved_away computed last 205; `moved_away ||`
// first 104 (1382, no flag byte); the moved-away test inline 160 (1367); its dot as (rotated, goal) or `dot < alignment` 114; alignment as
// (forward, goal) 116; the new cross first 124 (1382); cross3f_staged for both or the old cross 112, for the new one or cross3f for both
// 114; `turning && c` 116; moved_away as if/else or a ternary 114; a `snap` bool or'ed from both tests 123; rotated declared beside the
// sample 114. Both exits through the existing by-value vector3f_assign on the old body 171 (1383, the components go through XMM).
// Unused-local probes 1-8 on the lead (diagnostic): 123/133/133/122/164/167/144/112, 1-6 at 1382 bytes with every rotation product
// load-first; period 8. On the lead, the existing float trig calls: sinf and cosf for the rotation 84 (1384, al 52/40: the rotation is
// unchanged and the turn block's products move, a phase change; each alone 196/196, fabsf for the guard 201, all three 132), with the flag
// form 106, with the swapped side dots 115, with both 87; the time step read through a new inline getter (diagnostic, plain or forced,
// either operand order) 127 (1382, al 103/66: every rotation product load-first), with the flag form 170, with the side dots too 168.
// Left on the lead: the four rotation products and the new cross's goal.j products (retail copies the register and
// multiplies from memory), the old cross's two forward.i products (retail loads forward.i), the side-dot order and the flag byte.
// Lane 5 r166 (fast, 0x24590/0x1cd6c0/0x1ecf50 listed, control 114): `__forceinline` on initial_cross 114 (same code; last
// measured on the 155 body); the angle guard as `fabs(angle) >= 0.0001f` 205 (1391 bytes); the rotation angle computed before
// the forward copy 125 (1388); angle declared before movement 114; the side test as `0.0f >= product` 114. Body restored.
// Lane 12 r104 (fast, 0x24590/0x1cd6c0/0x1ecf50 listed, control 114): lane 1's lead (goal copied into `rotated`, one store
// at the end) re-measured 114; on it the flag store before the goal copy 107 (1384 bytes, lane 9's number for that order on
// this body); that with `moved_away ||` tested first 112 (1374); both orders on this body with its early return 111 (1374);
// `moved_away ||` first alone on this body 104 (1382; it short-circuits past the side products, which retail evaluates
// first (its jae at 0x1e60d1, then the flag), so not retail's order and not kept); the sine and cosine named before the rotation call 150 (1382).
// Also: both side crosses with their arguments reversed (the product's sign is unchanged) 138 (1394); the side dots' arguments
// swapped on this body 111 (1393; lane 1's number for that swap on the lead); moved_away preset false and assigned the second
// comparison inside the 0.99 test 117 (1391).
// Round 148 (m3 lane 7, fast; masked = register-masked aligned count, control 114 [55]): lane 1's lead with sinf/cosf
// re-measured 84 [60] (1384 bytes); new on this body: sinf/cosf for the rotation 101 [72] (1384; the rotation products are
// unchanged and the turn crosses move, a positional gain, not kept), with fabsf for the guard too 131 [83] (1375), with the
// sine and cosine named before the call 167 [129], with `angle * rate` passed to both and no rotation local 186 [91] (1365);
// initial_cross taking references 114 (same code); the side test as `!(product > 0.0f)` 104 [61] (1390; it compares the
// product with a zero constant where retail and this body compare a zeroed register with jae, so the gain is positional,
// not kept). After it: the moved_away comparisons written constant first (`0.99f < alignment && dot < alignment`) 114,
// initial_cross `__forceinline` with references 114, a selected-forward pointer (`new_forward = facing_goal;` in the snap
// case, one `state->forward = *new_forward;`) 199 [129] (1352 bytes), the angle guard as `if (fabs(angle) < 0.0001f) return;`
// 114, the animation test as an early return 114 (all 114s same code); re-measured: the side dots as (new, up) * (old, up)
// 111 (1393, the count and length of the listed (old, up) * (new, up)), `0.5f < alignment` 114. The rotation products
// come from rotate_direction (an Avoid file this round).
// m3 lane 1 r92 (fast, 0x24590/0x1cd6c0/0x1ecf50 listed, control 114, register-masked aligned 55): no trial run. The first
// difference (+0x1f3) is the inlined rotate_direction's dot and cross products (ours loads axis.j/axis.k and multiplies by the
// vector's registers, retail copies v.j/v.k and multiplies by the axis from memory); that body sits in src/unknown_1eb8a0.cpp,
// an Avoid file again this round, and a private copy here would be a twin of an existing helper. The rest (initial_cross's
// schedule, the side-dot order, the moved-away flag byte, the exits) is the commutative-operand group of round 83's lead; every
// natural form for those found here (cross helpers, cross order and declaration, dot sides, named dots, flag spellings, the
// joined exit) is listed above. Blocked: rotate_direction's body in src/unknown_1eb8a0.cpp is held this round.
// M3 lane 15 r76 (fast with 0x24590/0x1cd6c0/0x1ecf50, and for the helper forms every rotate_direction user and
// src/unknown_1eb8a0.cpp's functions; aligned/masked in brackets, control 114 [88/55]): rotate_direction (not held this round) with
// its dot as dot3f(axis, vector), its cross rows written axis first, or `(1.0f - cosine) * dot` 114 each (same code in every user;
// round 16's compile-only screen had covered operand sides, this is their first LTCG measurement);
// its cross through the existing cross3f into a local 180 (1382 bytes; 0x1ecf50 166, 0xe3910 190, 0xd0080 93, restored). In this
// body: the rotated copy written per component, or as an aggregate initializer from the three fields, 192/192 (1388); the velocity
// rows through the existing vector3f_scale(&movement, scale, &state->velocity) 166 (1382 bytes, the stores are unchanged and the
// rotation recolours), with `state->scale` passed directly 166, on lane 1 r83's single-exit lead (re-measured 114 [68/43]) 167.
// MiniMax D (11-11): no new form, no lower score (114): the first difference is still inside the inlined
// `rotate_direction`, whose definition is in another file, and the moved-away flag spelling that the notes above record
// at 92 needs a flag set in a test, so it is not keepable.
// m3 lane 4 r191 (fast with 0x24590/0x1cd6c0/0x1ecf50, and 0xe3910/0xd0080 for helper forms; control 114, aligned/masked
// 89/55): the six flag statements through bit_vector_set 365 (1404 B); moved_away as `alignment > dot && alignment > 0.99f`
// 96 (1383 B, masked 67: positional; retail tests 0.99 first); a new no-argument tick-step inline getter for the rotation
// rate on this body 144, with sinf/cosf 186, with that moved_away 174. rotate_direction body forms (control 0x1ecf50 MATCH,
// 0xe3910 79, 0xd0080 58): an input copy 190 (every user worse); a named versine 112 (1393 B, 53/40: the turn-block crosses
// and side dots become retail's, the rotation products do not; 0x1ecf50 14); the dot written out 111 (73/57); grouped
// (j + k) + i 109 (1382 B, 105/83; 0x1ecf50 6), {k,i} + j 124, {j,i} + k 117 (0xd0080 38, 0x1ecf50 112); rows grouped
// `v * cos + (p * a - c * s)` 208; a cross aggregate local 180; crosses before projected 154; rows into locals 174; no named
// dot (`dot3f(v, a) * (1.0f - cosine)`) 94 at 1382 B (84/52; 0xd0080 36, but 0x1ecf50 91, 0xe3910 144); on that a named
// versine 128, the dot written out inside the projection 112 (0x1ecf50 MATCH, 0xd0080 44, 0xe3910 144), that grouped
// (j + k) + i 126, crosses first 187, rows into locals 177; rows `v * cos - c * s + p * a` 169, grouped so 171. The four
// rotation products (dot j/k, cross_i) never move.
// Round 178 (m3 lane 5, fast with 0x24590/0x1cd6c0/0x1ecf50; al = aligned differing lines, control 114, al 89; about 80
// forms). The local-count scan that matched 0x1e6360 (n unused locals, n = 0..7, diagnostic): this body 114, 140, 150, 150,
// 139, 163, 166, 144; lane 1's single-store lead (the goal copied into the rotated local, one store at the end) 114 (al 68),
// 123, 133, 133, 122, 164, 167, 144; the lead with moved_away preset false and set in its test 77 (1387 bytes, al 65), 166,
// 163, 163, 165, 170, 170, 145; that with the side dots multiplied new first 75 (al 48), 164, 164, 164, 162, 164, 164, 146.
// Zero is the best count on every structure, a placeholder scores the same wherever it is declared (function top, before
// the forward copy, after the rotation, inside the turn block or the alignment block: 164 / 166), and one more local turns
// the whole rotation, so the count is a global state and not a per-site lever here. Per-site forms on the lead with the
// flag and the new-first product (75): the new side dot as (new_cross, up) 69 (1387 bytes, al 38, the closest body: both
// exits, the flag, the old cross's registers and all but one side-dot product are retail's), the old side dot as
// (old_cross, up) 108 (1391, al 49), both 108, the moved-away dot as (rotated, goal) 75 (same code), with sinf/cosf 87
// (1383). On the 69 form: the cross helper's pointer parameters declared second operand first, at the new cross 69 (same
// code), at the old cross or both 108 (it moves the side dots, not the cross); no scale local 166 (1393); a named axis
// pointer 103 (1383, al 55); a named pointer to the state's forward vector 161 (1382); the moved-away dot named inside the
// 0.99 test 195 (1382), with no scale local to keep the count 188 (1385, al 47); no component local 404 (1421: the flag
// tests change, it is not a count step). Without the flag form (match-only): the lead with the new-first product 106 (al
// 51), plus (new_cross, up) 107 (al 41), (new_cross, up) alone 111; the new-first product and (new_cross, up) on this body
// 107 (al 62). None kept: the gains come from the flag form or from operand orders picked by score, and retail's
// `mulss xmm1, xmm0` multiplies old by new. Left on the 69 form: the rotation's dot j/k and cross_i products (retail
// copies the vector's component and multiplies by the axis from memory), the old cross's two forward.i products (retail
// loads forward.i), the new cross's rotated.k * goal.j, the moved-away dot's term order (retail j, i, k) and the old side
// dot's up.i * old.i. In retail the rotation's operands order as vector j, k, then axis k, j, then vector i, axis i (ours:
// axis k, j, then the vector, then axis i); rotate_direction with its cross rows ahead of the dot gives 154 here at retail's
// length with the first difference at +0x221, but loses matched 0x1ecf50 (160) and raises 0xe3910 and 0x1ff360, so the
// helper stays.
// P440: Plain coordinate-copy loops at goal/turned/initial boundaries, seven subsets then word ordinals: 161/207/215/172/206/206/205/155.
// NOT kept: Native rotation j/k products, side dots and eager output loads remain. Original complete body restored.
// P458: Complete rotation/small-angle outcomes, bool/byte/short/long:
// 144/144/144/144/144/144/144/144. NOT kept: native rotation j/k products, side dots and eager output copies not recovered; original complete body restored.
// Round 177 (m3 lane 6, fast with 0x24590/0x1cd6c0/0x1ecf50): the rotated copy from the `forward` parameter 194 (1395 bytes);
// the rotation axis from the `up` parameter 277 (1396); rotate_direction (body restored) with its dot as dot3f(axis, vector),
// its cross rows axis-first, or its rows projected-first 114 each (same code; 0x1ecf50 MATCH, 0xe3910 79, 0xd0080 58). A
// compile-only copy with rotate_direction pasted into the file reproduces this rotation exactly; in it the state pointer as
// the parameter itself, the crosses before the dot and a named versine do not give retail's dot j/k operand order.
// P468: Plain sampled-movement/output coordinate loops on current shared-rotation
// graph, long/dword/short/byte for then while: 150/150/217/217/150/150/217/217.
// NOT kept: no native rotation-product equality; original complete body and all
// helper/provider definitions and declarations restored.
// P483: Initial input-vector memcpy families for frame/control/ground velocity,
// seven subsets then all with default velocity: 126/126/196/101/114/114/111/112. NOT kept: 101 is
// combination-only (both individual families 126); 111/112 gain only three/two.
// Native rotation products/side dots/output loads remain; full body and headers restored.
// m3 lane 3 r241 (fast with 0x24590/0x1cd6c0/0x1ecf50, which stay MATCH; control 114, register-masked aligned 37; all
// restored): the velocity rows scaled by the `speed_scale` parameter in place of the state's copy 361 (1373 B); the rotation
// angle as `rate * angle` 114 (other code, the rotation still recoloured); the 64 flag tested as `!(word & 2)` without the
// shift-and-bool cast 367 (1356 B); `moved_away` computed before the two crosses 190 (1343 B); the alignment dot from the
// `forward` parameter in place of the state's copy 256 (1395 B). Re-measured (listed): vector3f_scale for the velocity rows
// 166, the alignment as (forward, goal) 116, the rotated copy from the `forward` parameter 194.
// P486: Standard coordinate-range dot reductions at initial/turned/old-side/new-side,
// paired side/initial-turned/all/all-explicit operators: 180/277/258/258/267/288/296/361. NOT kept:
// no native rotation or output-load repair; original full body and includes restored.
// m3 lane 1 r103: reviewed (aligned 89, register-masked 49), no trial run. The first difference is the inlined rotate_direction's
// products (ours loads axis.j/axis.k and multiplies by the vector's registers, retail copies v.j/v.k and multiplies by the axis
// from memory); its body sits in src/unknown_1eb8a0.cpp, where every listed body form loses matched 0x1ecf50 or raises another
// user, and the rest (side dots, flag byte, exits) is the listed commutative-operand and flag group.
// m3 lane 4 r199: reviewed (listing re-read against retail), no code-changing trial found. The first difference (+0x1f3) and the 7-byte gap
// are the inlined rotate_direction's four products (ours loads axis.j/axis.k and multiplies by the vector's registers, 5-byte
// `movss` where retail copies the register with a 3-byte `movaps` and multiplies from memory); its body sits in
// src/unknown_1eb8a0.cpp, an Avoid file again this round. The rest (initial_cross's schedule, the side-dot order, the
// moved-away flag byte, both exits' load-all-then-store copies with ESI as the third register) is the listed group: member
// copy, memcpy (same code), memmove (99, adds calls), the by-value setter, the joined exit and the flag and dot forms above.
// Same code (fast): the five flag statements as `b ? (flags |= 1) : (flags &= ~1);` expressions; the animation test through
// the typed channel fields (`channels[0].graph_tag_index`, `channels[0].animation_id.index`).
// M3 lane 15 r88 (plain, control 114): `c` and `turning` as two nested ifs 114 (same code); initial_cross's j and k rows
// with their products' operands swapped (b first) 114 (identical listing: the compiler orders the operands itself); the
// sampled vector and angle declared at the function top 114; no rotation local (the angle product written in both trig
// calls) 144 (1382 B: the rate is re-read after the sine and the rotation loads all go first); the old cross from the
// `forward` parameter 264 (1391 B).
// P513: Complete animation readiness/exclusion outcomes at the original gate, bool/byte/short/long:
// 144/144/144/144/144/144/144/144. NOT kept: native-length forms regress and miss rotation j/k ownership;
// original initialization, admission, helpers, arithmetic and complete body restored.
// P515: Independent moved-away/angle/turn/snap binary enumerations, positive then complementary:
// 118/144/144/140/118/144/144/140. NOT kept: no native rotation/side/output equality;
// original guard observations, shared rotation, arithmetic and complete body restored.
// M3 lane 11 r105 (fast with 0x1ecf50/0xe3910/0xd0080/0x1ff360/0x24590/0x1cd6c0; control 114, 0x1ecf50 MATCH, 0xe3910 79,
// 0xd0080 58, 0x1ff360 77): rotate_direction's body (src/unknown_1eb8a0.cpp, open this round), all restored: the rows stored
// k, j, i 161 (0x1ecf50 128, 0xe3910 124, 0xd0080 71, 0x1ff360 57); the projection as `(1.0f - cosine) * dot` 114 (same code
// for every user); the rows written scalar-first (`cosine * v`, `sine * cross`) 114 (same code); the vector's components read
// into three locals first 192 (0x1ecf50 231, every user worse); the dot grouped (k + j) + i 109 (0x1ecf50 6, 0xe3910 85,
// 0xd0080 59; the (j + k) + i code).
// P542: Standard contiguous sampled-velocity transforms, real/double and both binders, direct/consumed-sample publication: 216/216/255/255/230/230/268/268.
// NOT kept: all regress, with nonnative extent or enlarged frame. Original whole body and includes restored; rotation j/k, side-dot and eager exit loads remain.
// M3 lane 3 r249 (fast with 0x24590/0x1cd6c0/0x1ecf50, all MATCH unless noted; base 114): the turning exit's flag set before
// the forward copy 107 (1384 B: `or [edi+0x14], 0x20` in memory where retail loads, ors and stores in EBX between the copy's
// loads and stores; a statement order by score, under the keep bar); the existing cross3f in place of the file's identical
// initial_cross 114 (same code); both exits through the existing vector3f_assign 171 (1383 B: SSE loads where retail copies
// through ESI/EDX/EAX). rotate_direction (src/unknown_1eb8a0.cpp, ours): its dot folded into the projection,
// `projected = dot3f(vector, axis) * (1.0f - cosine)`, 94 at retail's 1382 B (first difference still +0x1f3; 0xd0080 58 -> 36)
// but 0x1ecf50 loses its match (91) and 0xe3910 rises 79 -> 144: lead, not kept; the projection after the cross rows 154
// (0x1ecf50 160, as the listed crosses-first form). Both files restored.
// P563: Individual six initial flag fields, then first-five/all-six masked conditional publications:
// 340/351/320/312/304/139/349/363. NOT kept: native rotation j/k products, side-dot residence and eager exit copies remain; original flags and complete body restored.
// P578: Scalar memcpy at movement scale/tick rate/animation graph/animation handle/
// signed animation index/support flags/first and second physics dwords: 205/194/215/213/146/140/114/114.
// NOT kept: no native rotation j/k or eager-output equality; original complete body,
// shared rotation, observations and flag publications restored.
// M3 lane 1 r112 (fast with 0x24590/0x1cd6c0/0x1ecf50/0xe3910/0xd0080/0x1ff360, none moved): lead, kept only with a
// match: `bool moved_away = false; if (alignment > 0.99f && alignment > dot3f(facing_goal, &rotated)) moved_away =
// true;` 94 (plain too, 1387 B: retail's `xor dl, dl` ahead of the 0.99 test); with the up-dots' arguments swapped
// as well 108. Other forms: the second comparison written `dot3f(...) < alignment` 114 (same code); both exit copies
// through memcpy 114 (same code); `dot3f(&old_cross, &state->up) * dot3f(&new_cross, &state->up)` 111 (1393 B, under
// the bar); the alignment as `dot3f(&state->forward, facing_goal)` 116; the moved-away dot as `dot3f(&rotated,
// facing_goal)` 114.
// M3 lane 1 r114 (fast with 0xdc5c0/0x118700 at their baseline): the flags update written before the goal copy at the
// early exit 107 (1384 B: the exits share one tail and the flag becomes a memory `or`, not retail's EBX read-modify-write;
// a statement order by score, under the keep bar); the turn test as nested ifs 114, the crosses declared new first 114,
// `rotated` declared at the movement block's top 114, the moved-away dot's arguments swapped 114 (all same code). The
// first difference is still inside the shared forceinline rotation helper, whose file is held by another lane this round.
// M3 lane 2 r95 (fast with 0x24590/0x1cd6c0/0x1ecf50, all MATCH; control 114; rotate_direction's file is an Avoid file
// again): the forward copy made ahead of the angle guard 137 (1389 B); the angle as `rotation = angle; rotation *= rate;`
// 114 (same code); the state's scale bound as `real const &` for the velocity rows 201 (1373 B); the crosses declared
// new, old 114 (same code); the side product named before the test 140 (1382 B, retail's length). Re-measured (listed):
// the rotation angle computed before the forward copy 125. Retail inlines the same rotate-about-axis helper here as in
// 0xd0080, 0xe3910, 0x1ff360 and 0x297d30, but not in 0x1ecf50, which shares rotate_direction with them in this build.
// M3 lane 3 r256 (fast with 0x1cd6c0, 0x1ecf50, 0x1e5af0, all MATCH; control 114): the rotation through the existing
// rotate_vector_170d70 (0x170d70 listed, inlined) 119 (1389 B: its dot sums k first, the j/k products stay axis-loaded);
// the up input copied per component 320 (1439 B: direct [edi+N] stores, no ECX copy), the facing-goal input per component
// 236 (1382 B), both 394 (1423 B); a `vector3f const *axis = &state->up;` for the rotation only 144 (1397 B). Reading of
// the listing: in the rotation, retail keeps every product with axis.j or axis.k text-ordered (vector copy, axis from
// memory) while ours loads axis.j/axis.k first; the axis.i products and those with vector.i agree in both.
// DH397: Each cross consumed with its side dot, shared or separate storage and three alignment-test placements, then the staged shared cross 229/234/220/229/216/228/236/219.
// NOT kept: Sequentially consuming each cross changes the matching frame and shortens the body well past retail. The separate workspace with the alignment result after both sides is closest at 216. Rotation products, side dots and output scheduling remain. The original body is restored.
// Turned-vector forward and backward range output with initialized, block, forward-range or
// backward-range input scored 110/110/193/193 each. NOT kept: 110 gains four points and
// calls a copy routine where retail loads and stores the three components directly.
// Deep round 410: shared forward sample 226; rotation input point setter 205; rotation input
// memcpy 114; rotation input aggregate 192; angle before forward sample 125; shared axis copy
// 246; small-turn exit 114; rotated heading memcpy 114. NOT kept: the block copies and
// small-turn exit tie at 114. The shared forward and axis values, point setter, aggregate input
// and angle-first setup all regress. The axis-memory rotation products, oriented side products
// and forward-copy scheduling still differ.
// m3 lane 5 r196 (fast with 0x24590/0x1cd6c0/0x1ecf50, all MATCH; control 114): the rotation through the existing header
// rotate function_x84d9e8 (include/axis_rotation.h: the vector's k read into a local first, the dot written out) 111 (1393 B:
// the rotation's four axis-first products are unchanged, the turn block's first cross lines move; 3 points, under the bar);
// on it lane 1's single-store lead 111, the moved-away flag preset false and set in its test 108 (1391 B, a flag form), the
// side crosses through cross3f_staged 112 (1389 B). A private rotate reading only the vector's j and k into locals first
// (diagnostic, to test whether those two ranking ahead of the axis gives retail's copy-first products) 118 (1393 B: the four
// products stay axis-first, v.j/v.k swap XMM5/XMM6). Body unchanged.
// Scale the sampled angle in place with sine only, cosine only, sine then cosine,
// or cosine then sine staged. After the forward copy 186/190/187/191, before it
// 199/202/198/201. NOT kept: frame 0x18 stays, the trig sequence moves away from
// retail and every form shortens to 1364–1366 bytes against 1382.
// Shared up-field pointer 148, shared forward-field pointer 165, both field pointers
// or references 150/150, both at sampling or entry 150/376, pointer or reference
// fields with staged crosses 148/148. NOT kept: native rotation multiplicands
// and final direction copies remain different.
// m3 lane 1 r120 (fast with 0x24590/0x1cd6c0/0x1ecf50, all MATCH; control 114). A compile-only copy with the rotation helper's
// text pasted in reproduces the real floating-point stream but three lines. In it, no-code mentions (`(void)rotated.j;` and
// the like) of the rotated copy's or either cross's components, before the rotation, after it or inside the turn block, turn
// every rotation product (masked count 129 to 210 against 66); mentions of the state's up or forward fields change nothing.
// A 450-form combination screen (exit form, the eight side-dot argument orders, test order, five moved-away spellings,
// float trig, alignment order, cross helper per cross, cross order) is lowest with the old cross through cross3f_staged and
// the side dots as (up, old) * (new, up) or (new, up) * (old, up); in the real build those give: staged old cross with
// (up, old) * (new, up) 112 (1393 B), on the single-store exit 112, with the preset flag too 109 (1391 B); (new, up) *
// (old, up) with the staged old cross, single-store exit and preset flag 109, on this body 112; the staged old cross alone
// 112 (1389 B); staged old cross, (up, old) * (new, up) and the preset flag 109. Body unchanged.
// Named side projections before moved-away 170, with one direction store 171, or after
// moved-away with one direction store 133. Shared axis rotate with projections after each cross 216,
// before moved-away 170, after moved-away 150, with one direction store 111, or with named projections
// and one direction store 133. NOT kept: the 111 form gains three and grows to 1393 bytes.
// The axis-memory products and side/exit schedules still differ.
// Round 187 (m3 lane 8, fast with 0x1ecf50, MATCH each time; control 114): a dead-local count scan extended past round
// 178's 0-7 (diagnostic): 8-30 dead locals give 112 (8), 116, 139, 139, 150, 163, 139 (1393 B), 145 (1397 B), 112 (16), 194,
// 150, 139, 150, 166, 140, 145, 114 (24), 139 (26), 150 (28), 140 (30): period 8, never below 112, and the first difference
// stays at the rotation's first product in every state, so the rotation is not a symbol-count state here. Forms: the
// rotated copy from the `forward` parameter 194 (1395 B); the snap exit copying the stored goal (`state->facing_goal`)
// 172 (1399 B); the side dots over the `up` parameter 201 (1369 B); the alignment dot and the old cross over the
// `forward` parameter 257 (1395 B); the velocity scale read from `speed_scale` 366 (1365 B).
// M3 lane 15 r102 (fast with 0x24590/0x1cd6c0/0x1ecf50, all MATCH; control 114): the velocity rows as `scale * movement.x`
// 114 (same code); the rotation angle computed before the forward copy 125 (1388 B); the angle product written into both
// trig calls 144 (1382 B: every rotation product turns load-first); the snap exit with `flags |= 32` ahead of the goal
// copy 107 (1384 B: the gain is the shorter `or [mem], 0x20`, not retail's register update; an order picked by score, not
// kept); the goal copied through a named local first 140 (1382 B: the copy folds back to the interleaved form, but the
// extra local turns the rotation). Retail's exits load all three dwords (ESI/EDX/EAX) and the flags (EBX) before storing,
// in both exits; no spelling here gives the three-register copy.
// M3 lane 16 r140 (fast with 0x24590/0x1cd6c0/0x1ecf50, all MATCH; control 114). Dead-local scans (diagnostic, removed),
// K unused `long` locals at the top, K = 0..31: 114 140 150 150 139 163 166 144 | 112 116 139 139 150 163 139 145 | 112 194 150
// 139 150 166 140 145 | 114 114 139 150 150 166 140 145 (period 8; the first difference stays at +0x1f3 for every K but 17);
// with the rotation through include/axis_rotation.h's helper (111 at K = 0, as listed), K = 1..15: 151 150 150 150 163 166
// 147 112 113 150 139 150 163 139 145. No symbol count gives retail's copy-the-vector, axis-from-memory products, so they are
// not a numbering state here. The axis passed as the `up` parameter instead of the state's copy: rotate_direction 277
// (1396 B), the header helper 292 (1398 B). Body unchanged.
// M3 lane 16 r142 (fast with 0x24590/0x1cd6c0/0x1ecf50/0x1e5af0, all MATCH; control 114): the velocity rows through the
// existing vector3f_scale (normalize3d.h) 166 at retail's 1382 B (the velocity block stays retail's; the rotation's
// products change order: the inlined parameters move the product canonicalisation), with the `scale` local kept 166;
// diagnostic, K = 1..16 dead initialised locals on that form: 150 145 122 149 139 150 139 163 166 144 112 116 139 150 150
// 163 (first difference +0x1f3 for every K, never retail's copy-first products); that form with include/axis_rotation.h's
// helper for the rotation 163; that form with round 112's preset-false moved-away flag 162 (1375 B).
// M3 lane 16 r150 (fast with 0x24590/0x1cd6c0/0x1ecf50/0x1e5af0, all MATCH; control 114, aligned 89, register-masked 75).
// Diagnostics on a private copy of the rotate (the shared one sits in an Avoid file this round; a copy stands only with
// a match): the axis read into three locals first 253 (1437 B: the axis then lives in registers, so retail's per-use
// [ebp+N] reads are not locals); the vector read into three locals first 192 (1397 B); the three crosses ahead of the
// dot 187 (1373 B); the rows stored k and j through locals after i 178 (1392 B); every product written axis first (and
// cosine, axis and sine first in the rows) 112 (1389 B, aligned 88: the rotation lines unchanged, one turn-block cross
// line moves; two points from a copy, not kept). Reading of the listing: by product, retail loads v.i first only
// against a.i, and the axis first against v.i, while it loads v.j and v.k first against every axis component; ours
// lets v.j and v.k outrank a.j and a.k (the axis is then loaded first against them).
// M3 lane 2 r110 (fast with 0x1ecf50/0x24590/0x1cd6c0, all MATCH; control 114): `moved_away` as `(a && b) ? true : false` 114
// and as `alignment > 0.99f ? alignment > dot : false` 114 (same code); named `sine` then `cosine` float locals for the
// rotation 150 at retail's 1382 B (every rotation product turns axis-loaded-first, the dot's i term too), `cosine` then `sine`
// 154, with the nested ternary 150; the rotated copy's alignment dot in a named local ahead of the test 140 (1382 B). Reading of
// the nine rotation products: retail multiplies the copied vector component by the axis from memory everywhere except the
// vector's i against the axis' j and k, where it loads the axis; ours loads the axis first whenever its component is j or k.
// Body unchanged.
// M3 lane 2 r114 (fast with 0x1eb640; control 114): a same-file copy of the rotation helper, so it is inlined at compile
// time instead of at link time (diagnostic) 114 (same code: the inlining stage does not place the rotation products);
// the rotated vector renamed turned / direction / new_forward / a_rotated 114 each (same code); one vector for the
// sampled movement and the rotated forward (on the rotate_direction body) 176 (1385 B: the axis loads are hoisted even
// further, so retail's memory operands do not come from the vector being address-exposed); no `animation` cast local
// (cast at each use, a symbol-count diagnostic in the direction the dead-local scan never took) 145 (1397 B); no
// `state` cast local 145 (1397 B).
// M3 lane 14 r126 (fast with 0x24590, 0x1cd6c0, 0x1ecf50 and 0x1e5af0, all MATCH; control 114 at 1389 B, aligned [exact,
// stack masked, registers masked] 89/88/55; body unchanged; rotate_direction's file is held again this round). Reading
// of the two exits: the copies at the function's entry are interleaved in retail too (`state->control = *control` and
// the rest), so the exits' load-all-then-store through ESI/EDX/EAX is another source form, and it is the same three
// registers at both exits: one vector local set in each path and stored once, which the compiler then duplicates into
// both. Forms: a direction local set from the rotated vector after the rotation, overwritten with the goal in the snap
// path (no early return), one store at the end 180 (1388 B, 152/149/115: the snap exit loads all three before storing,
// with the flag update between, but the copy from the rotated vector is read early and stays live across the turn test);
// that with the flag update ahead of the goal copy 166 (1383 B); the direction set in the snap path with a `snapped`
// flag and from the rotated vector under `if (!snapped)` 145 at retail's 1382 B (153/155/115: both exits are then
// retail's but for the i and j registers, ESI and EDX the other way round, yet the two new locals turn every rotation
// product); the snap exit through a goal copy with the flag update between the copy and the store 134 at 1382 B
// (142/143/111); both exits through an inline setter taking the vector by value, by const value and by const reference
// 114 each (same code: the parameter folds away); the whole turn test in an inline helper returning the vector by value
// 580 (it stays out of line, 988 B here), forced inline 199 at 1382 B (first difference +0x2). With lane 1's preset
// moved-away flag: on the by-value setter 94 (the lead's own code), on the direction local 176, on the goal copy 244
// (1431 B). 1 to 7 unused (never referenced) locals on the flag form 145 each (dropped before they count). Nothing kept.
// M3 lane 12 r160 (fast with 0x1eb640; control 114): 0-7 initialised unused locals 114/140/150/150/139/163/166/144
// (1-6 give 1382 bytes; unlike never-referenced ones they count), but the four axis-by-vector products of the inlined
// rotation keep this build's operand sides at every count; the angle scaled in place without the rotation local 186
// (1365 bytes); the velocity scale read at each use 206 (1395 bytes); the axis copied into a local vector 230 (1406
// bytes); `angle` declared before `movement` 114 (same code). Still BLOCKED-BY the rotation helper in src/unknown_1eb8a0.cpp.
// Calculate sine, cosine, sine then cosine, or cosine then sine before copying
// forward: 125/136/163/166. The same with the shared axis-rotation helper:
// 122/133/163/166. Two early trig results reach 1382 bytes at higher scores.
// M3 lane 2 r118 (fast with 0x24590/0x1cd6c0/0x1ecf50/0x1e5af0, all MATCH; control 114; the first difference is still in the
// rotation helper, whose file is another lane's this round): initial_cross's j row as `b->i * a->k - a->i * b->k`,
// `b->i * a->k - b->k * a->i` and `a->k * b->i - b->k * a->i` 114 each (same code: the product operands are
// canonicalised); both crosses through the existing cross3f 114 (same code); a second pointer name for the facing goal
// used by the snap copy 140 at retail's 1382 B (the snap exit shortens, every rotation product turns); `rotated`
// declared as the function's first local and assigned in place 114; the movement, angle and rotated locals all
// declared at the function top 114 (same code).
// Calculate sine, cosine, sine then cosine, or cosine then sine before copying
// forward: 125/136/163/166. The same with the shared axis-rotation helper:
// 122/133/163/166. Two early trig results reach 1382 bytes at higher scores.
// M3 lane 6 r217 (fast with 0x24590/0x1cd6c0/0x1ecf50/0x1e5af0, all MATCH; control 114 at 1389 B, aligned 61, masked 36):
// the side dots from the `up` parameter 201 (1369 B); the alignment dot and old cross from the `forward` parameter 257 (1395 B,
// masked 33); a named pointer to the state's forward for the copy, both turn reads and both exits 165 (1382 B); the velocity
// scale from the `speed_scale` parameter 366 (1365 B); the velocity copied from the movement and scaled in place 213 (1390 B).
// Body unchanged.
// M3 lane 11 r141 (fast with 0x24590/0x1cd6c0/0x1ecf50/0x1e5af0, all MATCH; control 114 at 1389 B, aligned [exact, stack
// masked, registers masked] 61/59/35; body unchanged; the rotation helper's file is another lane's again). Re-measured on
// today's tree: the goal copied into the rotated local with one store at the end (no early return) 114 (47/47/29: both
// exits are then retail's load-all-then-store form; a tie); that with the moved-away flag preset false and set in its
// test 77 at 1387 B (45/45/27); the preset flag alone 94 (59/57/33). New: the flag preset false and assigned the second
// comparison under `if (alignment > 0.99f)` 117 at 1391 B with or without the single store (the false arm keeps its own
// `xor dl, dl`, so it is not retail's preset). Reading of the 77 form by product: in the rotation retail loads the vector's
// j and k first against every axis component and the axis' j and k first against the vector's i; in the old cross it
// loads the state's forward i first against both goal components where this build loads the goal first (the forward's k
// and j agree); the new cross and the side dots then differ only in the registers that follow. The same component of
// the state's forward is the odd one in both places, so the order is a ranking of the operands, not of the helpers'
// written sides (which earlier rounds swapped without effect).
// M3 lane 7 r205 (H2M fast with 0x1eb640 and 0x1e5af0, 0x1e5af0 MATCH each time; control 114 at 1389 B): the component
// pointer computed just before the 64 flag test, after the five flag statements 398 (1415 B); the turn block reading the
// state's copy of the goal for the alignment dot, both crosses, the moved-away dot and the snap copy 293 (1435 B); the
// rotation done in place on the state's forward with the turn block reading the old forward from the `forward` parameter
// (no rotated copy, no final store) 256 (1351 B), the same through include/axis_rotation.h's helper 253 (1354 B); the
// rotated forward stored right after the rotation, the turn block reading the old forward from the parameter and the snap
// overwriting it with no early return 268 (1383 B). Re-measured (listed): the 64 flag as `!(word & 2)` 367 (1356 B); the
// velocity scale read at each use 206 (1395 B). Body unchanged; the rotation products still follow the helper in
// src/unknown_1eb8a0.cpp (another lane's file this round).
// M3 lane 7 r207 (h2m fast with 0x1eb640, MATCH; control 114): re-measured on this tree the moved-away flag preset
// false and set in its test 94 (1387 B), the two cross calls swapped 124 (1382 B), lane 1 r83's combination 75 (1387
// B) and the turned copy from the forward parameter 194; new: the flag form with the crosses swapped 111 (1382 B); lane
// 1 r83's combination with the crosses swapped 78 (1382 B: left are the movement vector's home, which retail shares
// with the turned copy, and the rotation helper's product sides); the rotation axis from the up parameter 277 (1396
// B). The first difference is still inside the rotation helper (src/unknown_1eb8a0.cpp, locked this round).
// M3 lane 11 r149 (H2M_FAST with 0x1eb640 and 0x1e5af0, both MATCH; control 114): the snap exit through a goal copy
// (`vector3f goal = *facing_goal;` then the store and the flag) 140 (1382 B); the flag update ahead of the snap copy
// 107 (1384 B: our flag update is then `or [edi+0x14], 0x20`, retail loads, ors and stores it between the goal's loads
// and stores; a statement order picked by score, under the bar); the moved-away dot as `dot3f(&rotated, facing_goal)`
// 114 (same code); a named pointer to the state's forward for the alignment dot and the old cross 165 (1382 B); the old
// side dot named ahead of the test 140 (1382 B); the snap exit through the existing vector3f_assign 122 (1397 B), both
// exits through it 171 (1383 B). Body unchanged; the first difference is still inside rotate_direction
// (src/unknown_1eb8a0.cpp, another lane's file this round).
// M3 lane 15 r128 (plain checks with 0x1ecf50/0x26e090 MATCH and 0xe3910 79, 0xd0080 58, 0x1eb8a0 603 unchanged; control 114):
// ours already sums the rotation's dot j, k, then i as retail; only the operand side of the four products of the vector's
// j/k with the axis's j/k differs. The shared rotation helper's dot written out `v.j*a.j + v.k*a.k + v.i*a.i` 111 (1393 B,
// products unchanged), written axis-first 111 (same code); its cross terms computed j, k, i 114 and its rows projection
// term first 114 (same code); the rotated copy renamed 114 (same code). Helper and body restored.
// M3 lane 15 r135 (the coordinator's rotation-family screen, h2m fast): the rotation through include/axis_rotation.h's helper in place of rotate_direction 111 (1393 B; plain
// check agrees, every matched function of the file unchanged). KEPT as the shared spelling (count lowered).
// M3 lane 14 r148 (fast; control 111): one redundant paren pair around a float expression (a velocity row, the rotation
// angle product, the small-angle test) 109/110 at retail's 1382 B, two pairs 122/123 (1389 B), three 189/190 (1362 B);
// around a bare identifier or the trig arguments 111 (no change): a period-4 shift of the later code, the rotation's
// four products never move (steering, under the bar, not kept); the velocity rows reading `state->scale` at each use
// 194 (1391 B), with one paren pair 197 (1382 B); the axis through a `vector3f const &` to `state->up` 111 (same code).
// M3 lane 3 r302 (H2M_FAST with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B, aligned exact/register-
// masked 73/57). Same code (111 each): the rotation angle written `g_510c54->rate * angle`; `angle` declared ahead of
// `movement`; the two cross vectors declared new-first. Lane 11 r141's single store re-measured on this base (the goal
// copied into `rotated` under the side test, the flag set there, no early return, the one `state->forward = rotated;`
// store) 111 at 1393 B but aligned 52/45 (both exits retail's load-all-then-store; a positional tie, not kept); with the
// moved-away flag preset false and set by its `if` 108 at 1391 B, aligned 49/42 (match-only flag form); on that, the
// side-dot product's operands swapped 108 (same code), the two cross calls swapped 94 at 1382 B but aligned 99/76
// (positional only). Left on the 108 form: the rotation helper's four products (axis component loaded first where
// retail copies the vector's register), the old cross's two products and the side dots' evaluation order. Body unchanged.
// M3 lane 5 r242 (control 111 at 1393 B; A = instructions left unpaired after aligning the two listings, 76 at the
// control; body unchanged). How the product sides are chosen: the operands of each float product are sorted by a rank,
// equal ranks keeping their written order. In this build the axis' j and k reads (memory through the state pointer)
// rank above every local, the rotated copy's three components, the projection and the two cross terms rank as locals
// below them, and the axis' i read ranks below all of those; retail's sides need the copy's j and k at or above the
// axis' j and k with the copy's i and the projection still under them, so retail's j and k do not rank as plain locals
// of this function. Forms: one local for the movement vector and the rotated copy (retail's two share one home) 178
// (A 205: the copy's components still rank as locals and every axis read is loaded first). Diagnostics on a file-local
// copy of the rotation helper, each reverted at once: only the i component named 152 (A 187); no component named 112
// (A 105); j and k named 118 (A 84); all three named 192 (A 185). None turns the four products of the copy's j and k
// with the axis' j and k.
// M3 lane 16 r185 (H2M_FAST with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B, aligned 73, register-
// masked 57). Rank reading of the rotation's products: the axis' j and k reads rank as loads through one symbol
// (0x14008), the rotated copy's k, j and i as temporaries just under it (0x11fe0, 0x11fa0, 0x11ee0) and the axis' i
// read lowest (0x10008); retail forms the four j/k products in copies of the vector's registers, so there the copy's j
// and k rank above the axis reads and its i below them: with the axis symbol one step lower (0x12008) the three
// temporaries would have to sit four to nine entries later. Re-measured: the moved-away flag preset false and set by
// its `if` 108 (1391 B, aligned 70/54); the single store (goal copied into the rotated vector, no early return) 111
// (aligned 52/45); both 108 (aligned 49/42: both exits are retail's, the four rotation products, three cross
// products and the order of the two side dots are left). New, on the two together: the six flag updates through a
// file-local inline setter taking the flags' address and a mask 354 (1398 B), taking the state and a bit number 267
// (retail's 1382 B, aligned 145), the first five only 346 (1374 B); the setter on main's body 361 (1400 B); the axis as
// a named pointer local for the rotation and both side dots 145 (1395 B), for the rotation only and declared ahead of
// the copy 163 (retail's 1382 B, aligned 143); the `up` parameter as the rotation's axis 356 (1385 B), for the side
// dots too 373 (1361 B). Body unchanged.
// Positive/complementary combined turn admission before sampling 336/336, before velocity
// publication 208/208, before the angle gate 204/204, and before the forward copy 193/193.
// The rotation multiplicands, side products and final direction copies still differ.
// M3 lane 5 r245 (h2m fast with 0x1e5af0 and 0x1eb640, both MATCH; control 111 at 1393 B, sequence-aligned 73 rows
// exact, 57 with registers masked; body unchanged): the velocity scale from the speed parameter instead of the stored
// field 365 (1369 B); the rotation axis copied by value into a local 248 (1422 B); the six flag bits built in a local
// word and stored once 397 (1326 B); `angle` declared ahead of `movement` 111 (same code); the rotation angle computed
// ahead of the forward copy 122.
// M3 lane 7 r234 (fast screen with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B). Operand-rank
// reading of the rotation: the axis' j and k loads rank above the copy's j and k (retail's sides need them between the
// copy's j/k and its i); the rank follows the pointer the loads go through, not declarations (the movement, angle and
// cross declarations moved: same ranks). Forms: no `component` local (the flag test reads the component's word
// directly) 401 (1419 B); a `vector3f *velocity` pointer for the three velocity rows 151 (1382 B); the rotation's axis
// as `&((s_physics_initial_state *)output)->up` 109 (1382 B: the axis loads rank higher still, the four products
// unchanged; a second spelling of the state pointer, under the bar); the rotation in place on the state's forward with
// a `previous` copy for the turn block (no final store) 222 (1389 B); initial_cross's rows in k, i, j order 115.
// M3 lane 13 r165 (h2m fast with 0x1e5af0 MATCH; control 111 at 1393 B). The shared rotation helper taking its axis
// and vector parameters into locals first (as unknown_18c250.cpp's rotation does), axis first 140 at retail's 1382 B
// (aligned worse) with 0x1ff360, 0x2551f0 and 0x26d570 lost, vector first 183 (1369 B) with the same three lost; the
// turn test as `turning && c` 113; the two cross vectors declared ahead of the alignment dot 111 and the alignment test
// as `0.5f < alignment` 111 (same code each). Body unchanged.
// Traversing the two headings after the alignment test, paired cross vectors with the original/staged cross gave 195/193,
// and paired signed sides gave 220/220. Using the same headings for alignment gave 195/197 and 222/222.
// The cross pair reached 1382 bytes with a 0x24 frame. The side pair used 0xc. Retail reserves 0x18.
// M3 lane 4 r282 (H2M_FAST with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B; body unchanged). Diagnostic
// grid, unused initialised longs at the top (0 to 7) against redundant paren pairs on the velocity rows (0 to 3): 111/109/122/189
// with no locals, 147 to 194 elsewhere (1362 to 1393 B); in no cell does any of the rotation's four j/k products become
// retail's register-copy form, so those products follow neither phase. Diagnostic on a file-local copy of the rotation
// helper with only the vector's j named (the one naming lane 5 r242 did not measure) 118, products unchanged. Forms: the
// six flag updates through the existing bit_vector_set 361 (1400 B); the component's bit test through the existing
// bit_vector_test 111; the velocity rows spelled `scale * movement.i` 111; `scale` as `real const` 111; the trig calls
// through the float overloads without the `(real)` casts 111 (same code each).
// M3 lane 14 r181 (fast screen with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B, aligned 73): the turn
// angle written rate first 111 (same code); the sine and cosine named ahead of the rotation call 150 (retail's 1382 B,
// aligned 163); the rotated copy taken from the forward parameter instead of the stored forward 191 (1399 B); the angle
// test as `fabs(angle) >= 0.0001f` 211 (1395 B); the alignment dot with the forward first 113. Body unchanged.
// M3 lane 5 r273 (fast screen with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B). Rank reading of the
// rotation (unchanged): the axis' j and k loads rank 0x14008, the copy's k, j, i 0x11fe0, 0x11fa0, 0x11ee0, the axis' i
// 0x10008; the side cross needs the forward's i (offset 0, lowest here) above the goal's j and k. Forms: the component
// through the existing havok_component_get with its flag word typed 111 (same code); the same with the bitfield member
// 336 (1391 B); the animation test through a channel pointer (`&animation->channels[0]`, as the animation-access file
// spells it) 151 at retail's 1382 B (the rotation rescheduled, products unchanged); both 151; the animation state
// parameter typed as the state record (no cast local; the two callers' declarations to match) 145. Body unchanged.
// M3 lane 15 r173 (fast screen with 0x1e5af0, MATCH; control 111 at 1393 B). The rotation's j and k products need the
// copy's components ranked above the axis loads (0x14008); the copy's ranks follow its symbol numbers, so they need
// about 260 more symbols ahead of the rotation: diagnostic only, 300 unused locals at the top give retail's copy-first
// j/k products and 1382 B (179: the i product and the frame cells then move), 150 give 140, 500 give 177. Forms: a dead
// read of a global at the top (g_4e0300, g_510c54 or g_4687a4) 111 (same code); the up parameter as the rotation's axis
// 292 (1398 B); `state->up` copied ahead of `state->forward` 119; the sine named ahead of the call 111. Body unchanged.
// M3 lane 4 r297 (H2M_FAST with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B): the side dots through the
// `up` parameter (the rotation keeping the state's copy) 201 (1369 B, frame 0x24); the state's scale read ahead of the
// sample call 373 (1400 B); the rotated copy declared, then assigned 111; the two crosses declared one by one at their
// calls 111 (same code each); the component pointer declared at its one use 403 (1419 B). Body unchanged.
// M3 lane 4 r300 (H2M_FAST with 0x1e5af0, MATCH each run; control 111 at 1393 B). Rank reading unchanged: the axis' j
// and k loads 0x14008, the copy's i, j, k 0x11ee0, 0x11fa0, 0x11fe0; retail needs the copy's j and k some 260 to 265
// symbols later with its i still under the axis. Forms: the rotation and goal test in a file-local `__forceinline`
// helper 167 (retail's 1382 B; every rotation product then loads the axis first, the copy's i numbered above its j and
// k); the state set-up (every statement ahead of the animation test) in such a helper 185 (1390 B); the shared
// include/axis_rotation.h helper in the classic shape (no k capture, axis-first dot, cosine-first rows) 112 (1389 B,
// and matched 0x2551f0, 0x1ff360 and 0x26d570 lost); the six flag updates as set-or-clear conditional expressions 111
// (same code); the goal test as a `__forceinline` predicate with the snap and the rotated store in one if/else 211
// (1371 B). Diagnostic: 255 to 270 unused initialised locals at the top 147 to 192 (1360 to 1393 B). Body unchanged.
// M3 lane 8 r272 (H2M_FAST with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B). The moved-away flag as a
// conditional expression (`alignment > 0.99f ? alignment > dot3f(...) : false`) 111 (same code: no preset false); that
// with the single store (goal copied into the rotated vector, no early return) 111; the single store alone re-measured
// 111. Lane 3 r302's preset-flag single-store form re-measured 108 at 1391 B (aligned 49: both exits and the flag's
// preset are retail's; left the moved-away dot's association, the side dots' order and the rotation's four products);
// on it the moved-away dot written rotated-first 108 (same code). Body unchanged.
// M3 lane 4 r305 (fast screen with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B). What sets the
// rotation's product sides, read from the reassociation ranks (the same in the reduced and the full image): a
// local's rank is the low 16 bits of where its symbol record sits, and the records come in blocks of 32 with other
// allocations between the blocks. Block 0 holds the 26 parameters, state, animation, component and angle; the 33rd
// symbol (scale) opens block 1 at 0x1c00 and the 65th opens block 2 at 0x3800. The rotated copy's i is numbered
// when its address is first bound (55th here), its j and k later (61st and 63rd), all three in block 1 and under
// the axis' j and k loads (0x4008). Retail's sides need j and k in a block above 0x4008 with i and the projection
// below it, and the axis pointer's symbol at a multiple of 8 (its offset-0 load ranks by that number's low three
// bits). Diagnostics, never kept: 3 unused initialised locals, one of them with a 24-term integer initialiser, put
// j and k at 0x4800 and 0x4840 and turn the dot's two products to retail's copy-first form (the dead expression
// moves the blocks, not the node levels); 8 such locals with a 32-term initialiser give retail's side in every
// rotation product and in the new cross's k * goal.j at retail's 1382 B (142: the XMM numbers of the copy's j and k
// and the old cross's two forward.i products are still not retail's); 8, 38, 39, 40 and 104 plain unused locals
// 112/163/147/114/112; 8 locals against 0 to 32 terms 112/112/122 six times/142; the same on both crosses staged
// 114, 122 six times, 169/169/166/166/166 (2 to 46 terms). Forms: the component through the existing
// havok_component_get with bit_vector_test for its bit 111, with the crosses through cross3f 111, with the typed
// channel fields as well 111 (same code and the same ranks: getters without locals add no symbols); the component's
// bit through the bitfield member 336 (1391 B); both crosses through cross3f_staged 112 (1389 B: its three locals
// per call push the copy's j and k into block 2, at 0x3460 and 0x34a0, three blocks short of 0x4008). Body unchanged.
// M3 lane 13 r195 (fast screen with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B, aligned 73). Rank reading
// unchanged (the axis' j and k loads 0x14008 over the copy's k, j, i at 0x11fe0, 0x11fa0, 0x11ee0; the axis' i and the
// old cross's forward.i are offset-0 loads at 0x10008, under the goal's j and k loads). Forms: a `vector3f const *`
// local to the state's forward for the alignment dot and the old cross, with 0 to 7 unused initialised longs ahead of it
// (a diagnostic sweep of that pointer's symbol phase) 165/152/142/152/141/152 at retail's 1382 B, then 148 (1397 B) and
// 118 (1389 B), aligned 94 to 171: the rotation is rescheduled and no phase loads forward.i first with the rest as it
// was; that pointer for the old cross only 163 (1382 B); a `vector3f const *` local to the state's up for the two side
// dots, the same sweep, 209/209/210/208/192/216/206/190 (1363 to 1371 B, the frame changes at +0x2); the moved-away
// flag computed between the two crosses 191 (1359 B). Re-measured: the new cross first 124, the flag ahead of both
// crosses 190. Body unchanged.
// M3 lane 4 r308 (H2M_FAST with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B): the rotated copy taken
// from the `forward` parameter 191 (1399 B, first +0x122); the rotation angle written `rate * angle` 111 (same code); the
// snap exit's flag update ahead of the goal copy 95 (1388 B: positional only, the flags become one `or [mem], 0x20` where
// retail loads, ors and stores them, and a statement order picked by score is match-only); the velocity rows reading
// `state->scale` at each use, no scale local, 194 (1391 B); the two side dots named ahead of their product 150 (1382 B).
// Body unchanged.
// M3 lane GD r7 (fast with 0x1e5af0 and 0x1eb640, both MATCH; control 111 at 1393 B, fr 0x18, +0x1f3, al 68, mk 141):
// vector3f_scale for velocity with scale local or state->scale 163/163 (1382 B, al 163, mk 170), with speed_scale 361
// (+0x20); moved_away first in || 98 (1383 B, al 73, mk 145: drops dl flag and branches early, positional only, not
// kept); !(side_prod > 0.0f) 112; cross-first side dots 111, swapped side-dot factors 111, both 111, 0.0f >= side_prod
// 111, dot3f(&rotated, facing_goal) < alignment 111 (same code each); forward/rotated-first crosses 133 (1390 B);
// !(fabsf(angle) < 0.0001f) 194 (1362 B); single-exit rotated = *facing_goal + swapped side dots 111 (al 52, mk 131),
// plus preset moved_away and `<` 108 (al 49, mk 116). Body unchanged.
// M3 lane 6 r292 (fast screen with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B). Rank reading, added to
// the earlier ones: a load at offset 0 through a pointer ranks by its pointer's symbol number modulo 8 (the goal
// parameter, number 4, gives 0x8008; the rotation's axis, number 48, gives 0x0008), and the rotated copy's i, j and k
// are temporaries the optimiser makes (0x1ee0, 0x1fa0, 0x1fe0, the last three it makes in block 1), so only earlier
// first uses renumber them. Six forms, all 111 with the same code, so a local is numbered where it is first used, not
// where it is declared: the moved-away flag declared at the function's top; the two crosses declared there; the
// movement vector and its angle declared there; the movement, angle and flag; all of them; the crosses ahead of the
// movement and angle. Body unchanged.
// M3 lane 4 r311 (fast screen with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B, aligned 73, masked 57):
// a `vector3f *` to the state's up named at its copy and used as the rotation's axis and in both side dots 203 (1353 B);
// that pointer for the rotation's axis only 187 (1366 B); the velocity scale local read from `speed_scale` 365 (1369 B,
// first +0x20); the rotation angle computed ahead of the rotated copy 122 (1392 B). Re-measured: the guard as
// `fabs(angle) >= 0.0001f` 211 (1395 B); the velocity rows `scale * movement.x` 111 (same code). Body unchanged.
// M3 lane GB r75 (fast with 0x1e5bb0, plus 0x1eb640/0x146320/0x10db60 when testing cross-TU helpers, all MATCH; control
// 111 at 1393/1382 B, +0x1f3, ins 366/364, al 110, mk 57; 270+ trials, body unchanged): single-store exit + preset
// `moved_away` (match-only) with `old_cross` through existing `cross3f_staged` 109 (1391 B, al 60, mk 25: all 18 side-dot
// and 28 exit instructions match retail byte-for-byte; without preset 112, al 63, mk 28; held as a patch); both crosses
// through `cross3f_staged` + single-exit + preset 82 (1387 B, 364/364 ins, al 95, mk 39; with existing `rotate_vector_170d70`
// 84, al 108, mk 36, all 6 `old_cross` products exact; held as a patch); inline flag methods on `s_physics_initial_state`
// (5x `set_flag` + `set_bit`/`clear_bit` for bit 6, avoiding sub-struct `lea`) + inline channel/tick helpers + single-exit
// + preset 77 with `function_x84d9e8`/`rotate_direction` (1387 B, 364/364 ins, al 102, mk 40; without preset 114, mk 43;
// held as a patch), 84 with `rotate_vector_170d70` (mk 36, `old_cross` exact); with `set_flag_inv(6, ...)` 104 at exact
// 1382 B and first diff +0x2a6 (193 prefix insns exact; with `rotate_vector_170d70` 111 at +0x2a0); with 6x `set_flag`
// flips all 8 rotation j/k products to copy-first (`rjk=8/0`, `rkgj=2`) with no dead code, as do 1/3/5 `set_flag` + channel
// or tick helpers or `__forceinline` zero-angle + channel + tick (321/191-198: `rotated.{i,j,k}` move together across
// 0x4008, never splitting i from j/k to hit retail's 4/4). Existing `channel_valid` (from unit_animation_access.cpp) +
// single-exit 92 at 1380+2 B (not kept: positional only, al 112 and mk 71 worse than control 110/57, alignment dot and
// `new_cross.k` spill regress, adds cross-TU fast caveat); existing `rotate_vector_146320` 111 (base), 108 (+ single-exit +
// preset); `c_flags` sub-struct / ref-taking setter 303-346 (+0x3c, breaks bit 0 fold); ternary-assign flags 344-348;
// direct member rows for crosses/moved-away 178-403; closing inline helpers taking `state` (`turn_cross`/`turn_check`/
// `turn_full`/`apply_anim_rot`/`apply_anim_mov`) 536-1186 plain inline (no inline), 163-171 `__forceinline` (`ri=0/4`);
// typed `state`/`animation` parameters 139-145 (`ri=0/4`); register-param permutations 108 (same code) or 369-395 (+0x0/
// +0x20 if a reg param moves onto stack); TU function reorder 111 (same code). Body unchanged.
// M3 lane 2 r201 (H2M_FAST with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B): the moved-away flag
// preset false and assigned its dot test inside `if (alignment > 0.99f)` 115 (1395 B), with the single store (goal
// copied into the rotated vector, no early return) 115; the moved-away test written into the side test's condition (no
// flag local) 170 (1363 B), with the single store 170, with its dot as (rotated, goal) 170; the single store with both
// crosses through the existing cross3f_staged 112 (1389 B), with the old cross only through it 112 (1393 B), with the
// new cross only 111, with both through cross3f 111. Body unchanged.
// M3 lane 2 r203 (H2M_FAST with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B, aligned 73). Reading: the
// four rotation products that differ are the ones with the axis' j or k load (the dot's j and k and cross_i's two);
// retail multiplies the copied vector component by the axis from memory there, ours loads the axis first; the
// products against the axis' i load already agree. On main's body: the existing rotate_vector_170d70 for the rotation
// 119 (1389 B, aligned 94), with both crosses through cross3f 119, through cross3f_staged 121, with the single store
// (goal copied into the rotated vector, no early return) 119 (aligned 73); the existing rotate_direction declared here
// 114 (1389 B, aligned 89). Body unchanged.
// M3 lane GD r17 (26 fast trials with 0x1e5af0, 0x1eb640 and 0x1e6360, all MATCH each run; control 111 at 1393/1382 B,
// +0x1f3, ins 366/364, al 73, mk 57): typed physics header struct 151 (1382 B); flags without redundant `else &= ~`
// 386 (1338 B; with `cross3f_staged` + single-store exit 392); local `dword flags` 406 (1320 B); bit-6 plain `& 2` mask
// 363 / `== 0` 336; nested `if (!landing)` anim guard 263; in-place `movement` scaling + copy to `state->velocity` 204
// (with `cross3f_staged` + single-exit 195 at 1382 B, +0x23f; with `rotate_vector_170d70` 192); swapped `alignment`
// dot / both dots 113/113; `basis_dot_xzy` side dots 112 (al 69, mk 51), all dots 130 (1372 B); nested `if (c) { if
// (turning) }` + `cross3f_staged` + single-exit 112 (1389 B, al 67, mk 42, same as `cross3f_staged` + single-exit 112).
// Float trig ablation lead (NOT kept: every component alone ties or regresses, and al/mk do not beat control):
// `sinf(rotation), cosf(rotation)` + existing `cross3f_staged` + single-store exit 89 (1384/1382 B, exact 364/364 insns,
// al 73, mk 58, all 29 exit insns lockstep exact; with `rotate_vector_170d70` 91, with `basis_dot_xzy` 120, with `fabsf`
// 116), while `sinf/cosf` alone 122 (al 84, mk 86), `sinf/cosf` + single-exit 122 (with `cross3f` 122, with
// `rotate_vector_170d70` 96), `sinf/cosf` + `cross3f` 122, `sinf/cosf` + `cross3f_staged` 106 (al 94, mk 70),
// `cross3f_staged` + single-exit 112 (al 67, mk 42). Body unchanged at 111.
// M3 lane 16 r242 (fast screen with 0x1e5af0 and 0x1eb640, MATCH each run; control 111 at 1393 B, aligned 73, masked 57).
// A value's first use moved ahead of the rotation, so the copy's j and k are numbered later (declarations alone do not
// move them): the alignment dot computed ahead of the rotated copy 210 (1382 B, frame 0x24, first +0x2), between the copy
// and the angle 201, between the angle and the call 201 (the frame grows and the four products stay load-first); the old
// cross computed ahead of the alignment test 170 (1371 B); the alignment dot read from the forward parameter 256 (1391 B).
// Body unchanged.
// M3 lane GC r20 (33 untried fast trials with 0x1e5af0, 0x1eb640 and 0x1e6360, all MATCH each run; control 111 at
// 1393/1382 B, +0x1f3, ins=366/364, al=52, mk=37; body unchanged): existing `vector3f_assign` for velocity 150
// (1382 B), without scale local 198, with `cross3f_staged` + single-exit 133, + preset `moved_away` 163, +
// `rotate_vector_170d70` 168; existing `vector3f_scale` + `cross3f_staged` + single-exit 133 (with or without scale
// local), + `rotate_vector_170d70` 123; existing `bit_vector_set` for all 6 flags 361 (+0x3c), + staged + preset 354,
// for bit 6 only (with `bit_vector_test`) 312 (+0xbf, flips `rotated.j`/`rotated.k` rotation products to copy-first
// but `&state->flags` shifts `+0xbf`), + staged + preset 319, + `vector3f_scale` 319, bits 1..4 and 6 314;
// `bit_vector_test` + `vector3f_scale` 163, + staged + preset 163; `basis_dot_xzy` for alignment only + staged +
// single-exit 136; `old_cross` via `cross3f_staged` + `new_cross` via `cross3f` with early return 112 (al=40, mk=28),
// with single-exit 112 (al=26, mk=22: all 46 side-dot and exit insns byte-exact), + `rotate_vector_170d70` 121/121,
// + inline `(i*i+j*j)+k*k` 181; on `old_cross=cross3f_staged, new_cross=cross3f` + single-exit + match-only preset
// `moved_away`: 109 (1391 B, al=24, mk=20: 344/364 insns exact, same with `initial_cross`/`bit_vector_test`/typed
// channel fields), + `rotate_vector_170d70` 84 (al=53, mk=23), + `sinf/cosf` 123, + inline `(i*i+j*j)+k*k` 145/145/134,
// + `vector3f_scale`/`vector3f_assign` 163/163. Body unchanged.
// M3 lane 2 r206 (H2M_FAST with 0x1e5af0, 0x1eb640 and 0x1e6360, MATCH each run; control 111 at 1393 B, aligned 73,
// masked 57): the rotation's axis as the `up` parameter 292 (1398 B, first +0x2); the rotated vector copied from the
// `forward` parameter 191 (1399 B, +0x122); both 364; the axis and both side dots through `up` 181 (1382 B, +0x122);
// the rotation written out here with every product axis-first 111 (aligned 69; the four product rows unchanged, their
// order follows the operands' ranks, not the spelling). Body unchanged.
// M3 lane GA r89 (206 fast trials with 0x1e6360, plus 0x1eb640/0x146320 for cross-TU helpers, all MATCH; plus 35
// permute.py --fast --anneal tries, best 102=baseline; control 111 at 1393/1382 B, +0x1f3, ins=366/364, al=52, mk=37;
// body unchanged): total-order rank reading across all 22 turn/rotation products shows retail needs rotated.{j,k} above
// axis.{j,k} and goal.j (all 0x14008) while rotated.i and proj stay below 0x14008 and goal.{i,k} stay above rotated.{j,k},
// plus goal.i > forward.i > goal.{k,j}; branch-bool inline step sweep proves axis.{j,k} cycle period-4 modulo-8
// (0x14008->0x18008->0x1c008->0x10008, never 0x12008). Untried forms: typed `s_physics_initial_state *` param at pos 2..5
// 145 (pos 26 370, + `cross3f_staged` + single-exit + preset 114), typed both state and anim 163; inline mode getter 111,
// + tick-length getter 155 (1382 B, + staged/se/sp 166); inline `sin`/`cos`/`fabs`/scale/flag1/graph_ok wrappers 111 (fold
// identically); inline channel + zero-angle + tick helpers 191-198 (flip all 8 rotation j/k products to copy-first, never
// splitting rotated.i from j/k); non-tick channel + zero-angle + turn bool 134 (drops goal.j below rotated.i too);
// alias-guarded cross/rotation helpers 323-587 (plain inline out-of-line) or 211-391 (`__forceinline`, runtime checks);
// Rodrigues `vector3f_scale` + `vector3f_add_scaled` + `cross3f` 162-175 (1382 B); rotation calling `dot3f` + `cross3f`
// 176 (base), 122-182 (+ old staged, new raw, se, sp); angle-taking rotation wrapper (`sin`/`cos` inside) 150-195 (1382 B);
// 6..28 zero-branch per-field member/pointer setters on `s_physics_initial_state` 165 until passing `g_4687a4` to
// a one-argument velocity setter taking g_4687a4 flips all 8 rotation j/k to copy-first 186-197 (0-arg `zero_velocity()` stays 82 on staged/se/sp);
// `1UL << bit` raw shifts 111, `set_bit`/`set_bit_safe` 5-flag 166-174 / 6-flag 311-315 (+0xbf), bitfield union on
// `state->flags` 402 (+0x0), `bit_test` inline 162-165; C++ member function (`this`) 111 (82 on staged/se/sp); reference
// `state`/`animation` and ref-taking math helpers 111/109 (same code); pointer-returning math helpers 109 (with scale 163,
// nested in side dots 193); by-value cross return 292; raw inlined turn math 406; inverted early-return anim guard 109,
// turn guard 211, nested `if (c) { if (turning) }` 109, `landing`-first 261, `fabs(angle - 0.0f)` 109; `cross3f_staged_ijk`
// (i,j,k) alone 112, + se + match-only preset `moved_away` 82 (al=47, mk=27), with `rotate_vector_170d70` 84 (al=53, mk=24,
// `old_cross` exact); `old_cross=cross3f_staged(_ijk), new_cross=cross3f` + se + match-only preset 109 (al=24, mk=20; with
// `basis_dot_xzy` on `moved_away` 107, al=22, mk=21; with cross-TU `rotate_direction` 82; with `rotate_vector_146320` 108;
// with `rotate_vector_170d70` 84, without preset 121); datum + nested anim-valid helpers + both `cross3f_staged` + se
// 89/91 clean (al=53/58, mk=37, positional only, one-caller helpers) and 102 with preset (1382 B, +0x2a6); arena-push
// diagnostics (3..8 unused locals + 24..48-term non-folding init) on old-staged/new-raw 77-165 (never splitting j/k).
// M3 lane 6 r299 (fast screen with 0x1e6360 and 0x1eb640, MATCH each run; control 111 at 1393 B, +0x1f3). The rotation
// helper now sits in the shared axis-rotation header. Forms: every turn-test goal read (alignment dot, both crosses,
// the moved-away dot and the snap copy) through the state's stored goal 293 (1435 B, +0x171); the snap copy alone from
// the stored goal 175 (1403 B); the alignment dot alone from it 155 (1387 B); the angle declared ahead of the movement
// vector 111; the two crosses declared new first 111 (the same code each). Body unchanged.
// M3 lane GD r30 (25 compiled untried fast trials across 2 batches with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0 and
// 0x1eb640 MATCH each run; control 111 at 1393/1382 B, +0x1f3, ins=366/364, al=68; body unchanged): diagnostic rotation
// helper variants: `vector_j`+`vector_k` locals 118, no `vector_k` local 112 (`1389 B`), `vector->n[0..2]`/`axis->n[0..2]`
// 111 (identical), `vector_i/j/k` locals or `vector3f old = *vector` out-of-line as plain inline 412 (`1165 B`) and
// `__forceinline` 192/190 (`1397/1388 B`), `__forceinline` staged `out_i/j/k` 173 (`1384 B`; with `vector_i/j/k` 188,
// with `old=cross3f_staged, new=cross3f` 156 at `1382 B`, with `vector_j/k` + `(j+k)+i` dot 160 at `1382 B`, flipping
// turn-block `rot.{j,k}*goal.j` and `fwd.i*goal.{j,k}` but leaving rotation `axis.{j,k}` load-first), `__forceinline`
// `axis_i/j/k` locals 254 (`1437 B`, `+0x122`). Caller forms: `moved_away` as ternary `alignment > 0.99f ? ... : false`
// 111 (same code as `&&`), `<= 0.99f ? false : ...` 112; `bool snapped` single-exit + `old=cross3f_staged, new=cross3f`
// 149 (`1382 B`); duplicated-else single-exit + ternary with `cross3f_staged`/`cross3f` or `rotate_vector_170d70` or
// `vector_j/k` rot 171-181 (`1418-1422 B`); direct `s_biped_physics_output *state` param (dropping cast alias via typedef)
// 145; typed physics-header struct 151 (`1382 B`); multi-use `vector3f *state_forward` 165 (`1382 B`); `memcpy` into
// `rotated` 111 (identical); `rate * angle` + `(double)` trig casts 150 (`1397 B`). Body unchanged.
// M3 lane GC r28 (39 fast trials across 4 batches with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0 and 0x1eb640 MATCH each
// run; control 111 at 1393/1382 B, +0x1f3, ins=366/364, al=68, mk=141). KEPT 111 -> 75 (-36; plain-confirmed at
// 1385/1382 B, +0x1f3, ins=364/364, al=58, mk=132, both exits byte-exact; 0x118700 and all 5 peers MATCH, 0xdc5c0
// unchanged at 158): 3-use `vector3f const *state_up = &state->up` declared at its first use (rotation and both side
// dots) + single-exit `rotated = *facing_goal; state->flags |= 32;` + shared `cross3f` (removing private
// `initial_cross`). Other trials: `state_up` alone 92 (`1385 B`, `364/364`); on `state_up`+single-exit: `initial_cross`
// / `cross3f_staged`+`cross3f` / both `cross3f_staged` / swapped side-dot args / `vector3f const &state_up` all 75,
// + preset `moved_away` 103 (`1383 B`), + `rotate_vector_170d70` 82 (without single-exit 99), `state_up` before
// `rotated` or at anim block 131, after `rotated` 144, early at `state->up = *up` 203/202 (`1353 B`, flips all 12
// `[ebp+4]/[ebp+8]` products to memory operands), + `state_forward` 135, `moved_away ||` first 109 (`1375 B`),
// `flags |= 32` before `rotated` 96 (`1382 B`); diagnostic rotation helpers: `vector_i`-only (inline/`__forceinline`)
// 152 (`1383 B`), `vector_j`-only 118, `axis_i`-only 160 (`1376 B`), separate `in`/`out` 150 (`1382 B`), `cross_j,k`
// before `cross_i` 109 (`1382 B`, with staged+raw+single-exit 114, + preset 116), `out_j,k` staged 111, `vector_k`+
// `one_minus_cos` 111; caller forms: conditional-expr flags 111, `TEST_FIELD_BIT` bit 6 111, named side dots 150
// (`1382 B`), `double rotation` 135 (with staged+raw+se+preset 150), swapped side-dot args on se 111, typed component
// struct 111, nested vector sub-struct 111, `overshot` bool after `moved_away` on se 132 (`1382 B`).
// M3 lane GC r30 (28 untried fast trials across 2 batches on the 75 body with 0x1e54d0, 0x1e6120 and 0x1e6360 MATCH
// each run; control 75 at 1385/1382 B, +0x1f3, ins=364/364; body unchanged): `sinf/cosf` 116 (`1382 B`; + preset
// `moved_away` 111, + `rotate_vector_170d70` 123, + `old_cross=cross3f_staged` 123); swapped side-dot product order
// `dot(up,new)*dot(up,old)` 75 (same code; + preset 103 at `1383 B`); swapped cross call order 94 (`1382 B`, `367/364`);
// `basis_dot_xzy` on `moved_away` 75 (flips `moved_away` add order, same score), on both side dots 98, on alignment 146
// (`1364 B`); 2-use `state_forward` inside `if (c && turning)` 81, 4-use `state_forward` before `rotated` 133 (`1382 B`);
// 2-use `state_up` in side dots only 209 (`1371 B`, `+0x2`), diagnostic in rotation only 111 (`1393 B`, `366/364`);
// swapped alignment+`moved_away` `dot3f` args, nested `if (c)/if (turning)`, flipped `<`/>=` compares, early-return angle
// guard, and early-return anim guard all 75; `turning && c` 77; nested `if` preset `moved_away` 103 (`1383 B`);
// `vector3f_assign` for velocity 77 (flips `old_cross.k` `forward.i * goal.j` to retail order and flips `alignment`'s
// `i` term; + `old_cross=cross3f_staged` 77); `scale_particle_vector_2b` velocity 200 (`1382 B`); inline `angle * rate`
// arg 122 (`1383 B`), `angle *= rate` 202 (`1353 B`, shifts `state_up` phase modulo 8, flipping `[ebp+4]/[ebp+8]`
// products to memory operands; + both early returns 202); direct `state->scale` 202 (`1395 B`).
// M3 lane 12 r242 (fast screen with 0x1e5af0, 0x1eb640, 0x1e6360, 0x1e54d0 and 0x1e6120, MATCH each run; control 75 at
// 1385 B, aligned 41 of 364 with stack offsets masked). Numbering state of the 75 body, diagnostic only: 1 to 8 unused
// initialised locals at the top 133/133/134/136/131/133/142/75 (1382 B except 1397 B at seven), so the state is
// periodic in 8 symbols and the kept body already sits at its best phase; one such local with an 8-term initialiser
// 133, with 16 or 24 terms 75. Forms: one vector for the movement sample and the rotated copy (retail's shared slot
// as one local) 217 (1369 B, first +0x2), with the preset flag 215; the old cross from the `forward` parameter 227
// (1387 B, first +0x122), with the preset flag 252; the preset flag re-measured 103 (1383 B, aligned 39), with its
// dot through the existing k-first dot helper 101 (aligned 37). Body unchanged.
// M3 lane GA r102 (16 compiled untried fast trials + 7-step phase diagnostic with 0x1e5af0, 0x1e6360, 0x1e6120,
// 0x1e54d0 and 0x1eb640 all MATCH each run; control 75 at 1385/1382 B, +0x1f3, ins=364/364; body unchanged): on the
// 75 body, `vector3f new_cross, old_cross`, `dot3f(&rotated, facing_goal)`, `scale` before `movement_rate_get`,
// `state_up` before `rotation`, `sine`/`cosine` locals, `cross_j,k`-first rotation helper, `angle` before `movement`,
// and `dot3f(&old_cross, state_up) * dot3f(&new_cross, state_up)` all produce identical 75; `vector_j`+`vector_k`
// rotation helper 82 (`al=100, mk=58`). On the preset `moved_away` form (`103`, `1383 B`): `new_cross` first,
// `cross_j,k`-first rotation, `state_up` before `rotation`, `sine`/`cosine` locals, and `dot3f(&rotated, facing_goal)`
// all tie 103; `vector_j`+`vector_k` rotation 110; explicit `(i+j)+k` `moved_away` dot 199 (`1382 B`, `+0x2`);
// diagnostic mod-8 phase sweep (1..7 dead locals at top) 163/163/164/165/165/163/143 (`1382 B` at phases 1..6,
// flipping `old_cross.j` to `[ecx]*[eax+8]` at phases 5..7 while losing `[ebp]` memory operands). Body unchanged.
// M3 lane GD r43 (11 compiled untried fast trials with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0
// all MATCH; control 75 at 1385/1382 B, +0x1f3, ins 364/364, al 58, mk 45; body unchanged): havok_component_get +
// TEST_FIELD_BIT, named old_side/new_side dots, and cross-TU rotate_direction all tie 75 (same code); named side dots
// + preset moved_away 103 (1383 B, 363 insns, al 55, mk 42); preset moved_away + basis_dot_xzy side dots 124 (1383 B,
// al 83, mk 40); inline moved_away (no local) 123 (1375 B, 360 insns); component_time_step() 129 (1371 B, 362 insns);
// vector3f_scale velocity (with or without scale local) 133 each (1382 B); state_up after velocity scaling 131 (1382 B);
// 3-use state_forward after rotated copy 144 (1382 B). Body unchanged at 75.
// M3 lane GB r106 (16 compiled untried fast trials across 2 batches with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0,
// 0x1eb640 and 0x1cd6c0 all MATCH and 0 caveats on 0x1e5bb0; control 75 at 1385/1382 B, +0x1f3, ins 364/364; body
// unchanged): on the 75 base, `vector3f_assign` velocity + preset `moved_away` 105 (`1383 B, ins 363, al 84, mk 40`,
// flips `old_cross.k` to retail order; same 105 with `old_cross=cross3f_staged`), + swapped `alignment` dot 77 (`mk 43`);
// `if (alignment > 0.99f) moved_away = ...` 108 (`1387 B, ins 365`), nested `rotated_alignment` preset 103 (`1383 B,
// mk 42`); 2-use `state_forward` + preset `moved_away` 107 / + `vector3f_assign` velocity 81; a bit-setting inline
// helper / ternary flags 353/354 (`+0x3c`/`+0x3a`); typed `animation->channels[0]` 75 (same code); typed physics header
// 133 (`1382 B, ins 365`, flips `old_cross.j`); `vector3f_assign` `rotated` init 236 (+ preset 240, scalarizes
// `rotated` at `1358/1356 B`); explicit early return on `state_up` base 92 (+ preset `moved_away` 102, `1383 B`);
// inline overshoot bool helper 107 (`1383 B`).
// M3 lane GD r49 (18 compiled untried fast trials across 2 batches with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0,
// 0x1eb640 and 0x1cd6c0 all MATCH and 0 caveats on 0x1e5bb0; control 75 at 1385/1382 B, +0x1f3, ins 364/364; body
// unchanged): on the 75 base, `rotate_vector_146320` shape (`dot`/`versine`/`projection`, no `vector_k`) and 2-use
// `rotated_ptr` inside `if (alignment > 0.5f)` tie 75 (same code); `rotate_vector_146320` + preset `moved_away` 103
// (`1383 B`); `0x1055b0`-style `(1.0f - cosine) * dot3f` rotation 122 (`1372 B`); `goal = facing_goal` alias in turn
// block 80 (`1385 B`); 3-use `rotated_ptr = &rotated` after `state_up` 82 (+ preset `moved_away` 109 at `1383 B`);
// `rotated_ptr` before `rotation`/`state_up` 160 (`1376 B`, flips 6 `[ebp+4]/[ebp+8]` muls to memory operands);
// 2-use `old_p`/`new_p` cross pointers 150 (`1368 B`, flips 4 `[ebp+4]/[ebp+8]` muls); 3-use `state_fwd` after
// `state_up` 90 (`1385 B`), 5-use `state_fwd` from `state->forward = *forward` 281 (`1369 B`, `+0x122`). Without
// `state_up`: `rotated_ptr` + preset `moved_away` (with plain `cross3f` or `old_cross = cross3f_staged`) hits 93 at
// exact `1382/1382 B` and `+0x29a` (first 190 insns and 49/50 side-dot/exit insns verbatim; flips all 4 `[ebp+4]`
// muls to memory operands while summing rotation dot `(i+j)+k`; without preset 149 at `1384 B`, with `146320` 107,
// with `rotate_vector_170d70` 149); 2-use turn `rotated_ptr` / `goal` alias + `cross3f_staged` + preset 162 / 164
// (`1382 B`). Body unchanged at 75.
// M3 lane GB r111 (20 compiled fast trials across 2 batches -- 15 untried + 5 ref-typed `state_forward` checks -- with
// all 6 matched peers 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH and 0 caveats on 0x1e5bb0
// each run; control 75 at 1385/1382 B, +0x1f3, ins 364/364, al 60, mk 46; body unchanged): `old_cross, new_cross`
// declared before `rotated`/`state_up`, between `rotated` and `state_up`, or in the anim block, `vector3f *state_up`
// (non-const), named `side_product` local, `0.0f >=` side-dot compare, and `rotated` declared in the anim block all
// tie 75 (`1385 B`, identical code); `old_cross` before `state_up` + preset `moved_away` and `< alignment` preset
// `moved_away` both 103 (`1383 B, ins 363, al 57, mk 43`); `real rotation` before `rotated` and `rotated` assigned
// after `rotation` both 86 (`1384 B, ins 364, al 73, mk 55`); `vector3f &state_forward = state->forward` before
// `rotated` + preset `moved_away` 163 (`1382/1382 B, ins 366`, recovers retail's `old_cross`-first side-dot block and
// both `movss xmm2, [ebp]` loads while shifting `rotated` out of `[esp+0xc]`; ref-typed `state_forward` without preset
// before `rotated` 133, after `rotated` 144, after `state_up` 90, inside `if (c && turning)` 81 / + preset 107 match
// the earlier pointer-typed results); `fabs(angle) >= 0.0001f` 201 (`1387 B`); component-by-component `rotated` copy
// 190 (`1388 B`); negated both crosses 125 (`1386 B`). Body unchanged at 75.
// M3 lane GA r117 (16 compiled untried fast trials + 1 `93` repro with all 6 matched peers 0x1e5af0, 0x1e6360,
// 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH and 0 caveats on 0x1e5bb0 each run; control 75 at 1385/1382 B,
// +0x1f3, ins=364/364, al=58, mk=45; body unchanged): on the 75 base, nested `{ forward; up; } orientation` struct and
// `bool crossed` before `if (crossed || moved_away)` both tie 75 (`1385 B`, identical code); `named new_align` inside
// `if (alignment > 0.99f)` 108 (`1387 B, al=57, mk=44`); 3-use `fwd` starting at `rotated = *fwd` without final store
// 124 (`1382 B`); inline `animation_has_movement` helper 129 (`1371 B`); `__forceinline apply_anim_turn` helper 166
// (`1382 B`); 5-flag inline bit-setting helper 348 (`1385 B, +0x3c`). On the `93` (`1382/1382 B, +0x29a`) base:
// `rotated_ptr` declared after `rotation` and nested `orientation` struct both tie 93; swapped side-dot args 147
// (`1382 B`); `vector3f const &up_ref` 160 (`1374 B`); 3-use `fwd` 172 (`1382 B`); `named new_align` and `bool crossed`
// both 188 (`1367 B`); `__forceinline apply_anim_turn` 192 (`1363 B`); `state_up` in side dots only 205 (`1349 B`).
// Body unchanged at 75.
// M3 lane 1 r227 (reduced-image screen with 0x1e5b50, MATCH each run; control 75): the up-vector pointer named at the
// top of the body 376 (1362 B); a named const pointer to the current forward for the alignment dot and the old cross 81;
// no up-vector pointer (`&state->up` at the call and both side dots) 111 (1393 B); the alignment test written
// `0.5f < alignment` 75 (same code); the alignment dot with its two vectors swapped 75 (same code). Body unchanged.
// M3 lane GD r59 (20 untried compiled fast trials across 2 batches with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640
// and 0x1cd6c0 all MATCH and 0 caveats on 0x1e5bb0 each run; control 75 at 1385/1382 B, +0x1f3; body unchanged):
// defining `s_biped_physics_output` directly as the first parameter (dropping the `state` cast local) on the 75 base
// scores 142 (`1397 B`, snaps all 18 `old_cross` instructions and both `up.i * cross.i` loads to retail's exact
// registers and `fwd.i * goal.{j,k}` operand order while shifting `state_up` off `0 mod 8`), + preset `moved_away` 143
// (`1395 B`), + early `moved_away = false` ahead of the crosses 143 (`1395 B`), + `vector3f_assign` velocity 146 (with
// preset 147), + dropping `animation` cast local 131 (`1382 B`), + `state_up` before `rotated` with preset 165 (`1382 B`),
// + `old_cross` / both crosses via `cross3f_staged` with preset 143 / 144 (`1395 B`), + `state_forward` before `rotated`
// 127 (`1371 B`, keeps both `[ebp]` memory muls and `fwd.i * goal.{j,k}` simultaneously; + preset 129 at `1369 B`),
// without `state_up` + preset 119 (`1391 B`), with `rotated_ptr` + preset 153 (`1382 B`, flips all 4 `[ebp+4]` muls),
// and with a typed physics-header local 75 (`1385 B`, returns to phase 0 mod 8; + preset 103 at `1383 B`). On the kept
// cast-local base: early `moved_away = false` ahead of the crosses 103 (`1383 B`); without `state_up`, `state_forward`
// before `rotated` 162 (`1382 B`, + preset 170 at `1375 B`), `state_forward` inside `if (c && turning)` + preset 172
// (`1375 B`); `rotated_ptr` + `vector3f_assign` velocity + preset 188 (`1367 B`). Body unchanged at 75.
// M3 lane 7 r289 (fast screens with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0, all MATCH each run;
// control 75 at 1385/1382 B, aligned 58; body unchanged). Question: which symbol numbers give retail's sides in the
// rotation's products? The compiler's operand ranking on the kept body: the axis's j and k loads rank 0x14008 and its
// i load 0x10008; the rotated copy's i, j and k are numbered 248, 251 and 253 (ranks 0x11f00, 0x11f60 and 0x11fa0),
// right after the rotation helper's locals (projection 244, cross_j 246, cross_k 247), so all three rank under the
// axis's j and k loads and every such product loads the axis first. Retail loads the axis first only against the
// copy's i (`axis.j * i`, `axis.k * i`) and takes the copy first for j and k (`j * axis.j`, `k * axis.k`,
// `j * axis.k`, `k * axis.j`): its copy's i ranks under 0x14008 and its j and k above it, which is how a vector whose
// address is held is numbered (the variable's own symbol for i, late pieces for j and k); the earlier 93 lead's
// pointer to the copy fits that reading. Real forms, none kept: the copy as a one-element array local 75 (the same
// code: an array local is a plain vector); that with `&state->up` at each use 111 (1393 B, aligned 52), with the
// moved-away flag preset to false and set under the two tests 103 (1383 B, aligned 55), with both 108 (1391 B,
// aligned 49); the rotation through a file-local inline taking the vector by value and returning it 398 (1179 B: the
// helper stays a call).
// M3 lane 15 r212 (H2M_FAST with 0x1eb640 and 0x1cd6c0, MATCH each run; control 75 at 1385/1382 B, aligned 58). Rank
// reading unchanged: the axis' j and k loads 0x14008, the copy's i, j, k 0x11f00, 0x11f60, 0x11fa0. Re-measured: lane
// GD r49's copy-pointer lead (no up pointer, the copy passed through a pointer, the moved-away flag preset) 93 at
// 1382 B, aligned 104 (its rotation is no longer retail's: the copy loads first in all three dot products). Forms: the
// sampled movement copied to the state's velocity and scaled there in place 209 (1374 B), with the preset flag 211;
// the copy scaled in place through the existing vector3f_scale 220 (1395 B); the movement scaled in place and then
// copied 216 (1362 B), with the preset flag 218. Body unchanged.
// M3 lane 4 r325 (H2M_FAST with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0, all MATCH each run;
// control 75 at 1385/1382 B, 323 rows aligned with addresses masked). On this body: the old cross through
// cross3f_staged with the second side dot as (new, up) 75 (same code, 323 aligned), that with the moved-away flag
// preset false and set in its test 103 (1383 B); the rotation through rotate_vector_170d70 82; the flag bit set
// ahead of the goal copy in the reset arm 96 (retail's 1382 B, 320 aligned); the moved-away test computed ahead of
// the two crosses 195 (1339 B). Body unchanged.
// M3 lane 13 r220 (fast screens with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0, all MATCH each
// run; control 75 at 1385/1382 B, aligned 58; body unchanged): the moved-away dot written out as `k + (j + i)` (retail
// sums it (j + i) + k) 206 (1382 B, first +0x2, aligned 177), with the flag preset false and set in its test 204
// (1375 B, aligned 171); the up pointer itself const 75 (same code); the new cross computed ahead of the old one 94
// (1382 B, aligned 96); the rotation angle as a double 93 (1385 B, aligned 69). Body unchanged.
// M3 lane 6 r312 (H2M_FAST with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0, all MATCH each run;
// control 75 at 1385/1382 B, aligned 58). Rank reading of the rotation: retail needs the copy's j and k above the
// axis's +4/+8 loads (0x14008) and its i below them; ours numbers i, j, k 0x11f00, 0x11f60, 0x11fa0, so every j/k
// product loads the axis first. Unused reads of one member of the copy after its declaration (diagnostics, reverted):
// i 133, j 134, k 133. Forms: the copy filled by memcpy 75 (same code); the rotation call taking `&state->up` with the
// up pointer named after it for the side dots 192 (1363 B); the snap arm storing the goal into the state and
// returning 92 (1385 B); the two crosses declared each at its own call 75 (same code); the scale read ahead of the
// movement call 363 (1392 B). Body unchanged.
// M3 lane 8 r305 (H2M_FAST with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0, all MATCH each run;
// control 75 at 1385/1382 B). Forms: the up vector copied into a local for the rotation and both side dots 280
// (1433 B); the facing goal copied into a local for the turn block 230 (1429 B); the velocity rows stored through a
// pointer to the state's velocity 133 (1382 B); the enabled flag cleared ahead of the speed 77; the bit-6 test with
// its arms swapped 78. Body unchanged.
// AC676: the rotated j and k products still load the axis first. Taking the memcpy result for all
// heading uses or just the vector operations 190/190, with direct axis reads 123 and also presetting
// moved_away 168. Horizontal then vertical goal dot via dot_product2d or dot_product2d_stepwise
// 102/101 on the turned heading, 100/154 on both, 128/125 on the turned heading with moved_away preset.
// M3 lane 6 r314 (H2M_FAST with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0, all MATCH each run;
// control 75 at 1385/1382 B). Retail's movement output and rotated copy share one stack home ([esp+0xc]), as ours do
// by packing; one vector local for both (the movement written by the rate call, then the forward copied over it) 178
// (1385 B: every rotation product changes, none to retail's sides). Forms: the side-dot product with its two dots in
// the other order 75; the moved-away dot with its vectors swapped 75; the sine and cosine named ahead of the rotation
// 75 (the same code each); the turn test as `turning && c` 77. Body unchanged.
// F561 (75). Still loads the axis first in four j/k products at the rotation.
// Retain the memcpy destination from the initial up, forward or velocity store
// 203/144/205, forward and up 202, all three 141. Forward restores both old-cross
// products with forward.i. Up gives eight axis memory multiplies where retail has four.
// has_graph, animation_id.valid or both 75 each, first channel pointer 133.
// Stored animation at each use with fields or both methods 118/118, read once before
// the guard with direct channel or pointer 129/137. Existing function_293133 with
// local angle, product at call, sample scaled in place or direct axis 185/194/194/178.
// NOT kept: destination pointers and alternate rotation.
// M3 lane 11 r238 (H2M_FAST with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0, all MATCH each run;
// control 75 at 1385/1382 B). Sign-equivalent cross spellings (a negated cross flips its side dot; the side product
// keeps its sign when both are negated, or the test turns to `>= 0.0f` when one is): both crosses as (vector, goal)
// 125 (1386 B); only the old cross so, test `>= 0.0f`, 106 (1386 B); only the new cross so, test `>= 0.0f`, 96 (1387
// B); both so with the moved-away dot as (rotated, goal) 125 (1386 B); both so through the existing cross3f_staged 125
// (1386 B). Body unchanged.
// M3 lane GC r59 (23 compiled untried fast trials across 2 batches with all 6 matched peers 0x1e5af0, 0x1e6360,
// 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH and 0 caveats on 0x1e5bb0 each run; control 75 at 1385/1382 B,
// +0x1f3, al=95, mk=58; body unchanged): on the 75 base, `memcpy` for the eight initial vector/point copies, five
// inline flag-setting methods plus bit-6 set/clear methods on the state struct, asymmetric side dots `(old, up) *
// (up, new)` and `(up, old) * (new, up)`, and direct `s_biped_physics_output` parameter with a 3-use byte pointer to
// `physics` all tie 75 (`1385 B, al=95, mk=58`); 3-use byte pointer to `physics`, 2-use const reference to
// `channels[0]`, both together, and the flag methods with the `physics` pointer all score 133 (`1382 B`, shifting
// `state_up` off `0 mod 8` so all six `[ebp]` products load `[ebp]` first; + preset `moved_away` 163); `goal` pointer
// from initial store through turn block 135 (`1382 B`); `rotated` declared before angle guard 98 (`1385 B`);
// `vector3f_assign` velocity with `has_graph()` + `animation_id.valid()` or with direct output + `physics` pointer 77
// (`1385 B, al=93, mk=56`), with `physics` pointer alone 196 (`1382 B, +0x2`), with bit-0 assign (`= 1`/`= 0`) 126
// (`1382 B`); bit-0 assign alone (or with direct output + `physics` pointer) 116 (`1382 B`); six inline flag methods
// 307 (`1373 B, +0xbf`); five flag methods + inline animation-readiness and tick-rate helpers 116 (`1382 B`), +
// `rotate_vector_170d70` 82 (`1385 B`); inline member initialization function on the state struct 1621 (`125 B`, stays
// out of line) and `__forceinline` member 188 (`1398 B`). None turns the four rotation j/k products to copy-first.
// M3 lane GB r125 (22 compiled untried single-file fast trials across 2 batches with all 6 matched peers 0x1e5af0,
// 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH and 0 caveats on 0x1e5bb0 every run; control 75 at
// 1385/1382 B, +0x1f3, ins=364/364, al=58, mk=45; body unchanged): `scale * movement.{i,j,k}` and `g_510c54->rate *
// angle` both tie 75 (identical code); `real rate = g_510c54->rate;` 137 (`1382 B`), with direct
// `s_biped_physics_output` parameter 129 (`1371 B`); `bool snapped` single-exit on `state_up` base 92 (`1385 B`);
// `moved_away ||` first with preset `moved_away` 109 (`1375 B`); `scale * movement` + `rotate_vector_170d70` + preset
// `moved_away` 110 (`1383 B, mk=42`); existing `rotate_direction` form (dot3f without `vector_k`) + preset `moved_away`
// 103 (`1383 B, al=55, mk=42`); `s_havok_component::flag1` via `havok_component_get` 340 (`1383 B, +0x3a`);
// `vector3f &rot_ref = rotated` without `state_up` + preset `moved_away` 93 (`1382/1382 B, +0x29a, 364/364 insns`,
// reproducing 46/47 side-dot/exit insns verbatim while `[ebp+8]` still outranks `rotated.{j,k}`), same 93 with swapped
// `moved_away`/side dots or `havok_component_get`, 109 (`+0x29a`) with `new_cross = cross3f_staged`, 149 with
// `rotate_direction` form, 151 with both `cross3f_staged`, 168 with direct output + `rate` local, 172 with
// `component_time_step()`, and 188 (`1367 B`) with `vector3f_assign` velocity (same with `rotate_vector_170d70`);
// `rotated_ptr` with `up_ref` or between `rotation` and `state_up` + preset 160 (`1374 B`), with `state_up` at top of
// anim block + preset 165 (`1382 B`). Body unchanged at 75.
// M3 lane 2 r229 (fast screen with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0, MATCH each run;
// control 75 at 1385/1382 B, +0x1f3, aligned 41). Rank reading re-taken: the axis' j and k loads 0x14008, its i load
// 0x10008, the copy's i, j, k 0x11f00, 0x11f60, 0x11fa0, the goal's loads 0x18008. Diagnostic, restored: 33, 35, 37,
// 38, 39, 40, 41, 43, 45 and 47 unused initialised locals at the top 75, 134, 129, 133, 142, 75, 77, 134, 134, 142
// (the period of 8 goes on past 31, the first difference stays at +0x1f3 and no count puts the copy's j and k above
// the axis loads with its i below). Forms: the angle guard through fabsf, re-measured on this body, 221 (1338 B); that
// with sinf and cosf for the rotation 134 (1371 B); with the moved-away flag preset false and set in its test 221
// (1336 B); with the rotation angle computed ahead of the copy 233 (1337 B); with the turn test as `turning && c` 221
// (1338 B); the guard as `fabs((double)angle)` 80 (1385 B). Body unchanged.
// M3 lane 16 r269 (H2M_FAST with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0, all MATCH each run;
// control 75 at 1385/1382 B, +0x1f3: the rotation's j and k products still load the axis first). Forms: the sampled
// movement written straight into the state's velocity and scaled there by the scale local (no movement local) 244
// (1347 B, first +0x1b0); the rotation local const 75 (same code); the side test's flag written `moved_away == true` 76
// (1386 B); the two crosses as a two-element array local 124 (1391 B, first +0x2); the moved-away flag const 75 (same
// code). Body unchanged.
// M3 lane GB r143 (23 compiled untried fast trials + 1 repro dump across 2 batches with all 6 matched peers 0x1e5af0,
// 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH and 0 caveats on 0x1e5bb0 every run; control 75 at
// 1385/1382 B, +0x1f3, al=58, mk=45; body unchanged): dual-phase finding -- defining `s_biped_physics_output` directly as
// the first parameter (dropping the `state` cast local, shifting the top by -1) paired with `real sine =
// (real)sin(rotation);` ahead of `state_up` (restoring `state_up` to phase 0 mod 8) ties 75 (`1385 B`) while fixing
// both `fwd.i * goal.{j,k}` products in `old_cross` (`al=54, mk=41`, down 4 aligned and 4 masked rows; with preset
// `moved_away` 103 at `1383 B, al=51, mk=38`; with preset + early return 102 at `1383 B, al=71, mk=50`; with `rot_ref`
// after `state_up` 82; with `sine` after `state_up` 142; with `sine` before `state_up` on the 75 cast-local base 133;
// with `cosine` before `state_up` 87 at `al=59, mk=46`; with both `sine` and `cosine` + preset + early return 162 at
// `1382 B`; with `sine` on the no-`state_up` `rot_ref` preset base 153 at `1382 B`). Other untried direct-output forms:
// `c_animation_channel const *` inside `if (animation->has_graph())` 75 (`al=58, mk=45`, + preset + early return 102);
// 4-use `rot_ref` after `state_up` 150 (+ preset + early return 144); `rot_ptr` before `state_up` + preset + early return
// 162 (`1365 B`); preset + early return alone 143; no-`state_up` preset + early return 136 (with `rot_ref` 152 at
// `1382 B`). On the cast-local base: `vector3f rotated; rotated = state->forward;` before `rotation` 75 (same code; +
// preset + early return 102); 4-use `rot_ref` after `state_up` 82; no-`state_up` `rate * angle` + preset + early return
// 108 (`1391 B`); early return on the 93 `rot_ref` or 4-use `rot_ptr` preset base 110 (`1382/1382 B, +0x29a`). Rotation
// j/k products still load the axis first. Body unchanged at 75.
// M3 lane GD r86 (16 untried compiled fast trials with all 6 matched peers 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0,
// 0x1eb640 and 0x1cd6c0 MATCH and 0 caveats on 0x1e5bb0 every run; control 75 at 1385/1382 B, +0x1f3, 364/364 insns,
// al=58; body unchanged): on the 75 base, `!(0.0001f > fabs(angle))`, nested `if (c) { if (turning) }`, nested
// `if (!landing)`, and `dot3f(facing_goal, &rotated) < alignment` all tie 75 (`1385 B, al=58`, identical code);
// `old_cross` via `cross3f_staged` + `rotate_vector_170d70` 82 (`1385 B, al=70`); inline `(j+k)+i` alignment dot 87
// (`1391 B, al=66`); full 6-use `rot = &rotated` pointer without `state_up` 123 (`1382 B, al=116`) and with `state_up`
// 190 (`1363 B`); component-wise `j, k, i` `rotated` copy 190 (`1388 B`); dropping `scale` local on velocity 202
// (`1395 B`); inline `(i+j)+k` `moved_away` dot 203 (`1382 B, +0x2`); component-wise final store alone 205 (`1386 B,
// +0x2`) and with component-wise snap copy 203 (`1351 B`). On the direct-output + `sine`-before-`state_up` dual-phase
// base: `old_cross` via `cross3f_staged` ties 75 (`1385 B, al=54`), `rotate_vector_170d70` 81 (`1385 B, al=61`), and
// `rotation` before `rotated` 86 (`1384 B, al=69`). Rotation j/k products remain axis-first. Body unchanged at 75.
// M3 lane GD r89 (18 untried compiled fast trials across 2 batches with all 6 matched peers 0x1e5af0, 0x1e6360,
// 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH and 0 caveats on 0x1e5bb0 every run; control 75 at 1385/1382 B,
// +0x1f3, al=58; body unchanged): dropping the `animation` cast local alone + `real sine` ahead of `state_up` ties 75
// (`1385 B, al=54`, fixing `old_cross`); dropping both `state` and `animation` cast locals (direct
// `s_biped_physics_output *state`) + `real sine` and `real cosine` ahead of `state_up` reaches 74 (`1385 B, al=49`,
// fixing both `old_cross` and the side-dot order so all 31 closing insns match byte-for-byte; -1 under bar and one-use
// trig locals, not kept), same 74 (`al=49`) with `vector3f_assign` velocity, 75 (`al=54`) with `old_cross` via
// `cross3f_staged`, 81 (`al=61`) with `rotate_vector_170d70`, 103 (`1383 B, al=46`) with preset `moved_away` (same
// with `basis_dot_xzy`), and 376 (`1397 B, +0x5`) dropping the `component` local as well with `rate`/`sine`/`cosine`;
// on direct `s_biped_physics_output *state`, `state_forward` after `rotated` before `state_up` 89 (`1385 B`), `rate`
// after `rotated` 129 (`1371 B`), 3-use pointer or reference to `rotated` before `state_up` 163 (`1367 B`), dropping
// `animation` + `sine` + pointer to `rotated` 159 (`1364 B`); on direct `state` + `sine` ahead of `state_up`,
// `basis_dot_xzy` on `moved_away` 75 (`al=52`), swapped side dots 75 (`al=54`), `vector3f_assign` velocity 75
// (`al=54`), and a file-local result-first cross helper 75 (`al=58`); on the 75 base, a file-local reference-taking
// rotation helper ties 75 (`al=58`). Rotation j/k products remain axis-first. Body unchanged at 75.
// M3 lane GD r91 (18 untried compiled fast trials with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0,
// plus 0x146320 when calling `rotate_vector_146320`, all MATCH and 0 caveats on 0x1e5bb0 every run; control 75 at
// 1385/1382 B, +0x1f3; body unchanged): cross-TU `rotate_vector_146320` (from `src/unknown_146240.cpp`) and cross-TU
// `rotate_direction` (from `src/unknown_1eb8a0.cpp`) on the 75 base both tie 75 (`1385 B, al=90, mk=54`), with preset
// `moved_away` 103 (`1383 B`), with `cross3f_staged` on `old_cross` + preset 103 (with early return 102), and with
// dropped `animation` cast local + `sine`/`cosine` ahead of `state_up` 133 (`1382 B`), proving link-time inlining of
// both cross-TU rotation helpers keeps `rotated.{j,k}` ranked below `[ebp+4]/[ebp+8]`. Also on the 75 base: existing
// `bit_vector_test` on component bit 1 and named `old_side`/`new_side` locals both tie 75 (with `cross3f_staged` +
// preset 103); `state_forward` pointer inside `if (c && turning)` 81 (`1385 B`); inline `angle * g_510c54->rate`
// dropping `rotation` local 122 (`1383 B`, same with cross-TU `rotate_direction`); inline `moved_away` expression in
// side test 123 (`1375 B`); existing `vector3f_scale(&movement, scale, &state->velocity)` 133 (`1382 B`); existing
// `copy_vector` on `rotated` (alone or with snap/final stores) 190 (`1372 B`). Body unchanged at 75.
// M3 lane 6 r323 (fast screens with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0, all MATCH each
// run; control 75 at 1385/1382 B, +0x1f3, aligned 58). Rank reading, from the last of the two operand sorts (descending,
// ties keep the source order): on this body the axis' i, j, k loads rank 0x10008, 0x14008, 0x14008 and the copy's i, j, k
// are symbols 248, 251, 253 (0x11f00, 0x11f60, 0x11fa0); on the reference-to-copy form (93) the copy's members become
// late symbols 456, 455, 453 and the axis, read through the state, ranks 0x12008, 0x10008, 0x1c008. Retail's sides need
// the copy's j and k at or above the axis' j and k and its i below them; a copy read through a pointer still opaque at
// that sort (ranks 0x10008, 0x14008, 0x14008, the axis' own) would give every retail product by the tie rule, and no
// form here keeps the copy that way through the last sort. In the turn block retail also ranks the forward's i at or
// above the goal's j and k, ours below. Diagnostics, restored: 256 and 264 unused initialised locals at the top 211
// (1365 B) and 223 (1353 B): the whole frame moves and the copy's i then loads first against the axis too, past
// 0x14008 with its j and k. Forms: one pointer to the state's forward for the copy, the alignment, the old cross, the
// snap store and the final store, with the up vector read from the state, the moved-away flag preset to false and set
// by two nested tests, and the snap arm storing the goal there and returning 169 (1375 B, aligned 164); that with the
// up pointer kept 129 (1369 B, aligned 96), and with the flag as one && expression as well 126 (1371 B, aligned 97);
// the first form with the copy read through a reference 171 (1382 B, aligned 167); the first form with the snap arm
// writing the copy instead of returning 170 (1375 B, aligned 148). Body unchanged.
// M3 lane GC r92 (18 untried compiled fast trials across 2 batches with all 6 matched peers 0x1e5af0, 0x1e6360,
// 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH every run, 0 caveats on 0x1e5bb0; control 75 at 1385/1382 B,
// +0x1f3, ins=364/364, al=95, mk=45; body unchanged): on the 75 base, `cross3f_staged` on `new_cross` alone and a
// file-local `vector3f::n`-indexed rotation helper tie 75 (`1385 B, mk=45`), a file-local `__forceinline`
// angle-taking rotation helper taking `rotation` ties 75 (`1385 B, al=91, mk=41`, fixing `old_cross`; taking `angle *
// g_510c54->rate` directly 146 at `1397 B`; plain `static inline` stays out of line at 426/419); `cross3f_staged` on
// `new_cross` with preset `moved_away` 103 (`1383 B, mk=42`); `vector3f::n`-indexed velocity and rotation 131 (`1382 B`);
// a file-local `__forceinline` copy-and-rotate helper 155 (`1396 B`; plain `static inline` 429); file-local inline
// rotation helpers using `dot3f` with `cross3f` or `cross3f_staged` 170/171 (`1382/1382 B`); a bitfield union for
// `flags` 426 (`1320 B, +0x0`). On direct `s_biped_physics_output`/`s_animation_state` parameters with `sine`/`cosine`
// ahead of `state_up`: `dot3f(&rotated, facing_goal)` and `vector3f::n`-indexed rotation each reach 74 (`1385 B,
// al=80, mk=34`, -1 under bar with one-use trig locals, not kept); `cross3f_staged` on `new_cross` 75 (`1385 B, mk=41`);
// nested `if` preset `moved_away` 103 (`1383 B, al=77, mk=31`); `dot3f`+`cross3f` rotation 170 (`1382 B`). Rotation
// j/k products still load the axis first at +0x1f3. Body unchanged at 75.
// M3 lane GD r95 (20 untried compiled fast trials + 1 compile err across 3 batches with all 6 matched peers 0x1e5af0,
// 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH every run, plus 0x118700 MATCH on caller-order trials, 0
// caveats on 0x1e5bb0; control 75 at 1385/1382 B, +0x1f3; body unchanged): retail caller parameter order (`object_index`,
// `output`, `physics`, `definition`, `component_index`, `animation_state`, `speed_scale`, `value`, ...) across
// `0x1e5bb0`/`0x118700`/`0xdc5c0` ties 75 (`1385 B`; + preset `moved_away` + early return 102 at `1383 B`); `state_up`
// const reference, a `thiscall` inline rotation method on a vector struct, and a file-local `__forceinline` rotation
// helper re-binding `vector` into a local all tie 75 (`1385 B`; with `rotate_vector_170d70`'s body 82); re-binding
// `axis` into a local inside the rotation helper (alone, with `vector`, or returning `vector3f *`) drops `[ebp+4]`/
// `[ebp+8]` below `rotated.i` and `projection`, flipping all rotation `j`/`k` products (plus `rotated.i * axis.{j,k}`,
// `projection * axis.{j,k}`, and the side dots) copy-first at 214 (`1340 B`; capturing the returned pointer 218 at
// `1337 B`); typed physics mode getter + inline rate getter 129 (`1371 B`); `state_up` ahead of `rotated` 131
// (`1382 B`); file-local `__forceinline` rotation helpers with `j,k,i` or `i,j,k` component locals 151 each (`1388 B`;
// plain `static inline` stays out of line at 420), internal copy-in-out 161 (`1376 B`; plain `static inline` 434), and
// `in == out` self-copy guard 188 (`1375 B`; plain `static inline` 413). Body unchanged at 75.
// M3 lane GA r158 (25 untried compiled fast trials across 2 batches with all 6 matched peers 0x1e5af0, 0x1e6360,
// 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH and 0 caveats on 0x1e5bb0 every run; control 75 at 1385/1382 B,
// +0x1f3, 364/364 insns; body unchanged): existing `havok_component_get` + `bit_vector_test` + `has_graph()` +
// `channels[0].graph_tag_index` + `animation_id.valid()` ties 75 (`1385 B`, identical code; + both `cross3f_staged` +
// preset `moved_away` + early return 102 at `1383 B`); existing `bit_vector_set` on the four middle flag bits `1..4`
// alone (keeping bit 0 and bit 6 inline so lines 1..193 stay verbatim) 77 (`1385 B, +0x1f3`, flipping `old_cross.k`
// and `alignment.i`), same 77 with `havok_component_get`/`bit_vector_test`/`has_graph()`/`animation_id.valid()` or
// both `cross3f_staged`, 75 with `vector3f_assign` velocity, 78 with `component_time_step()`, 84 with
// `rotate_vector_170d70`, 105 with preset `moved_away`, and 133 (`1382 B`) without `state_up`; `bit_vector_set` on
// bits `0..4` 345 (`+0x3c`, breaking bit-0 fold), on bits `1..4` and `6` 341 (`1340 B, +0xbf`, dropping `[ebp+4]`/
// `[ebp+8]` below `rotated.i` and `projection`); existing `copy_vector` on the 7/8 entry copies 363/412 (`+0x21`,
// with `cross3f_staged` / `vector3f_assign` / `rotate_vector_170d70` / preset `moved_away` / `bit_vector_set` /
// without `state_up` / conditional pointer 353..402); conditional `vector3f const *` target pointer on the 75 base 186
// (`1357 B`); in-place `&state->forward` rotation with `previous` copy on the `state_up` base 214 (`1382 B`, frame
// `0xc`). Rotation j/k products still load the axis first at `+0x1f3`. Body unchanged at 75.
// AC775. The branch at +0x1f1 spans the longer turn. At +0x2a3 the rotation
// loads the axis first in the j and k products.
// Staged crosses on direction values 475, on goal copies 264, reusing one
// normal 176. A signed projection helper by value or by pointer 176/195.
// dot3f_kij for both sides 75, for both alignments 158. Snap bit through
// bit_vector_set 84, with bits 1 to 4 as well 86.
// In-place goal limit returning a snap 81, crossing predicate 194, applying
// a turned value 183, turn with output and snap result 176, turning a value
// through publication 198. Direct s_source_a fields or all typed inputs 75.
// Named source with animation read from state 129, with vector3f_scale
// on stored scale 133, also with component and channel accessors 133.
// M3 lane 8 r321 (H2M_FAST with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH each run; control 75
// at 1385/1382 B, +0x1f3, 72 rows marked differing). Forms: the moved_away dot alone through dot3f_kij 75 (identical
// code); the alignment dot alone through dot3f_kij 122 (retail's 1382 B, but the alignment sum takes k first and the
// cross loads swap sides); the alignment dot alone through basis_dot_xzy 146 (1364 B); the rotation as an axis, sine and
// cosine matrix (rotation_from_axis_sine_cosine) applied to the stored forward with vector3f_rotate_into_axes 416 (1186 B,
// first +0x2: both helpers stay out of line and the frame grows to 0x3c); the old side dot alone through dot3f_kij 74 (only
// the side-dot tail reorders, 71 rows marked; a one-point gain, not kept); the new side dot alone through dot3f_kij 76.
// The rotation's j and k products still load the axis first at +0x1f3. Body unchanged.
// The branch displacement differs at +0x1f3. The axis loads first in four products from
// +0x2a3. Component setters for the two axes 351, all four directions 432, all seven input
// records 420, also default velocity 478. Horizontal dot plus vertical term via dot_product2d
// or dot_product2d_stepwise on the two side dots 76/100, all four projections 101/160.
// Scaled velocity as an aggregate 204, vector3f_assign into a separate value 183 or into
// the sample 216, scaling the sample in a loop 225. The 216 uses eight j and k memory
// multiplies where retail uses four. The movement provider's channel_valid on the input
// or stored animation 129/140, with s_source_a 137/116. With vector3f_assign into velocity
// using a named scale or field reads, input animation 131/192, stored animation 145/208.
// M3 lane GA r163 (48 untried compiled fast trials across 4 batches + 911 s permuter search with 0x1e5af0, 0x1e6360,
// 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH and 0 caveats on 0x1e5bb0 every run, plus 0x146320 MATCH on
// rotate_vector_146320 trials; control 75 at 1385/1382 B, +0x1f3, 364/364 insns, al=41, mk=30; body unchanged):
// `bit_vector_set` on bits 1..4 + inline scalar setters on `s_physics_initial_state` ties 75 (`1385 B, al=40, mk=26`,
// fixing both `old_cross` `fwd.i * goal.{k,j}` products without dropping cast locals or adding trig locals; same 75
// with both `cross3f_staged`, `rotate_vector_146320`, 4 vector copy helpers + both `cross3f_staged`, or all 15 scalar
// setters; + `dot3f_kij` on `old_cross` side dot 74 at `al=38, mk=23`, -1 under bar, not kept; + preset `moved_away`
// 103 at `1383 B, al=39, mk=25`, + `dot3f_kij` 103 at `al=37, mk=22`; + `vector3f_assign` velocity 77; +
// `rotate_vector_170d70` 82; + all 15 scalar setters, 4 vector copy helpers, `vector3f_assign`, both `cross3f_staged`
// and `rotate_vector_146320` 77); `bit_vector_set` 1..4 + `vector3f_assign` + `dot3f_kij` on `old_cross` side dot 74
// (`al=39, mk=27`, -1 under bar); `bit_vector_set` 1..4 + `vector3f_assign` + both `cross3f_staged` 75, + `old_cross`
// via `cross3f_staged` + `rotate_vector_146320` 77; `bit_vector_set` 1..4 + inline vector/point copy helpers on 4 or 5
// vectors (including `facing_goal`) 77 (`rjk=0`), whereas wrapping `velocity` (`g_4687a4`) in that copy helper (on 5,
// 6, 7 or 8 vectors, with or without `bit_vector_set` 1..4) flips all 8 `[ebp+4]/[ebp+8]` rotation products plus
// `new_cross.i`'s `rot.k * goal.j` to copy-first by shifting the CSE-temp class down to `0x10008` (215 at `1338 B`);
// direct `s_biped_physics_output` parameter + `havok_component_get` 142 (with `bit_vector_set` 1..4 146; +
// `rotate_vector_146320` + preset `moved_away` 148), dropping `animation` cast local too + an inline mode getter 131
// (`1382 B`; + `bit_vector_test`/`has_graph()`/`animation_id.valid()`/`component_time_step()` 135, + `bit_vector_set`
// 1..4 138, + `dot3f_kij` on `old_cross` side dot 131); on the 75 base, a `b->k * a->j`-ordered cross helper, inline
// flag-mask methods for bits 1..4 + both `cross3f_staged`, ternary flag updates for bits 1..4, a versine-named rotation
// helper capturing `vector_k`, a plain 3-real record for `rotated`, a 2-vector orientation array, `thiscall` vector
// methods, reference-taking dot/cross helpers and a result-first reference cross helper all tie 75 (`1385 B`); a
// vector-j-only rotation helper 82, vector-i-only 170, `+=`-summed dot rotation 124 (`1382 B`), compound-assignment
// rotation 188, in/out rotation helper 212 (`+0x122`), `!(side_prod > 0.0f)` 102, `dot3f_kij` on `old_cross` side dot
// and `moved_away` preset 103 (`1383 B`), early-exit turn guards 171 (`1410 B`), goto to the rotated store 92, a
// 3-element velocity loop 122 (`1382 B`) and a 3-element rotation dot loop 164 (`1382 B`). A 911 s permuter run
// (`--fast --anneal --jobs 1`, 56 tries, 1 restart, reduced and full baseline both 72 differing insns) found no variant
// below 72. Rotation j/k products remain axis-first at `+0x1f3`. Body unchanged at 75.
// The branch displacement differs at +0x1f3. The axis loads first in four products from
// +0x2a3. Component setters for the two axes 351, all four directions 432, all seven input
// records 420, also default velocity 478. Horizontal dot plus vertical term via dot_product2d
// or dot_product2d_stepwise on the two side dots 76/100, all four projections 101/160.
// Scaled velocity as an aggregate 204, vector3f_assign into a separate value 183 or into
// the sample 216, scaling the sample in a loop 225. The 216 uses eight j and k memory
// multiplies where retail uses four. The movement provider's channel_valid on the input
// or stored animation 129/140, with s_source_a 137/116. With vector3f_assign into velocity
// using a named scale or field reads, input animation 131/192, stored animation 145/208.
// M3 lane 15 r235 (H2M_FAST with 0x1e5af0, 0x1e6360, 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0, all MATCH each run;
// control 75 at 1385/1382 B, +0x1f3). Combinations of earlier one-point forms: the old-cross side dot through dot3f_kij
// with the moved-away dot as (rotated, goal) 74 (1385 B); that with bit_vector_set on flag bits 1..4 76; with both
// crosses through cross3f_staged 74; with bit_vector_set and both staged crosses 76; with only the old cross staged 74.
// The four rotation j/k products still load the axis first at +0x1f3. Body unchanged.
// M3 lane GA r170 (58 untried compiled fast trials across 6 batches + 2 arena diagnostics, 0 caveats on 0x1e5bb0;
// control 75 at 1385/1382 B, +0x1f3, 364/364 insns; body unchanged): on the 75 base, a file-local pointer-returning
// rotation helper (capturing its return pointer), a file-local pointer-returning cross helper, `fabs(angle - 0.0f) <
// 0.0001f`, a file-local rotation helper with `cross_i` inlined, a file-local rotation helper with versine first, a
// file-local inline bit-1 test on `s_havok_component`, a filled POD mode union in `s_physics_initial_state`, and
// `__forceinline` dot/cross/rotation copies all tie 75 (`1385 B`); direct `alignment` dot 83 (`1391 B`), reverse
// `cross_k/j/i` rotation 92 (`1385 B`), a file-local inline channel-validity test 129 (`1371 B`), a file-local
// `(j+k)+i`-grouped rotation dot 129 (`1371 B`), a typed physics-component view with `havok_component_get` 133
// (`1382 B`; + `component_time_step()` 137), a file-local sine-and-cosine helper (sin-first or cos-first) 137
// (`1382 B`), double-precision angle product 152 (`1371 B`), `j/k/i`-staged stores or no-cross-locals rotation 177
// (`1375 B`), aggregate-cross rotation 190 (`1370 B`), `__forceinline` output-struct rotation 198 (`1397 B`; plain
// inline stays out of line at 418), in-place `scale_particle_vector_2b` on `movement` 200 (`1382 B`), direct tail
// dots 203 (`1382 B, +0x2`), direct cross rows 209 (`1389 B, +0x2`), a file-local inline angle-zero test 248
// (`1333 B`, drops `[ebp+4]/[ebp+8]` to `0x10008`), a file-local value-returning flag helper on bits 0..4 / all 6
// 357 / 350 (`+0x3a`), and a template 2-arg datum lookup 383 (`1358 B, +0x4`, out of line). Combined real inline
// accessors (`havok_component_get`, physics view, flag methods 0..4 + bit 6, channel validity, `component_time_step()`)
// score 77 (`1386 B`, moving `rotated.{i,j,k}` past `projection` without crossing `0x14008`; without
// `component_time_step()` 219 at `1336 B`), and adding 11 inline scalar setters, 4/7 input vector setters, both
// `cross3f_staged`, or cross-TU `rotate_vector_146320` all tie 77 (`1386 B`). Without `state_up` (direct `&state->up`,
// single-exit): cross-TU `rotate_vector_146320` 111 (`1393 B`), `dot3f_kij` on `old_cross` side dot 112 (`1393 B`),
// channel-validity test 92 (`1382 B`), combined accessors 113 (`1394 B`; + preset `moved_away` 110; + 11 scalar and 7
// vector setters 133, + `old_cross` staged + preset 170), `bit_vector_set` 1..4 + scalar setters 133 (`1382 B`, same
// with `old_cross` staged), pointer-returning rotation 134 (`1382 B`), sine-and-cosine helper 150 (`1397 B`), direct
// tail dots 190 (`1397 B`); on the reference-to-copy preset base, no-`vector_k` rotation 152 (`1382 B`) and
// `bit_vector_set` 1..4 188 (`1367 B`). Retail caller parameter order with direct typed `s_biped_physics_output *` and
// `s_animation_state *` parameters (dropping both cast locals; caller `0x118700` `MATCH` every run): with `state_up`
// 131 (`1382 B`), + `sine`/`cosine` locals 74 (`1385 B, mk=23`, -1 under bar and one-use trig locals, not kept), +
// `bit_vector_set` 1..4 134 (`1382 B`), direct output only 142 (`1397 B`; without `state_up` 145), without `state_up`
// 122 (`1382 B`; + preset `moved_away` 165; with reference-to-copy + preset 119 at `1385 B`). Non-folding 8-local
// 32-term arena diagnostics (not counted): 75 on the kept base, 123 without `state_up` + staged + preset. Rotation
// `j`/`k` products still load the axis first at `+0x1f3`. Body unchanged at 75.
// M3 lane 16 r283 (fast screen with 0x1e5af0 and 0x118700, MATCH each run; control 75 at 1385 B, +0x1f3). Reading of the
// last reassociation pass: the axis loads through the state's up pointer rank 0x10008 (i), 0x14008 (j) and 0x18008
// (k), the rotated copy's components about 0x11f00 to 0x11fa0, so the i product takes the vector first and the j and k
// products the axis first; retail takes the vector first in all three. Forms: the up pointer declared ahead of the
// rotated copy 131 (1382 B: the i products turn axis-first as well); the rotated copy declared after the rotation angle
// and the up pointer 155 (1396 B); the copy taken from the forward parameter 167 (1391 B); the two turning tests as
// nested ifs 75 (same code); the rotated vector declared at the function's top and assigned in place 75 (same code);
// the rotated vector set member by member 190 (1388 B). Body unchanged at 75.
// M3 lane GB r179 (12 untried compiled fast trials across 2 batches with all 6 matched peers 0x1e5af0, 0x1e6360,
// 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH every run, 0 caveats on 0x1e5bb0; control 75 at 1385/1382 B,
// +0x1f3; body unchanged): reusing the address-taken `movement` local for `rotated` (`angle` first, no `state_up`,
// or `scale * movement` velocity) 178 each (`1385 B`; without `scale` local 161; with preset `moved_away` 142 at
// `1383 B`; restoring `state_up` phase with a `sine` local 203 at `1382/1382 B`, confirming `movement.{j,k}` still
// rank below `[ebp+4]/[ebp+8]` even when `&movement` escapes to 0x1cd6c0); file-local rotation helper capturing both
// `j` and `k` locals 82 (`1385 B`; + preset `moved_away` + `dot3f_kij` on `old_cross` side dot 110 at `1383 B`);
// two-step `(j + k) + i` dot with `k` local 129 (`1371 B`) and with `j` and `k` locals 136 (`1371 B`); cross-first
// rotation with `k` local 214 (`1372 B, +0x2`). Rotation `j`/`k` products stay axis-first at `+0x1f3`. Body unchanged
// at 75.
// M3 lane GB r185 (14 untried compiled single-file fast trials with all 6 matched peers 0x1e5af0, 0x1e6360, 0x1e6120,
// 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH every run, 0 caveats on 0x1e5bb0; control 75 at 1385/1382 B, +0x1f3; body
// unchanged): commuted `scale * movement` velocity rows, `memcpy` for `rotated` initialization (alone or with final
// `state->forward` store), swapped `(cross, state_up)` side-dot arguments (alone or with `dot3f(&rotated,
// facing_goal)`), reversed `new_cross`-first side-dot product, and a file-local reference-taking rotation helper all
// tie 75 (`1385/1382 B, +0x1f3`); existing `basis_dot_xzy` on `old_cross` side dot only 77 and on both side dots 98
// (`1385 B`); direct early-return snap arm (`state->forward = *facing_goal; state->flags |= 32; return;`) 92 (`1385
// B`); sibling 0x1e68a0's direct bit-0 flag assignment (`state->flags = 1` / `= 0`) and `sinf`/`cosf` each score 116
// (`1382/1382 B, +0x1f3`); `fabsf`/`sinf`/`cosf` 134 (`1371 B`); direct `(*(dword *)(component + 4) & 2) == 0` flag-64
// test 387 (`1336 B, +0x3a`). Rotation `j`/`k` products stay axis-first at `+0x1f3`. Body unchanged at 75.
// M3 lane GA r191 (12 untried compiled single-file fast trials with all 6 matched peers 0x1e5af0, 0x1e6360, 0x1e6120,
// 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH and 0 caveats on 0x1e5bb0 every run; control 75 at 1385/1382 B, +0x1f3; body
// unchanged): top-level `const` on `state`/`animation`/`component`/`scale` + `0xffffu` mask (identical code) and
// file-local `vector3f::n[0..2]` tail dot/cross helpers both tie 75 (`1385/1382 B, +0x1f3`); `basis_dot_xzy` on
// `new_cross` side dot only (alone, with `dot3f_kij` on `old_cross` side dot, and with `dot3f_kij` on `moved_away` as
// well) 81 each (`1385 B`); a file-local rotation helper using `basis_dot_xzy` / `dot3f` / `dot3f_kij` for projection
// only 90 (`1385 B`) / 122 (`1372 B`) / 131 (`1382 B`); swapping both `cross3f` argument orders simultaneously 125
// (`1386 B`); a file-local flag-word member struct on `s_physics_initial_state` with inline bit setter on bits 1..4+6
// 304 (`1387 B, +0xbf`), on bits 0..4+6 353 (`1392 B, +0x3c`), and including bit 5 351 (`1392 B, +0x3c`). Rotation
// `j`/`k` products stay axis-first at `+0x1f3`. Body unchanged at 75.
// M3 lane GA r194 (12 untried compiled single-file fast trials with all 6 matched peers 0x1e5af0, 0x1e6360, 0x1e6120,
// 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH and 0 caveats on 0x1e5bb0 every run; control 75 at 1385/1382 B, +0x1f3; body
// unchanged): a file-local stepwise `(j+i)+k` dot helper on `moved_away` alone scores 70 (`1385 B, +0x1f3`, matching
// six `moved_away` dot instructions; -5 under keep bar and one-caller helper, NOT kept); a file-local stepwise
// `(k+j)+i` dot helper on both side dots, a file-local non-staged `a`-first cross helper, and an early return on the
// animation guard all tie 75 (`1385 B, +0x1f3`); explicit `state->flags = state->flags | 32` with `(double)rotation`
// trig casts 87 (`1385 B`); a file-local non-staged `k,j,i`-storing cross helper 132 (`1373 B`); staged velocity
// component locals 134 (`1382 B`); a file-local rotation helper capturing both `vector_i` and `vector_k` 170 (`1375
// B`); stepwise `(k+j)+i` dot on all four tail dots 191 (`1347 B`); `!landing` first in the animation guard 229 (`1388
// B, +0x0`); single combined flag `|=` 381 (`1357 B, +0x5`) and dropping `else &= ~bit` after `state->flags = 0` 396
// (`1329 B, +0x3c`). Rotation `j`/`k` products stay axis-first at `+0x1f3`. Body unchanged at 75.
// M3 lane 13 r258 (fast screens; control 75 at 1385/1382 B, first +0x1f3). Reading of the operand ranks: the
// axis's j and k reads go through a shared address and take even ranks only, so retail's order needs the
// rotated copy numbered about 262 symbols later: a symbol count, not a spelling. Forms: a two-way pointer to the
// state's forward vector read for the copy, the tests and the store, with the snap arm storing the goal and
// returning, 141 (1382 B); that with the moved-away flag preset 166, with the up pointer declared first 166, with
// the snap arm returning the global's rate 141 (same code), with the new cross through the existing cross3f_staged
// 152, with the sine and cosine named 141 (same code), with the preset flag and the named sine and cosine 166.
// Body unchanged at 75.
// M3 lane GA r197 (10 untried compiled clean single-file fast trials with all 6 matched peers 0x1e5af0, 0x1e6360,
// 0x1e6120, 0x1e54d0, 0x1eb640 and 0x1cd6c0 MATCH and 0 caveats on 0x1e5bb0 every run; control 75 at 1385/1382 B,
// +0x1f3; body unchanged): a file-local stepwise `(i+j)+k` dot helper on `moved_away` alone scores 74 (`1385 B,
// +0x1f3`, -1 under keep bar and one-caller helper, NOT kept); existing `basis_dot_xzy` on `moved_away` alone,
// explicit `state->flags = state->flags | 32` alone, and split `if`/`else if` snap arms all tie 75 (`1385 B, +0x1f3`);
// `(double)rotation` trig casts alone 87 (`1385 B`); inline `moved_away` expression first in `||` 109 (`1375 B`);
// `!(alignment <= 0.5f)` with `0.0f >=` side product 128 (`1389 B`); a `vector3f *` pointer to `state->forward`
// keeping `state_up` and the single exit 133 (`1382 B`); a file-local separate-input/output rotation helper without
// copying `state->forward` into `rotated` first 212 (`1399 B, +0x122`); and copying `movement` into `state->velocity`
// followed by existing `scale_particle_vector_2b` 222 (`1361 B`). Rotation `j`/`k` products stay axis-first at
// `+0x1f3`. Body unchanged at 75.
// @retail 0x1e5bb0
void function_1e5bb0(s_biped_physics_output *output, void *physics, void *animation_state, real speed_scale,
 long component_index, long object_index, void const *definition, long value, bool b, bool turning,
 bool c, bool landing, bool d, bool grounded, bool e, bool f, real gravity, real boost,
 vector3f const *control, point3f const *position, vector3f const *forward, vector3f const *up,
 vector3f const *facing_goal, vector3f const *facing, vector3f const *ground_velocity, long material)
{
 s_physics_initial_state *state = (s_physics_initial_state *)output;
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
 if (d) state->flags |= 2; else state->flags &= ~2;
 if (grounded) state->flags |= 4; else state->flags &= ~4;
 if (e) state->flags |= 8; else state->flags &= ~8;
 if (f) state->flags |= 16; else state->flags &= ~16;
 if (!((bool)((*(dword *)(component + 4) >> 1) & 1))) state->flags |= 64;
 else state->flags &= ~64;
 state->gravity = gravity;
 state->boost = boost;
 state->control = *control;
 state->position = *position;
 state->forward = *forward;
 state->up = *up;
 state->facing = *facing;
 state->facing_goal = *facing_goal;
 state->ground_velocity = *ground_velocity;
 state->material = material;
 state->velocity = *g_4687a4;
 state->speed = 4.8f;
 state->field_148 = 0.0f;
 state->enabled = false;
 if (animation->graph_tag_index != NONE && *(long *)animation != NONE &&
  *(short *)((byte *)animation + 6) != NONE && !landing)
 {
  vector3f movement;
  real angle;
  animation->movement_rate_get(object_index, &movement, &angle);
  real scale = state->scale;
  state->velocity.i = movement.i * scale;
  state->velocity.j = movement.j * scale;
  state->velocity.k = movement.k * scale;
  if (!(fabs(angle) < 0.0001f))
  {
   vector3f rotated = state->forward;
   real rotation = angle * g_510c54->rate;
   vector3f const *state_up = &state->up;
   function_x84d9e8(&rotated, state_up, (real)sin(rotation), (real)cos(rotation));
   if (c && turning)
   {
    real alignment = dot3f(facing_goal, &state->forward);
    if (alignment > 0.5f)
    {
     vector3f old_cross, new_cross;
     cross3f(facing_goal, &state->forward, &old_cross);
     cross3f(facing_goal, &rotated, &new_cross);
     bool moved_away = alignment > 0.99f && alignment > dot3f(facing_goal, &rotated);
     if (dot3f(state_up, &old_cross) * dot3f(state_up, &new_cross) <= 0.0f || moved_away)
     {
      rotated = *facing_goal;
      state->flags |= 32;
     }
    }
   }
   state->forward = rotated;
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
