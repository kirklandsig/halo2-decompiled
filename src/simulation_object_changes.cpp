// @flags /O2 /arch:SSE /Gr
/* What of an object is sent to the other machines of a network game: this file compares the object with the
   state that was last kept of it and finds the parts that changed, and compares two states at the precision
   they are sent with. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include <math.h>
#include <string.h>

/* Position, axis and velocity components count as equal when they differ by less than this. */
#define k_real_epsilon 0.0001f

/* Positions are clamped to the world bounds before comparison. */
struct s_position_bounds
{
	byte unknown00[0x34];
	real x_min;
	real x_max;
	real y_min;
	real y_max;
	real z_min;
	real z_max;
};

/* The state of an object that all entity types of objects share. An update has a flag for each part of it:
   0x1    flag: whether the object is dead
   0x2    position
   0x4    forward and up
   0x8    scalar: the scale, 0 to 10
   0x10   vector_a: the linear velocity, at most 350
   0x20   vector_b: the angular velocity, at most 30
   0x40   bounded_a: the body vitality, -1 to 1, and whether it may recharge now
   0x80   bounded_b: the shield vitality, 0 to 3, and whether it may recharge now
   0x100  count and bytes: the damage states of the model's regions
   0x200  tag_value, broken_constraint_mask and loosened_constraint_mask: the number of the model's constraints, and masks of the broken and
          the loosened ones */
struct s_object_state
{
	point3f position;
	vector3f forward;
	vector3f up;
	real scalar;
	vector3f vector_a;
	vector3f vector_b;
	real bounded_a;
	bool bounded_a_flag;
	byte unknown45[3];
	real bounded_b;
	bool bounded_b_flag;
	bool flag;
	byte unknown4e[2];
	byte count;
	byte bytes[16];
	byte tag_value;
	word broken_constraint_mask;
	word loosened_constraint_mask;
};

/* The object fields that are compared, under the names they have in s_object_state. selector_a and
   selector_b count the ticks for which the vitality does not recharge. Bit 2 of vitality_status is set when
   the object is dead. */
struct s_object_replicated_fields_view
{
	dword tag_index;
	byte unknown04[0x10];
	long parent_index;
	byte unknown18[0x4c];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f vector_a;
	vector3f vector_b;
	real scalar;
	byte unknownac[0x3c];
	word broken_constraint_mask;
	word loosened_constraint_mask;
	byte unknowne4[8];
	real bounded_a;
	real bounded_b;
	byte unknownf4[0x10];
	short selector_b;
	short selector_a;
	byte unknown108[2];
	byte vitality_status;
	byte unknown10b[0xd];
	short regions_size;
	short regions_offset;
};

/* child_tag_index identifies the model used by the object definition. */
struct s_object_state_definition_view
{
	byte unknown00[0x38];
	long child_tag_index;
};

/* The first damage entry of the model holds the constraint count at +0xe0. */
struct s_model_constraint_info_view
{
	byte unknown00[0x60];
	long count;
	byte *entries;
};

#define OBJECT(index) (*(s_object_replicated_fields_view **)((byte *)g_object_headers->data + 8 + ((index) & 0xffff) * 12))

#define PIN_REAL(value, minimum, maximum) ((minimum) > (value) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

// Shortens a vector that is longer than the limit to that length.
static void scale_vector(vector3f *v, real limit_squared, real limit)
{
	real length_squared = v->k * v->k + v->j * v->j + v->i * v->i;
	if (length_squared > limit_squared)
	{
		real scale = limit / (real)sqrt(length_squared);
		v->i = v->i * scale;
		v->j = v->j * scale;
		v->k = v->k * scale;
	}
}

class c_object_type_definition;

#define CLOSE(a, b) (fabs((a) - (b)) < k_real_epsilon)

