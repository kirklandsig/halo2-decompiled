// @flags /O2 /arch:SSE /Gr
/* BIPED_CAMERA_PITCH.CPP: a unit's camera, moved towards its definition's offset
   as the unit looks down (for unit_get_eye_position) */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include "slot_handler.h"
#include <math.h>

/* the unit as this file reads it */
struct s_unit_camera_object
{
	long definition_index;
	byte unknown004[0x116 - 0x4];
	short node_matrices_offset;
	byte unknown118[0x3c8 - 0x118];
	bool has_head_offset;
	byte unknown3c9[3];
	point3f head_offset;
};

struct s_unit_camera_object_header
{
	byte unknown00[8];
	s_unit_camera_object *object;
};

/* the unit's tag */
struct s_unit_camera_definition
{
	byte unknown000[0x224];
	real pitch_minimum;
	real pitch_maximum;
	real forward_movement_scale;
	real side_movement_scale;
	real vertical_movement_scale;
	real exclusion_distance;
};

#define CAMERA_OBJECT(index) (((s_unit_camera_object_header *)g_object_headers->data)[(index) & 0xffff].object)
#define CAMERA_DEFINITION(index) ((s_unit_camera_definition *)g_tag_instances[(index) & 0xffff].bytes)

extern vector2f *g_real_math_unit_i2d;

bool vectors_are_orthonormal(vector3f const *forward, vector3f const *up);
real curve_evaluate_transition(real x, short curve);

static inline real normalize2d(vector2f *v)
{
	real m = (real)sqrt(v->i * v->i + v->j * v->j);
	if (!(fabs(m) < 0.0001f))
	{
		real inv = 1.f / m;
		v->i = v->i * inv;
		v->j = v->j * inv;
		return m;
	}
	return 0.f;
}

static inline real dot_product2d(vector2f const *a, vector2f const *b)
{
	return a->i * b->i + a->j * b->j;
}

// Finds horizontal forward and left vectors, using the up vector when looking straight up or down.
// @retail 0xde080
void biped_camera_get_horizontal_axes(vector3f const *forward, vector3f const *up, vector2f *forward2d, vector2f *left2d)
{
	*forward2d = *(vector2f const *)forward;
	if (normalize2d(forward2d) == 0.0f)
	{
		*forward2d = *(vector2f const *)up;
		if (forward->k > 0.0f)
		{
			forward2d->i = -forward2d->i;
			forward2d->j = -forward2d->j;
		}
		if (normalize2d(forward2d) == 0.0f)
			*forward2d = *g_real_math_unit_i2d;
	}
	left2d->i = -forward2d->j;
	left2d->j = forward2d->i;
}

// Moves the eye toward the saved head offset according to downward pitch and the camera movement scales.
// @retail 0xdf380
void biped_camera_apply_pitch_offset(long unit_index, point3f *position, vector3f *forward, vector3f *up)
{
	s_unit_camera_object *unit = CAMERA_OBJECT(unit_index);
	s_unit_camera_definition *definition = CAMERA_DEFINITION(unit->definition_index);

	vectors_are_orthonormal(forward, up);
	if (definition->pitch_maximum > definition->pitch_minimum)
	{
		real range = definition->pitch_maximum - definition->pitch_minimum;
		real pitch;
		real t;

		if (-1.0f >= forward->k)
			pitch = 1.5707964f;
		else if (0.0f > forward->k)
			pitch = 1.5707964f - (real)acos(-forward->k);
		else
			pitch = 0.0f;

		t = (pitch - definition->pitch_minimum) / range;
		if (0.0f > t)
			t = 0.0f;
		else if (t > 1.0f)
			t = 1.0f;
		t = curve_evaluate_transition(t, 5);

		if (t > 0.0f && unit->has_head_offset)
		{
			vector2f forward2d;
			vector2f left2d;
			point3f *origin;
			vector3f offset;
			point3f local;
			point3f target;
			vector3f delta;

			biped_camera_get_horizontal_axes(forward, up, &forward2d, &left2d);
			origin = &object_node_matrix(object_get(unit_index), 0)->position;
			offset.i = position->x - origin->x;
			offset.j = position->y - origin->y;
			offset.k = position->z - origin->z;
			local.x = dot_product2d(&forward2d, (vector2f const *)&offset);
			local.y = dot_product2d(&left2d, (vector2f const *)&offset);
			local.z = offset.k;

			target = unit->head_offset;
			target.x = target.x > definition->exclusion_distance ? target.x : definition->exclusion_distance;
			delta.i = target.x - local.x;
			delta.j = target.y - local.y;
			delta.k = target.z - local.z;
			delta.i = definition->forward_movement_scale * delta.i * t;
			delta.j = definition->side_movement_scale * delta.j * t;
			delta.k = definition->vertical_movement_scale * delta.k * t;

			position->x += forward2d.i * delta.i + left2d.i * delta.j;
			position->y += forward2d.j * delta.i + left2d.j * delta.j;
			position->z += delta.k;
		}
	}
	vectors_are_orthonormal(forward, up);
}
