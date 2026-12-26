// @flags /O2 /arch:SSE /Gr
// Looking down draws the eye toward the camera marker, or the head if the marker is absent.

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "vector2f_products.h"
#include "bitstream_vectors.h"
#include "unit_record.h"
#include "object_tag_definitions.h"
#include "slot_handler.h"
#include <math.h>
#include "biped_camera_pitch.h"
#include "actor_behavior_formation.h"
#include "orthonormal_vectors.h"
#include "curve_tables.h"

enum
{
	_camera_pitch_curve = 5  // _transition_curve_cosine eases the movement at both ends.
};

#define k_camera_pitch_straight_down 1.5707964f

// The port uses this helper name to preserve the rounding of its return value.
static inline real normalize2d(vector2f *axis)
{
	real length = (real)sqrt(axis->i * axis->i + axis->j * axis->j);
	if (!(fabs(length) < k_real_epsilon))
	{
		real inverse_length = 1.f / length;
		axis->i = axis->i * inverse_length;
		axis->j = axis->j * inverse_length;
		return length;
	}
	return 0.f;
}

// For a nearly vertical view, uses the horizontal part of up as forward, reversing it when looking up.
// If both horizontal projections are shorter than 0.0001, falls back to the positive x axis.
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

// Downward pitch in radians controls the blend toward the saved camera offset.
// The exclusion distance sets the minimum forward component in the root's horizontal frame.
// @retail 0xdf380
void biped_camera_apply_pitch_offset(long unit_index, point3f *position, vector3f *forward, vector3f *up)
{
	s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(unit_index);
	s_biped_definition *definition = (s_biped_definition *)g_tag_instances[biped->definition_index & 0xffff].bytes;

	vectors_are_orthonormal(forward, up);
	if (definition->biped.camera_interpolation_end > definition->biped.camera_interpolation_start)
	{
		real range = definition->biped.camera_interpolation_end - definition->biped.camera_interpolation_start;
		real pitch;
		real blend;

		if (-1.0f >= forward->k)
			pitch = k_camera_pitch_straight_down;
		else if (0.0f > forward->k)
			pitch = k_camera_pitch_straight_down - (real)acos(-forward->k);
		else
			pitch = 0.0f;

		blend = (pitch - definition->biped.camera_interpolation_start) / range;
		if (0.0f > blend)
			blend = 0.0f;
		else if (blend > 1.0f)
			blend = 1.0f;
		blend = curve_evaluate_transition(blend, _camera_pitch_curve);

		if (blend > 0.0f && biped->has_camera_offset)
		{
			vector2f forward2d;
			vector2f left2d;
			point3f *origin;
			vector3f offset;
			point3f local;
			point3f target;
			vector3f delta;

			// Measure the eye in the same horizontal frame as biped_camera_update_offset.
			biped_camera_get_horizontal_axes(forward, up, &forward2d, &left2d);
			origin = &object_node_matrix(object_get(unit_index), 0)->position;
			offset.i = position->x - origin->x;
			offset.j = position->y - origin->y;
			offset.k = position->z - origin->z;
			local.x = dot_product2d(&forward2d, (vector2f const *)&offset);
			local.y = dot_product2d(&left2d, (vector2f const *)&offset);
			local.z = offset.k;

			// Limit the target before scaling the correction along each axis.
			target = biped->camera_head_offset;
			target.x = target.x > definition->biped.camera_exclusion_distance
				? target.x : definition->biped.camera_exclusion_distance;
			delta.i = target.x - local.x;
			delta.j = target.y - local.y;
			delta.k = target.z - local.z;
			delta.i = definition->biped.camera_forward_movement_scale * delta.i * blend;
			delta.j = definition->biped.camera_side_movement_scale * delta.j * blend;
			delta.k = definition->biped.camera_vertical_movement_scale * delta.k * blend;

			position->x += forward2d.i * delta.i + left2d.i * delta.j;
			position->y += forward2d.j * delta.i + left2d.j * delta.j;
			position->z += delta.k;
		}
	}
	vectors_are_orthonormal(forward, up);
}
