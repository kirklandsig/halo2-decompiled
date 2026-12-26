// @flags /O2 /Gr /arch:SSE
/* Tests points and lines against a collection of collision shapes: spheres, cylinders and prisms.
   Start at collision_find_deepest_penetration for points or collision_trace_shapes for lines.
   The file also places particle emitters and reads a few of their settings. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "matrix_transform.h"
#include "vector_products.h"
#include "globals.h"
#include <float.h>
#include <math.h>
#include "render_light_setup.h"
#include "matrix_products.h"
#include "collision_shape_tests.h"
#include "effects.h"

#define k_real_epsilon 0.0001f

enum
{
	_collision_shape_sphere = 0,
	_collision_shape_cylinder,
	_collision_shape_prism,
	k_collision_shape_type_count
};

// Use the same two axes and winding as the stored polygon.
PRIVATE void prism_project(real const *point, short axis, byte side, point2f *out)
{
	out->x = point[g_projection_axis_order_table[side + axis * (long)k_prism_projection_side_count][0]];
	out->y = point[g_projection_axis_order_table[side + axis * (long)k_prism_projection_side_count][1]];
}

// Tells whether a point lies inside the cylinder, including its flat ends but excluding its curved side.
// Depth and the tangent plane refer to the curved side. Near the axis the normal defaults to straight up
// and depth is the full radius.
// @retail 0x245bd0
bool collision_point_is_in_cylinder(
	point3f const *point,
	s_cylinder_shape const *cylinder,
	plane3f *plane,
	real *depth)
{
	vector3f offset;
	vector3d_from_points3d(&cylinder->origin, point, &offset);
	real axis_dot_offset = dot3f(&cylinder->vector, &offset);
	if (axis_dot_offset >= g_math_real_zero)
	{
		real axis_length_squared = length_sq3f(&cylinder->vector);
		if (axis_length_squared >= axis_dot_offset)
		{
			real offset_length_squared = length_sq3f(&offset);
			if (offset_length_squared * axis_length_squared - axis_dot_offset * axis_dot_offset <
				cylinder->radius * cylinder->radius * axis_length_squared)
			{
				if (axis_length_squared > g_math_real_zero)
				{
					real axial_fraction = axis_dot_offset / axis_length_squared;
					vector3f axial_offset;
					axial_offset.i = cylinder->vector.i * axial_fraction;
					axial_offset.j = cylinder->vector.j * axial_fraction;
					axial_offset.k = cylinder->vector.k * axial_fraction;
					plane->i = offset.i - axial_offset.i;
					plane->j = offset.j - axial_offset.j;
					plane->k = offset.k - axial_offset.k;
				}
				else
				{
					plane->n = offset;
				}
				real radial_distance = vector3f_normalize_get_length(&plane->n);
				if (radial_distance == 0.f)
				{
					plane->i = 0.f;
					plane->j = 0.f;
					plane->k = 1.f;
				}
				plane->d = dot3f((vector3f const *)&cylinder->origin, &plane->n) + cylinder->radius;
				*depth = cylinder->radius - radial_distance;
				return true;
			}
		}
	}
	return false;
}

PRIVATE inline real shape_cross2d(point2f const *first, point2f const *second)
{
	return first->x * second->y - first->y * second->x;
}

// Tells whether a point lies inside the prism. The base and polygon edges count as inside, but the outer
// face itself is excluded. A hit returns the outer plane and the depth below it.
// @retail 0x245d80
bool collision_point_is_in_prism(
	s_prism_shape const *prism,
	point3f const *point,
	real *depth,
	plane3f *outer_plane)
{
	real height = plane_distance_to_point(&prism->plane, point);
	if (height >= 0.f && prism->thickness > height)
	{
		// Drop the point onto the base before testing the winding at each edge.
		real offset = 0.f - height;
		real plane_point[3];
		plane_point[0] = offset * prism->plane.i + point->x;
		plane_point[1] = prism->plane.j * offset + point->y;
		plane_point[2] = prism->plane.k * offset + point->z;
		point2f projected_point;
		prism_project(plane_point, prism->axis, prism->side, &projected_point);
		long count = prism->point_count;
		long i = 0;
		if (count > 0)
		{
			do
			{
				point2f const *edge_start = &prism->points[i];
				point2f to_start;
				vector2d_from_points2d(&projected_point, edge_start, &to_start);
				long next = (i + 1 >= count) ? 0 : i + 1;
				point2f const *edge_end = &prism->points[next];
				point2f to_end;
				vector2d_from_points2d(&projected_point, edge_end, &to_end);
				if (0.f > shape_cross2d(&to_start, &to_end))
				{
					return false;
				}
				i++;
			}
			while (i < count);
		}
		outer_plane->n = prism->plane.n;
		outer_plane->d = prism->plane.d + prism->thickness;
		*depth = prism->thickness - height;
		return true;
	}
	return false;
}

/* the shape in which a point lies deepest, the depth, and the plane of its outer face there */
struct s_shape_result
{
	s_shape_header header;
	real depth;
	byte unknown14[0xc];
	plane3f plane;
};