// Updates the saved state for the requested fields and returns a mask of differences. Attached objects
// skip position and axes. Region and constraint comparisons each require matching counts.
// The definition parameter is unused.
// @retail 0xa5e70
long simulation_object_collect_changes(long object_index, long flags, long state_pointer, c_object_type_definition const *definition)
{
	s_object_state *state = (s_object_state *)state_pointer;
	s_object_replicated_fields_view *object = OBJECT(object_index);
	long changed = 0;

	if (flags & 0x1)
	{
		bool value = (object->vitality_status >> 2) & 1;
		if (state->flag != value)
		{
			state->flag = value;
			changed = 1;
		}
	}

	if (object->parent_index == NONE)
	{
		if (flags & 0x2)
		{
			s_position_bounds *bounds = (s_position_bounds *)g_loaded_level_section;
			point3f position;
			position.x = PIN_REAL(object->position.x, bounds->x_min, bounds->x_max);
			position.y = PIN_REAL(object->position.y, bounds->y_min, bounds->y_max);
			position.z = PIN_REAL(object->position.z, bounds->z_min, bounds->z_max);
			if (!(CLOSE(state->position.x, position.x) && CLOSE(state->position.y, position.y) && CLOSE(state->position.z, position.z)))
			{
				state->position = position;
				changed |= 2;
			}
		}

		if (flags & 0x4)
		{
			if (!(CLOSE(state->forward.i, object->forward.i) && CLOSE(state->forward.j, object->forward.j) && CLOSE(state->forward.k, object->forward.k)
				&& CLOSE(state->up.i, object->up.i) && CLOSE(state->up.j, object->up.j) && CLOSE(state->up.k, object->up.k)))
			{
				state->forward = object->forward;
				state->up = object->up;
				changed |= 4;
			}
		}
	}

	if (flags & 0x8)
	{
		real scalar = PIN_REAL(object->scalar, 0.f, 10.f);
		if (state->scalar != scalar)
		{
			state->scalar = scalar;
			changed |= 8;
		}
	}

	if (flags & 0x10)
	{
		vector3f vector = object->vector_a;
		scale_vector(&vector, 122500.f, 350.f);
		if (!(CLOSE(state->vector_a.i, vector.i) && CLOSE(state->vector_a.j, vector.j) && CLOSE(state->vector_a.k, vector.k)))
		{
			state->vector_a = vector;
			changed |= 0x10;
		}
	}

	if (flags & 0x20)
	{
		vector3f vector = object->vector_b;
		scale_vector(&vector, 900.f, 30.f);
		if (!(CLOSE(state->vector_b.i, vector.i) && CLOSE(state->vector_b.j, vector.j) && CLOSE(state->vector_b.k, vector.k)))
		{
			state->vector_b = vector;
			changed |= 0x20;
		}
	}

	if (flags & 0x40)
	{
		real bounded = PIN_REAL(object->bounded_a, -1.f, 1.f);
		bool selector = object->selector_a == 0;
		if (state->bounded_a != bounded || state->bounded_a_flag != selector)
		{
			state->bounded_a = bounded;
			state->bounded_a_flag = selector;
			changed |= 0x40;
		}
	}

	if (flags & 0x80)
	{
		real bounded = PIN_REAL(object->bounded_b, 0.f, 3.f);
		bool selector = object->selector_b == 0;
		if (state->bounded_b != bounded || state->bounded_b_flag != selector)
		{
			state->bounded_b = bounded;
			state->bounded_b_flag = selector;
			changed |= 0x80;
		}
	}

	if (flags & 0x100)
	{
		s_object_replicated_fields_view *current = OBJECT(object_index);
		// The volatile read of the region offset matches the original's code.
		signed char *entry = (signed char *)current + *(short volatile *)&current->regions_offset;
		long count = current->regions_size / 10;
		if (state->count == count && count > 0)
		{
			byte *bytes = state->bytes;
			// Skip two bytes per region, then compare the second byte of each eight-byte record.
			entry += count * 2 + 1;
			for (long n = count; n > 0; n--)
			{
				if (*bytes != *entry)
				{
					*bytes = *entry;
					changed |= 0x100;
				}
				entry += 8;
				bytes++;
			}
		}
	}

	if (flags & 0x200)
	{
		s_object_state_definition_view *definition = (s_object_state_definition_view *)g_tag_instances[object->tag_index & 0xffff].bytes;
		long value = 0;
		if (definition->child_tag_index != NONE)
		{
			s_model_constraint_info_view *child = (s_model_constraint_info_view *)g_tag_instances[definition->child_tag_index & 0xffff].bytes;
			if (child->count > 0)
			{
				value = *(long *)(child->entries + 0xe0);
			}
		}

		if (state->tag_value == value)
		{
			word state_words = state->broken_constraint_mask;
			word object_words = object->broken_constraint_mask;
			if (state_words != object_words || state->loosened_constraint_mask != object->loosened_constraint_mask)
			{
				// A difference counts even if the saved masks already include every broken or loose constraint.
				state->broken_constraint_mask = object_words | state_words;
				state->loosened_constraint_mask |= object->loosened_constraint_mask;
				changed |= 0x200;
			}
		}
	}

	return changed;
}

byte simulation_positions_close(long bits, real const *a, real const *b);
bool forward_and_up_match(vector3f const *up_a, vector3f const *a, vector3f const *up_b, vector3f const *b);
bool __fastcall vectors_match_when_encoded(vector3f const *a, vector3f const *b, real lo, real hi, long bits);

// Compares motion, scale and vitality at transmission precision. Even after a mismatch, both states
// lose all these values and the smoothed motion (0x28 bytes at +0x68). Flags, regions and constraints
// are neither compared nor cleared.
// @retail 0xa7180
bool simulation_object_states_match(long state_a, long state_b, c_object_type_definition const *definition)
{
    s_object_state *a = (s_object_state *)state_a;
    s_object_state *b = (s_object_state *)state_b;
    bool result = simulation_positions_close(16, (real const *)&a->position, (real const *)&b->position);
    b->position = *g_real_math_origin3d;
    a->position = b->position;
    result = result && forward_and_up_match(&a->forward, &a->up, &b->forward, &b->up);
    b->forward = *g_real_math_zero_vector3d;
    a->forward = *g_real_math_zero_vector3d;
    b->up = *g_real_math_zero_vector3d;
    a->up = *g_real_math_zero_vector3d;
    result = result && fabs(b->scalar - a->scalar) < 0.07874015718698502f;
    b->scalar = 0.0f;
    a->scalar = 0.0f;
    result = result && vectors_match_when_encoded(&a->vector_a, &b->vector_a, 0.03f, 350.0f, 10);
    b->vector_a = *g_real_math_zero_vector3d;
    a->vector_a = *g_real_math_zero_vector3d;
    result = result && vectors_match_when_encoded(&a->vector_b, &b->vector_b, 0.03f, 30.0f, 8);
    b->vector_b = *g_real_math_zero_vector3d;
    a->vector_b = *g_real_math_zero_vector3d;
    result = result && fabs(b->bounded_a - a->bounded_a) < 0.007874015718698502f;
    b->bounded_a = 0.0f;
    a->bounded_a = 0.0f;
    result = result && fabs(b->bounded_b - a->bounded_b) < 0.011811023578047752f;
    b->bounded_b = 0.0f;
    a->bounded_b = 0.0f;
    memset((byte *)a + 0x68, 0, 0x28);
    memset((byte *)b + 0x68, 0, 0x28);
    return result;
}
