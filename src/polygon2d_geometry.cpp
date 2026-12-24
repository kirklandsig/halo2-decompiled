// @flags /O2 /arch:SSE /Gr
/* Polygons in the plane: convex hulls, clipping against a line or a convex polygon, and tests whether a
   point is inside. The visibility of portals, the decals and the breakable surfaces use them. A polygon is
   an array of points; where the side of an edge matters, its points run counterclockwise. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <float.h>
#include <string.h>

#define k_real_epsilon 0.0001f
#define MAXIMUM_POLYGON_POINTS 48
#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

struct vector2f { real i, j; };

/* a line in the plane: points p with dot(n, p) == d */
struct plane2f
{
	vector2f n;
	real d;
};

/* Writes the point where the edge crosses the line. Returns false, with nothing written, when the edge runs
   almost along the line or the output is full. */
PRIVATE __forceinline bool polygon2d_write_clip_intersection(plane2f const *plane,
	point2f const *first, point2f const *second, long count, short capacity, point2f *output)
{
	real fraction = 0.0f;
	real dx = (first->x - second->x);
	real dy = first->y - second->y;
	real denominator = plane->n.i * dx + plane->n.j * dy;
	if ((denominator < -0.0001f || denominator > 0.0001f) && count < capacity)
	{
		real dot = (first->y * plane->n.j) + (first->x * plane->n.i);
		fraction = (dot - plane->d) / denominator;
		output->x = first->x - dx * fraction;
		output->y = first->y - dy * fraction;
		return true;
	}
	return false;
}

/* Clips the polygon against the line, keeping the side the normal points to and the points within epsilon of
   the line, and returns the new count. The output may be the input array, which then holds at most 128
   points. Points that do not fit in the output are left out without notice. */
// @retail 0x23a430
short polygon2d_clip_to_line(short count, point2f const *points, plane2f const *plane,
	real epsilon, short capacity, point2f *output)
{
	point2f copy[128];
	long sides[128];
	if (points == output)
	{
		memcpy(copy, points, count * sizeof(point2f));
		points = copy;
	}
	long original_count = count;
	long positive = 0;
	long negative = 0;
	for (long i = 0; i < original_count; i++)
	{
		real distance = points[i].y * plane->n.j + points[i].x * plane->n.i - plane->d;
		if (distance > epsilon)
		{
			sides[i] = 1;
			positive++;
		}
		else if (0.f - epsilon > distance)
		{
			sides[i] = 0;
			negative++;
		}
		else
			sides[i] = NONE;
	}
	long result = 0;
	if (!negative)
	{
		memcpy(output, points, original_count * sizeof(point2f));
		return (short)original_count;
	}
	if (!positive)
		return 0;
	long previous = original_count - 1;
	for (long current = 0; current < original_count; previous = current++)
	{
		long side = sides[current];
		if (side == 0)
		{
			if (sides[previous] == 1)
			{
				point2f const *previous_point = &points[previous];
				if (polygon2d_write_clip_intersection(plane, &points[current], previous_point, result, capacity, &output[result]))
					result++;
			}
		}
		else
		{
			point2f const *current_point = &points[current];
			if (side == 1 && sides[previous] == 0)
			{
				point2f const *previous_point = &points[previous];
				if (polygon2d_write_clip_intersection(plane, previous_point, current_point, result, capacity, &output[result]))
					result++;
			}
			if (result < capacity)
				output[result++] = *current_point;
		}
	}
	return (short)result;
}

/* Scales the vector to length 1 and returns its old length; a vector too short stays as it is and gives 0. */
static inline real normalize2d(vector2f *v)
{
	real m = (real)sqrt(v->i * v->i + v->j * v->j);
	if (fabs(m) < k_real_epsilon)
		return 0.f;
	real inv = 1.f / m;
	v->i = inv * v->i;
	v->j = v->j * inv;
	return m;
}

/* Whether the two points are at least the epsilon apart on either axis. */
static inline bool points2d_differ(point2f const *from, point2f const *to)
{
	return !(fabs(to->x - from->x) < k_real_epsilon && fabs(to->y - from->y) < k_real_epsilon);
}

/* Whether the two points lie within the epsilon of each other on both axes. */
PRIVATE __forceinline bool polygon2d_is_same_point(point2f const *from, point2f const *to, real epsilon)
{
	return fabs(to->x - from->x) < epsilon && fabs(to->y - from->y) < epsilon;
}