// In the sphere tests, the scale factor comes first only for the j component to match the original's code.
PRIVATE inline void shape_scale3d(vector3f const *vector, real scale, vector3f *result)
{
	result->i = vector->i * scale;
	result->j = scale * vector->j;
	result->k = vector->k * scale;
}

PRIVATE inline real shape_square_sum(real const &first, real const &second)
{
	real square = first * first;
	square += second * second;
	return square;
}

/* Tells whether a point is inside a sphere, and gives its depth and the plane that touches the sphere at the
   nearest place. For the center that is taken to be straight up. */
PRIVATE inline bool shape_sphere_point(s_sphere_shape const *sphere, point3f const *point, plane3f *plane, real *depth)
{
	vector3f offset;
	vector3d_from_points3d(&sphere->center, point, &offset);
	real distance_squared = shape_square_sum(offset.i, offset.k);
	distance_squared += offset.j * offset.j;
	if (sphere->radius * sphere->radius > distance_squared)
	{
		real distance = (real)sqrt(distance_squared);
		if (distance > g_math_real_zero)
		{
			real scale = 1.f / distance;
			shape_scale3d(&offset, scale, &plane->n);
		}
		else
		{
			plane->i = 0.f;
			plane->j = 0.f;
			plane->k = 1.f;
		}
		plane->d = dot3f((vector3f const *)&sphere->center, &plane->n) + sphere->radius;
		*depth = sphere->radius - distance;
		return true;
	}
	return false;
}

PRIVATE inline void shape_copy_header(s_shape_header const *source, s_shape_header *out)
{
	out->object_index = source->object_index;
	out->bsp_key = source->bsp_key;
	out->surface_index = source->surface_index;
	out->surface_flags = source->surface_flags;
	out->breakable_index = source->breakable_index;
	out->material_index = source->material_index;
}

// Finds the shape in which a point lies deepest. Returns false and leaves the result alone if the point is
// outside all of them.
// @retail 0x245ef0
bool collision_find_deepest_penetration(s_collision_shape_collection const *shapes, point3f const *point, s_shape_result *result)
{
	short best_type = NONE;
	short best_index = NONE;
	real best_depth = -FLT_MAX;
	plane3f best_plane;
	for (short type = _collision_shape_sphere; type < k_collision_shape_type_count; type++)
	{
		for (short index = 0; index < shapes->counts[type]; index++)
		{
			real depth;
			plane3f plane;
			if ((type == _collision_shape_sphere &&
					shape_sphere_point(&shapes->spheres[index], point, &plane, &depth)) ||
				(type == _collision_shape_cylinder &&
					collision_point_is_in_cylinder(point, &shapes->cylinders[index], &plane, &depth)) ||
				(type == _collision_shape_prism &&
					collision_point_is_in_prism(&shapes->prisms[index], point, &depth, &plane)))
			{
				if (depth > best_depth)
				{
					best_type = type;
					best_index = index;
					best_depth = depth;
					best_plane = plane;
				}
			}
		}
	}

	if (best_type != NONE)
	{
		result->depth = best_depth;
		result->plane = best_plane;
		switch (best_type)
		{
		case _collision_shape_sphere:
			shape_copy_header(&shapes->spheres[best_index].header, &result->header);
			break;
		case _collision_shape_cylinder:
			shape_copy_header(&shapes->cylinders[best_index].header, &result->header);
			break;
		case _collision_shape_prism:
			shape_copy_header(&shapes->prisms[best_index].header, &result->header);
			break;
		}
		return true;
	}
	return false;
}