/* Two pi, copied from the constant when the program starts. */
extern real const g_real_math_two_pi;
real g_polygon2d_full_turn_radians = g_real_math_two_pi;

long polygon2d_build_convex_hull(long count, point2f const *points, point2f *hull);
short polygon2d_get_convex_hull_indices(short count, point2f const *points, short *indices);

/* Returns 0 when all points are the same, 1 when they are on a line, 2 otherwise, and NONE for no points. */
// @retail 0x239b80
short polygon2d_get_affine_dimension(short count, point2f const *points)
{
	point2f first;
	plane2f line;
	vector2f *normal = &line.n;
	short state = NONE;

	for (short i = 0; state < 2 && i < count; i++)
	{
		switch (state)
		{
		case NONE:
			first = points[i];
			state = 0;
			break;
		case 0:
			{
				bool valid = false;
				line.n.i = first.y - points[i].y;
				normal->j = points[i].x - first.x;
				if (normalize2d(normal) != 0.f)
				{
					line.d = normal->i * points[i].x + normal->j * points[i].y;
					valid = true;
				}
				else
				{
					line.d = 0.f;
				}
				if (valid)
					state = 1;
			}
			break;
		case 1:
			if (!(fabs(normal->i * points[i].x + normal->j * points[i].y - line.d) < k_real_epsilon))
				state = 2;
			break;
		}
	}

	return state;
}

// Builds the convex hull of the x and y coordinates of the points; points after the 48th are left out.
// @retail 0x239cb0
long polygon2d_build_xy_hull(long count, point3f const *points, point2f *hull)
{
	point2f points2d[MAXIMUM_POLYGON_POINTS];

	if (count > MAXIMUM_POLYGON_POINTS)
		count = MAXIMUM_POLYGON_POINTS;
	for (long i = 0; i < count; i++)
	{
		points2d[i].x = points[i].x;
		points2d[i].y = points[i].y;
	}

	return polygon2d_build_convex_hull(count, points2d, hull);
}

// Drops points that nearly coincide and writes the corners of the convex hull. Returns their number, or 0
// when the points have no area. The count must be at most 48. The last point takes the place of a dropped
// one and is not compared with the same point again, so a near duplicate can stay.
// @retail 0x239d50
long polygon2d_build_convex_hull(long count, point2f const *points, point2f *hull)
{
	point2f unique_points[MAXIMUM_POLYGON_POINTS];
	short indices[MAXIMUM_POLYGON_POINTS];

	short unique_count = (short)count;
	memcpy(unique_points, points, sizeof(point2f) * (count > MAXIMUM_POLYGON_POINTS ? MAXIMUM_POLYGON_POINTS : count));
	for (long i = 0; i < unique_count - 1; i++)
	{
		for (long j = i + 1; j < unique_count; j++)
		{
			if (fabs(unique_points[i].x - unique_points[j].x) < k_real_epsilon &&
				fabs(unique_points[i].y - unique_points[j].y) < k_real_epsilon)
			{
				unique_points[j] = unique_points[unique_count - 1];
				unique_count--;
			}
		}
	}

	short hull_count = polygon2d_get_convex_hull_indices(unique_count, unique_points, indices);
	if (hull_count >= 3)
	{
		for (long i = 0; i < hull_count; i++)
			hull[i] = unique_points[indices[i]];
	}
	else
	{
		hull_count = 0;
	}
	return hull_count;
}

/* Writes the indices of the corners of the convex hull, counterclockwise from the lowest point (the
   leftmost of several), and returns their number, or 0 when the points lie on one line. From each corner it
   goes to the point that needs the smallest left turn, the farther one of two in the same direction. When
   it has taken as many steps as there are points without coming back to the start, it keeps the part
   between two visits to the same point. */