// The cylinder and slab tests sum the products from Z to X.
PRIVATE inline real shape_dot_reverse(vector3f const *first, vector3f const *second)
{
	return first->k * second->k + first->j * second->j + first->i * second->i;
}

// Finds the first hit on a sphere as a fraction of the segment. A start inside or on the sphere counts
// immediately. The normal points from the center toward the hit and defaults to straight up near the center.
// @retail 0x2461a0
bool collision_trace_sphere(
	s_sphere_shape const *sphere,
	point3f const *start,
	plane3f *plane,
	vector3f const *direction,
	real *hit_fraction)
{
	bool result = false;
	vector3f to_center;
	vector3d_from_points3d(start, &sphere->center, &to_center);
	real radius_squared = sphere->radius * sphere->radius;
	real quadratic_c = shape_square_sum(to_center.k, to_center.i);
	quadratic_c += to_center.j * to_center.j;
	quadratic_c -= radius_squared;
	if (0.f >= quadratic_c)
	{
		*hit_fraction = 0.f;
		result = true;
	}
	else
	{
		/* From outside, only a segment heading toward the center can hit. The order of the sums matches the
		   original's code. */
		real direction_dot_to_center = direction->i * to_center.i + to_center.k * direction->k + to_center.j * direction->j;
		if (direction_dot_to_center > 0.f)
		{
			real direction_length_squared = direction->j * direction->j + direction->k * direction->k + direction->i * direction->i;
			real discriminant = direction_dot_to_center * direction_dot_to_center - direction_length_squared * quadratic_c;
			if (discriminant >= 0.f)
			{
				/* The order of the comparison and division matches the original's code. */
				real root = direction_dot_to_center - sqrt(discriminant);
				if (direction_length_squared >= root)
				{
					*hit_fraction = root / direction_length_squared;
					result = true;
				}
			}
		}
	}
	if (result)
	{
		vector3f displacement;
		shape_scale3d(direction, *hit_fraction, &displacement);
		plane->i = displacement.i - to_center.i;
		plane->j = displacement.j - to_center.j;
		plane->k = displacement.k - to_center.k;
		if (vector3f_normalize_get_length(&plane->n) == 0.f)
		{
			plane->i = 0.f;
			plane->j = 0.f;
			plane->k = 1.f;
		}
		plane->d = dot3f(&plane->n, (vector3f const *)&sphere->center) + sphere->radius;
	}
	return result;
}

// Finds the first hit on a cylinder as a fraction of the segment. A segment parallel to the axis misses
// if the denominator rounds to zero. Even for entry through an end, the normal points radially outward
// and defaults to positive X near the axis.
// @retail 0x246360
bool collision_trace_cylinder(
	vector3f const *direction,
	s_cylinder_shape const *cylinder,
	point3f const *start,
	real *hit_fraction,
	plane3f *plane)
{
	// Intersect the ray with the infinite cylinder along cylinder->vector.
	real axis_length_squared = length_sq3f(&cylinder->vector);
	real axis_dot_direction = shape_dot_reverse(&cylinder->vector, direction);
	real direction_length_squared = length_sq3f(direction);
	real denominator = direction_length_squared * axis_length_squared - axis_dot_direction * axis_dot_direction;
	if (denominator == 0.f)
	{
		return false;
	}
	vector3f origin_to_start;
	vector3d_from_points3d(&cylinder->origin, start, &origin_to_start);
	real direction_dot_offset = direction->j * origin_to_start.j;
	direction_dot_offset += direction->i * origin_to_start.i;
	direction_dot_offset += direction->k * origin_to_start.k;
	real axis_dot_offset = shape_dot_reverse(&cylinder->vector, &origin_to_start);
	real quadratic_b = axis_dot_offset * axis_dot_direction - direction_dot_offset * axis_length_squared;
	real quadratic_c = ((origin_to_start.k * origin_to_start.k + origin_to_start.j * origin_to_start.j)
		+ origin_to_start.i * origin_to_start.i - cylinder->radius * cylinder->radius)
		* axis_length_squared - axis_dot_offset * axis_dot_offset;
	real discriminant = quadratic_b * quadratic_b - quadratic_c * denominator;
	if (0.f > discriminant)
	{
		return false;
	}

	// Clamp the infinite cylinder interval to [0, 1].
	real root = (real)sqrt(discriminant);
	real inverse_denominator = 1.f / denominator;
	real t_enter = (quadratic_b - root) * inverse_denominator;
	real t_exit = (root + quadratic_b) * inverse_denominator;
	if (t_enter > 1.f || 0.f > t_exit)
	{
		return false;
	}
	if (0.f > t_enter)
	{
		t_enter = 0.f;
	}
	if (t_exit > 1.f)
	{
		t_exit = 1.f;
	}

	// Clip against the end caps in the order the segment crosses them.
	if (axis_dot_direction != 0.f)
	{
		real inverse_axis_dot_direction = 1.f / axis_dot_direction;
		real origin_cap_t = 0.f - inverse_axis_dot_direction * axis_dot_offset;
		real end_cap_t = (axis_length_squared - axis_dot_offset) * inverse_axis_dot_direction;
		if (axis_dot_direction > 0.f)
		{
			if (origin_cap_t > t_enter)
			{
				t_enter = origin_cap_t;
			}
			if (t_exit > end_cap_t)
			{
				t_exit = end_cap_t;
			}
		}
		else
		{
			if (end_cap_t > t_enter)
			{
				t_enter = end_cap_t;
			}
			if (t_exit > origin_cap_t)
			{
				t_exit = origin_cap_t;
			}
		}
		if (t_enter > t_exit)
		{
			return false;
		}
	}
	else
	{
		if (0.f > axis_dot_offset || axis_dot_offset > axis_length_squared)
		{
			return false;
		}
	}

	// Use the entry point to choose the normal, then put the plane a full radius from the origin.
	*hit_fraction = t_enter;
	vector3f hit_offset;
	hit_offset.i = direction->i * t_enter + origin_to_start.i;
	hit_offset.j = direction->j * t_enter + origin_to_start.j;
	hit_offset.k = direction->k * t_enter + origin_to_start.k;
	real axial_fraction = ((cylinder->vector.k * hit_offset.k + cylinder->vector.j * hit_offset.j)
		+ hit_offset.i * cylinder->vector.i) / axis_length_squared;
	real negative_axial_fraction = 0.f - axial_fraction;
	vector3f_add_scaled(&hit_offset, &cylinder->vector, negative_axial_fraction, &plane->n);
	if (vector3f_normalize_get_length(&plane->n) == 0.f)
	{
		plane->i = 1.f;
		plane->j = 0.f;
		plane->k = 0.f;
	}
	plane->d = cylinder->origin.z * plane->k + cylinder->origin.y * plane->j + cylinder->origin.x * plane->i + cylinder->radius;
	return true;
}