// @retail 0x239e50
short polygon2d_get_convex_hull_indices(short count, point2f const *points, short *indices)
{
	short hull_count = 0;

	if (polygon2d_get_affine_dimension(count, points) == 2)
	{
		short current;
		bool left_start = false;
		real previous_angle = 0.f;
		real lowest_y = FLT_MAX;
		real lowest_x = FLT_MAX;
		for (short i = 0; i < count; ++i)
		{
			if (lowest_y - k_real_epsilon > points[i].y ||
				lowest_y > points[i].y && lowest_x + k_real_epsilon > points[i].x ||
				lowest_y + k_real_epsilon > points[i].y && lowest_x - k_real_epsilon > points[i].x)
			{
				lowest_x = points[i].x;
				lowest_y = points[i].y;
				current = i;
			}
		}

		do
		{
			if (hull_count < count)
			{
				real best_distance = -FLT_MAX;
				indices[hull_count] = current;
				hull_count++;
				short next = NONE;
				real best_angle = FLT_MAX;
				real best_delta = FLT_MAX;

				for (short j = 0; j < count; j++)
				{
					real dx = points[current].x - points[j].x;
					real dy = points[current].y - points[j].y;
					real distance = (real)sqrt(dx * dx + dy * dy);
					if (distance > 0.000244140625f)
					{
						real angle = (real)atan2(points[j].y - points[current].y, points[j].x - points[current].x);
						real delta = angle - previous_angle;
						while (delta < -k_real_epsilon)
							delta += g_polygon2d_full_turn_radians;
						if (delta < best_delta - k_real_epsilon ||
							!(delta > best_delta + k_real_epsilon) &&
							(j == indices[0] || next != indices[0] && distance > best_distance))
						{
							best_distance = distance;
							best_angle = angle;
							best_delta = delta;
							next = j;
						}
					}
				}

				current = next;
				previous_angle = best_angle;
				if (current == NONE)
					break;
				if (!left_start)
					left_start = points2d_differ(&points[indices[0]], &points[current]);
				if (current == indices[0])
					break;
			}
			else
			{
				for (short i = 0; i < hull_count; i++)
				{
					short j;
					for (j = 0; j < i; j++)
					{
						if (indices[j] == indices[i])
						{
							hull_count = i - j;
							memmove(indices, &indices[j], sizeof(short) * hull_count);
							break;
						}
					}
					if (j < i)
						goto done_loop;
				}
				break;
			}
		}
		while (!(left_start && polygon2d_is_same_point(&points[indices[0]], &points[current], k_real_epsilon)));
done_loop:;
	}

	return hull_count;
}

PRIVATE __forceinline void polygon2d_subtract_points(point2f const *a, point2f const *b, vector2f *result)
{
	result->i = a->x - b->x;
	result->j = a->y - b->y;
}

// Whether the point is inside the convex polygon or outside it by no more than the radius. The distance is
// measured to the line through each edge, so near a corner a point a little farther away still passes.
// @retail 0x23a160
bool polygon2d_is_point_within_margin(point2f const *point, real radius, short count, point2f const *points)
{
	short total = count;
	bool result = true;
	real radius_squared = radius * radius;
	for (short i = 0; i < count; i++)
	{
		long next = (i + 1 >= total) ? 0 : i + 1;
		point2f const *current = &points[i];
		vector2f edge;
		polygon2d_subtract_points(&points[next], current, &edge);
		vector2f offset;
		polygon2d_subtract_points(point, current, &offset);
		real edge_j_value = edge.j;
		real edge_i_value = edge.i;
		real length_squared = edge_i_value * edge_i_value + edge_j_value * edge_j_value;
		if (length_squared != 0.f)
		{
			real cross = offset.i * edge.j - offset.j * edge.i;
			if (cross > 0.f && cross * cross > length_squared * radius_squared)
			{
				result = false;
				break;
			}
		}
	}
	return result;
}

/* Whether the point lies on the inner side of every edge of the convex polygon. The epsilon is compared with
   a cross product, so it is a distance times the length of the edge. */
// @retail 0x23a220
bool polygon2d_is_point_inside(point2f const *points, short count, point2f const *point, real epsilon)
{
	bool result = true;
	for (short i = 0; i < count; i++)
	{
		point2f const *current = &points[i];
		long next = (i + 1 >= count) ? 0 : i + 1;
		vector2f offset;
		polygon2d_subtract_points(point, current, &offset);
		vector2f edge;
		polygon2d_subtract_points(&points[next], current, &edge);
		if (edge.i * offset.j - edge.j * offset.i < -epsilon)
		{
			result = false;
			break;
		}
	}
	return result;
}

/* Clips the polygon against the line, keeping the side the normal points to, and returns the new count. The
   output may be the input array, which then holds at most 512 points. A point is added where an edge
   crosses the line, and a point within epsilon of the first or of the previous output point is dropped. The
   result is 0 when nothing lies clearly on the kept side or fewer than three points remain, and the
   unchanged input when nothing lies clearly on the other side. When the output is full, it gets the input
   back and the result is NONE.
   point_mask, when given, has a bit for each input point and comes back with a bit for each output point:
   an input point keeps its bit, a crossing point always has it set. clipped, when given, tells whether an
   edge crossed the line. */