// Report the first fraction of the segment inside the prism, or zero for a start inside.
// Even a side hit returns the plane of the outer face.
// @retail 0x2466b0
bool collision_trace_prism(
	point3f const *start,
	vector3f const *direction,
	s_prism_shape const *prism,
	real *hit_fraction,
	plane3f *outer_plane)
{
	// Clip the ray interval [0, 1] to the slab between the base and outer planes.
	real start_height = plane_distance_to_point(&prism->plane, start);
	real t_enter = 0.f;
	real t_exit = 1.f;
	real normal_speed = shape_dot_reverse(&prism->plane.n, direction);
	if (!(fabs(normal_speed) < k_real_epsilon))
	{
		real inverse_normal_speed = 1.f / normal_speed;
		real base_plane_t = 0.f - inverse_normal_speed * start_height;
		real outer_plane_t = 0.f - (start_height - prism->thickness) * inverse_normal_speed;
		if (normal_speed > 0.f)
		{
			if (base_plane_t > 0.f)
			{
				t_enter = base_plane_t;
			}
			if (1.f > outer_plane_t)
			{
				t_exit = outer_plane_t;
			}
		}
		else
		{
			if (outer_plane_t > 0.f)
			{
				t_enter = outer_plane_t;
			}
			if (1.f > base_plane_t)
			{
				t_exit = base_plane_t;
			}
		}
		if (t_enter > t_exit)
		{
			return false;
		}
	}
	else if (0.f > start_height || start_height >= prism->thickness)
	{
		return false;
	}

	// Project the ray start and direction onto the prism's 2D polygon plane.
	vector3f plane_start;
	vector3f_add_scaled((vector3f const *)start, &prism->plane.n, -start_height, &plane_start);
	real negative_normal_speed = 0.f - normal_speed;
	real plane_direction[3];
	plane_direction[0] = negative_normal_speed * prism->plane.i + direction->i;
	plane_direction[1] = prism->plane.j * negative_normal_speed + direction->j;
	plane_direction[2] = prism->plane.k * negative_normal_speed + direction->k;
	point2f projected_start;
	prism_project(&plane_start.i, prism->axis, prism->side, &projected_start);
	point2f projected_direction;
	prism_project(plane_direction, prism->axis, prism->side, &projected_direction);

	// Clip the interval against each half-plane of the convex 2D polygon.
	long count = prism->point_count;
	long i = 0;
	if (count > 0)
	{
		do
		{
			point2f const *vertex = &prism->points[i];
			long next = (i + 1 >= count) ? 0 : i + 1;
			point2f const *next_vertex = &prism->points[next];
			point2f edge;
			vector2d_from_points2d(vertex, next_vertex, &edge);
			point2f offset;
			vector2d_from_points2d(vertex, &projected_start, &offset);
			real denominator = shape_cross2d(&projected_direction, &edge);
			real numerator = shape_cross2d(&edge, &offset);
			if (!(fabs(denominator) < k_real_epsilon))
			{
				real edge_t = numerator / denominator;
				if (denominator < 0.f)
				{
					if (edge_t > t_enter)
					{
						t_enter = edge_t;
					}
				}
				else
				{
					if (t_exit > edge_t)
					{
						t_exit = edge_t;
					}
				}
				if (t_enter > t_exit)
				{
					return false;
				}
			}
			else if (0.f > numerator)
			{
				return false;
			}
			i++;
		}
		while (i < count);
	}

	// The surviving interval starts at the first contact, even for entry through a side.
	*hit_fraction = t_enter;
	outer_plane->n = prism->plane.n;
	outer_plane->d = prism->plane.d + prism->thickness;
	return true;
}

// Finds the nearest hit for which the dot product of direction and the returned normal is below -0.0001.
// This also applies to hits at time zero. A miss gives the end of the line and time 1.
// @retail 0x2469b0
bool collision_trace_shapes(s_collision_shape_collection const *shapes, point3f const *start,
	vector3f const *direction, s_ray_shape_result *result)
{
	short best_type = NONE;
	short best_index = NONE;
	real best_time = FLT_MAX;
	plane3f best_plane;
	for (short type = _collision_shape_sphere; type < k_collision_shape_type_count; type++)
	{
		for (short index = 0; index < shapes->counts[type]; index++)
		{
			real time;
			plane3f plane;
			if (((type == _collision_shape_sphere &&
					collision_trace_sphere(&shapes->spheres[index], start, &plane, direction, &time)) ||
				(type == _collision_shape_cylinder &&
					collision_trace_cylinder(direction, &shapes->cylinders[index], start, &time, &plane)) ||
				(type == _collision_shape_prism &&
					collision_trace_prism(start, direction, &shapes->prisms[index], &time, &plane))) &&
				best_time > time && dot3f(direction, &plane.n) < -k_real_epsilon)
			{
				best_time = time;
				best_type = type;
				best_index = index;
				best_plane = plane;
			}
		}
	}

	// All three shapes carry the same source surface information.
	if (best_type != NONE)
	{
		result->time = best_time;
		point3f *position = &result->position;
		position->x = direction->i * best_time + start->x;
		position->y = direction->j * best_time + start->y;
		position->z = direction->k * best_time + start->z;
		result->plane = best_plane;
		switch (best_type)
		{
		case _collision_shape_sphere:
			shape_copy_header(&shapes->spheres[best_index].header, &result->header);
			break;
		case _collision_shape_cylinder:
			shape_copy_header(&shapes->cylinders[best_index].header, &result->header);
			break;
		case _collision_shape_prism:
			shape_copy_header(&shapes->prisms[best_index].header, &result->header);
			break;
		}
		return true;
	}

	// On a miss leave the plane and surface untouched.
	result->time = 1.f;
	result->position.x = start->x + direction->i;
	result->position.y = start->y + direction->j;
	result->position.z = start->z + direction->k;
	return false;
}

// Returns the emitter's offset, in the space of its source.
// @retail 0x2470e0
inline vector3f *particle_emitter_local_translation(s_particle_emitter_definition *definition)
{
	return &definition->offset;
}

// Returns the two angles that turn the emitter from its source: yaw, then pitch.
// @retail 0x2470f0
real *particle_emitter_get_angles(s_particle_emitter_definition *definition)
{
	return &definition->yaw_offset;
}

// Tells whether the definition allows new particles to be spread along the way that the emitter moved.
// @retail 0x247120
long particle_definition_can_interpolate(s_effect_particle_system_definition const *definition)
{
	return definition->spreads_births;
}

/* The flags of a particle system on their own, to match the original's code. Bit 9 at offset 0xc:
   particle_system_advance_tree copies the previous step's has_current_emission here before clearing it. */
struct s_particle_system_flags_view
{
	byte unknown00[0xc];
	word : 9;
	word has_previous_emission : 1;
	word : 6;
};

// Tells whether the system had an emission request last step, even if it produced no particles.
// @retail 0x247130
long particle_system_has_previous_emission(s_particle_system_datum const *system)
{
	return TEST_FIELD_BIT(((s_particle_system_flags_view const *)system)->has_previous_emission);
}

// Places the emitter by the transform of its source and the offset and angles of its definition. The scale of
// the transform is not used. Without a source the emitter stays where it is.
// @retail 0x2477b0
void particle_emitter_set_transform(
	s_particle_emitter_definition *definition,
	s_particle_emitter_datum *emitter,
	transform4x3f const *source)
{
	if (source)
	{
		real const *angles = particle_emitter_get_angles(definition);
		emitter->rotation.forward = source->forward;
		emitter->rotation.left = source->left;
		emitter->rotation.up = source->up;
		emitter->position = source->position;
		// The offset follows the source axes before yaw and pitch turn the emitter.
		vector3f offset;
		matrix3x3_rotate_vector(&emitter->rotation, particle_emitter_local_translation(definition), &offset);
		if (!(fabs(angles[_emitter_pitch]) < k_real_epsilon) || !(fabs(angles[_emitter_yaw]) < k_real_epsilon))
		{
			matrix3x3 rotation;
			matrix3x3_from_euler_angles(angles[_emitter_yaw], angles[_emitter_pitch], 0.f, &rotation);
			matrix3x3_concatenate(&emitter->rotation, &rotation, &emitter->rotation);
		}
		emitter->position.x += offset.i;
		emitter->position.y += offset.j;
		emitter->position.z += offset.k;
	}
}