// @retail 0x23a6f0
short polygon2d_clip_with_vertex_mask(point2f *output, short count, point2f const *points,
	plane2f const *plane, short capacity, dword *point_mask, bool *clipped, real epsilon)
{
	point2f copy[512];
	short result = 0;
	bool positive = false;
	bool negative = false;
	dword mask = 0;
	if (clipped)
		*clipped = false;
	if (points == output)
	{
		memcpy(copy, points, count * sizeof(point2f));
		points = copy;
	}
	short total = count;
	point2f const *previous = &points[total - 1];
	real previous_distance = (previous->y * plane->n.j) + (previous->x * plane->n.i) - plane->d;
	bool previous_inside = previous_distance >= 0.f;
	for (short i = 0; i < total; i++)
	{
		point2f const *current = &points[i];
		real distance = current->y * plane->n.j + plane->n.i * current->x - plane->d;
		bool inside = distance >= 0.f;
		if (distance > epsilon)
			positive = true;
		else if (0.f - epsilon > distance)
			negative = true;
		if (inside != previous_inside)
		{
			if (result == capacity)
			{
				result = NONE;
				break;
			}
			if (clipped)
				*clipped = true;
			real dx = previous->x - current->x;
			real fraction = 0.f;
			real dy = previous->y - current->y;
			real denominator = plane->n.i * dx + dy * plane->n.j;
			real unclamped;
			if (denominator != 0.f)
				unclamped = 0.f - (current->y * plane->n.j + plane->n.i * current->x - plane->d) / denominator;
			else
				unclamped = fraction;
			fraction = unclamped < 0.f ? 0.f : unclamped > 1.f ? 1.f : unclamped;
			output[result].x = dx * fraction + current->x;
			output[result].y = dy * fraction + current->y;
			mask |= FLAG(result);
			result++;
			if (result != 1 && (polygon2d_is_same_point(output, &output[result - 1], epsilon) ||
				polygon2d_is_same_point(&output[result - 2], &output[result - 1], epsilon)))
				result--;
		}
		if (inside)
		{
			if (result == capacity)
			{
				result = NONE;
				break;
			}
			output[result] = *current;
			SET_FLAG(mask, result, point_mask ? TEST_FLAG(*point_mask, i) : false);
			result++;
			if (result != 1 && (polygon2d_is_same_point(output, &output[result - 1], epsilon) ||
				polygon2d_is_same_point(&output[result - 2], &output[result - 1], epsilon)))
				result--;
		}
		previous = current;
		previous_inside = inside;
	}
	if (result != NONE)
	{
		if (result < 3)
			result = 0;
		if (!positive)
			result = 0;
		else if (!negative)
		{
			memcpy(output, points, total * sizeof(point2f));
			result = total;
		}
	}
	else
		memcpy(output, points, total * sizeof(point2f));
	if (point_mask)
		*point_mask = mask;
	return result;
}

// Clips the polygon against every edge of the convex polygon clip and returns the new count; an edge without
// length is skipped. polygon2d_clip_to_line never returns NONE, so this function does not either.
// @retail 0x23a2b0
short polygon2d_clip_to_polygon(short count, point2f const *points, short clip_count,
    point2f const *clip, short capacity, point2f *output, real epsilon)
{
    point2f buffers[2][512];
    for (short i = 0; i < clip_count && count > 0; i++)
    {
        short previous = i ? i - 1 : clip_count - 1;
        point2f *destination = i == clip_count - 1 ? output : buffers[i & 1];
        plane2f plane;
        plane.n.i = clip[previous].y - clip[i].y;
        plane.n.j = clip[i].x - clip[previous].x;
        real length = (real)sqrt(plane.n.i * plane.n.i + plane.n.j * plane.n.j);
        if (!(fabs(length) < 0.0001f))
        {
            real inverse = 1.f / length;
            plane.n.i *= inverse;
            plane.n.j *= inverse;
        }
        else
            length = 0.f;
        if (length != 0.f)
        {
            plane.d = plane.n.i * clip[i].x + plane.n.j * clip[i].y;
            count = polygon2d_clip_to_line(count, points, &plane, epsilon, capacity, destination);
            if (count == NONE)
                return NONE;
        }
        else
        {
            plane.d = 0.f;
            memcpy(destination, points, count * sizeof(point2f));
        }
        points = destination;
    }
    return count;
}
