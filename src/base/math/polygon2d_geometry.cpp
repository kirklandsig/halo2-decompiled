// @flags /O2 /arch:SSE /Gr
/* Builds convex hulls, clips polygons and tests points against polygons in the plane.
   Portal visibility, decals and breakable surfaces use these operations. A polygon is an array
   of points. Where the side of an edge matters, the points run counterclockwise. The line that
   clips a polygon is a plane2f. Clipping keeps the side that its normal points to.
   Hulls: start at polygon2d_build_convex_hull. polygon2d_get_affine_dimension finds out whether
   the points span an area at all.
   Clipping: start at polygon2d_clip_to_line. polygon2d_clip_to_polygon repeats it for each edge of a convex
   polygon at least 0.0001 long until no points remain or the edges run out.
   polygon2d_clip_with_vertex_mask also reports which points are intersections.
   Points: polygon2d_is_point_within_margin uses a distance from each edge line.
   polygon2d_is_point_inside uses a tolerance on the cross product. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include <float.h>
#include <string.h>
#include "polygon2d_geometry.h"

#define k_real_epsilon 0.0001f
#define k_convex_hull_minimum_edge_length 0.00024414062f  /* 1 / 4096 */
#define k_maximum_hull_points 48
#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

enum
{
	k_minimum_polygon_points = 3,
	k_maximum_clip_to_line_points = 128,
	k_maximum_clip_polygon_points = 512
};

/* Where a point lies from the clipping line. Points within epsilon of it count as on the line. */
enum e_polygon2d_clip_side
{
	_clip_side_on_line = NONE,
	_clip_side_negative = 0,
	_clip_side_positive = 1
};

/* How far a set of points spreads, as polygon2d_get_affine_dimension returns it. */
enum e_polygon2d_affine_dimension
{
	_affine_dimension_empty = NONE,
	_affine_dimension_point = 0,
	_affine_dimension_line = 1,
	_affine_dimension_plane = 2
};

/* Writes the point where the edge from first to second crosses the line and returns true. If the edge's
   projection onto the normal has magnitude at most 0.0001 or the output is full, returns false without writing. */
PRIVATE __forceinline bool polygon2d_write_clip_intersection(plane2f const *plane,
	point2f const *first, point2f const *second, long count, short capacity, point2f *output)
{
	real fraction = 0.0f;
	real dx = (first->x - second->x);	// the brackets are there to match the original's code
	real dy = first->y - second->y;
	real denominator = plane->n.i * dx + plane->n.j * dy;
	if ((denominator < -k_real_epsilon || denominator > k_real_epsilon) && count < capacity)
	{
		real dot = (first->y * plane->n.j) + (first->x * plane->n.i);
		fraction = (dot - plane->d) / denominator;
		output->x = first->x - dx * fraction;
		output->y = first->y - dy * fraction;
		return true;
	}
	return false;
}

/* Clips a polygon to the side of the line that the normal points to and returns the number of points left.
   Takes up to 128 points, in place or into another array. With no point below -epsilon, it copies all
   points regardless of capacity. Otherwise it returns 0 unless some distance exceeds epsilon.
   In a split polygon it keeps the positive side and the epsilon band, writing at most capacity points. */
// @retail 0x23a430
short polygon2d_clip_to_line(short count, point2f const *points, plane2f const *plane,
	real epsilon, short capacity, point2f *output)
{
	point2f copy[k_maximum_clip_to_line_points];
	long sides[k_maximum_clip_to_line_points];

	// Protect edges that an in-place write could overwrite.
	if (points == output)
	{
		memcpy(copy, points, count * sizeof(point2f));
		points = copy;
	}

	// Classify the vertices before deciding whether any edges need cutting.
	long original_count = count;
	long positive_count = 0;
	long negative_count = 0;
	for (long i = 0; i < original_count; i++)
	{
		real distance = points[i].y * plane->n.j + points[i].x * plane->n.i - plane->d;
		if (distance > epsilon)
		{
			sides[i] = _clip_side_positive;
			positive_count++;
		}
		else if (0.f - epsilon > distance)
		{
			sides[i] = _clip_side_negative;
			negative_count++;
		}
		else
		{
			sides[i] = _clip_side_on_line;
		}
	}

	long output_count = 0;
	if (!negative_count)
	{
		memcpy(output, points, original_count * sizeof(point2f));
		return (short)original_count;
	}
	if (!positive_count)
	{
		return 0;
	}

	// Start with the closing edge. Only crossings of the entire band add a vertex.
	long previous = original_count - 1;
	for (long current = 0; current < original_count; previous = current++)
	{
		long side = sides[current];
		if (side == _clip_side_negative)
		{
			if (sides[previous] == _clip_side_positive)
			{
				point2f const *previous_point = &points[previous];
				if (polygon2d_write_clip_intersection(plane, &points[current], previous_point,
					output_count, capacity, &output[output_count]))
				{
					output_count++;
				}
			}
		}
		else
		{
			point2f const *current_point = &points[current];
			if (side == _clip_side_positive && sides[previous] == _clip_side_negative)
			{
				point2f const *previous_point = &points[previous];
				if (polygon2d_write_clip_intersection(plane, previous_point, current_point,
					output_count, capacity, &output[output_count]))
				{
					output_count++;
				}
			}
			if (output_count < capacity)
			{
				output[output_count++] = *current_point;
			}
		}
	}
	return (short)output_count;
}

/* Scales the vector to length 1 and returns its old length. A vector shorter than 0.0001 stays as it is and gives 0. */
static inline real normalize2d(vector2f *vector)
{
	real length = (real)sqrt(vector->i * vector->i + vector->j * vector->j);
	if (fabs(length) < k_real_epsilon)
	{
		return 0.f;
	}
	real inverse_length = 1.f / length;
	vector->i = inverse_length * vector->i;
	vector->j = vector->j * inverse_length;
	return length;
}

/* Returns true if the points differ by at least 0.0001 on either axis. */
static inline bool points2d_differ(point2f const *from, point2f const *to)
{
	return !(fabs(to->x - from->x) < k_real_epsilon && fabs(to->y - from->y) < k_real_epsilon);
}

/* Returns true if the points differ by less than epsilon on both axes. */
PRIVATE __forceinline bool polygon2d_is_same_point(point2f const *from, point2f const *to, real epsilon)
{
	return fabs(to->x - from->x) < epsilon && fabs(to->y - from->y) < epsilon;
}

/* Two pi, copied from the constant when the program starts. */
extern real const g_real_math_two_pi;
real g_polygon2d_full_turn_radians = g_real_math_two_pi;

long polygon2d_build_convex_hull(long count, point2f const *points, point2f *hull);
short polygon2d_get_convex_hull_indices(short count, point2f const *points, short *indices);

/* Returns the points' affine dimension, which says how far they spread: NONE for no points, 0 for a single
   location, 1 for a line, 2 for an area. Distances below 0.0001 count as zero, first from the initial point
   and then from the line. line.n and normal are the same vector. Both stand to match the original's code. */
// @retail 0x239b80
short polygon2d_get_affine_dimension(short count, point2f const *points)
{
	point2f first;
	plane2f line;
	vector2f *normal = &line.n;
	short dimension = _affine_dimension_empty;

	for (short i = 0; dimension < _affine_dimension_plane && i < count; i++)
	{
		switch (dimension)
		{
		case _affine_dimension_empty:
			first = points[i];
			dimension = _affine_dimension_point;
			break;
		case _affine_dimension_point:
			{
				bool has_direction = false;
				line.n.i = first.y - points[i].y;
				normal->j = points[i].x - first.x;
				if (normalize2d(normal) != 0.f)
				{
					line.d = normal->i * points[i].x + normal->j * points[i].y;
					has_direction = true;
				}
				else
				{
					line.d = 0.f;
				}
				if (has_direction)
				{
					dimension = _affine_dimension_line;
				}
			}
			break;
		case _affine_dimension_line:
			if (!(fabs(normal->i * points[i].x + normal->j * points[i].y - line.d) < k_real_epsilon))
			{
				dimension = _affine_dimension_plane;
			}
			break;
		}
	}

	return dimension;
}

// Builds the convex hull of the first 48 points' x and y coordinates. Returns the number of corners, or zero
// without touching the output if fewer than three form a hull.
// @retail 0x239cb0
long polygon2d_build_xy_hull(long count, point3f const *points, point2f *hull)
{
	point2f points2d[k_maximum_hull_points];

	if (count > k_maximum_hull_points)
	{
		count = k_maximum_hull_points;
	}
	for (long i = 0; i < count; i++)
	{
		points2d[i].x = points[i].x;
		points2d[i].y = points[i].y;
	}

	return polygon2d_build_convex_hull(count, points2d, hull);
}

// Writes the corners of the points' convex hull and returns their count. The walk normally runs
// counterclockwise, but skipping short edges can change its direction. Fewer than three
// corners give zero and leave the output untouched. Pass at most 48 points. The copy stops there, but the loops
// go by count.
// Points within 0.0001 of an earlier one on both axes are dropped first. The points left can span no area even if
// the points passed in do, and then the result is zero. Duplicates, even exact ones, can survive because the loop
// skips the point that replaces a dropped one.
// @retail 0x239d50
long polygon2d_build_convex_hull(long count, point2f const *points, point2f *hull)
{
	point2f remaining_points[k_maximum_hull_points];
	short indices[k_maximum_hull_points];

	short remaining_count = (short)count;
	memcpy(remaining_points, points, sizeof(point2f) * (count > k_maximum_hull_points ? k_maximum_hull_points : count));
	for (long i = 0; i < remaining_count - 1; i++)
	{
		for (long j = i + 1; j < remaining_count; j++)
		{
			if (fabs(remaining_points[i].x - remaining_points[j].x) < k_real_epsilon &&
				fabs(remaining_points[i].y - remaining_points[j].y) < k_real_epsilon)
			{
				remaining_points[j] = remaining_points[remaining_count - 1];
				remaining_count--;
			}
		}
	}

	short hull_count = polygon2d_get_convex_hull_indices(remaining_count, remaining_points, indices);
	if (hull_count >= k_minimum_polygon_points)
	{
		for (long i = 0; i < hull_count; i++)
		{
			hull[i] = remaining_points[indices[i]];
		}
	}
	else
	{
		hull_count = 0;
	}
	return hull_count;
}

/* Walks around the points' convex hull, writes the indices of its corners and returns their count.
   Returns zero if the points span no area. Starting near the bottom and facing right,
   the walk favors the smallest left turn to a point more than 1/4096 unit away.
   For turns within 0.0001 radians of each other, it prefers the start and then the farther point.
   A right turn of up to 0.0001 radians is allowed as well. A larger one counts as the long way around to the left.
   The count stays below three if no point is far enough away, if the walk returns to its start after
   one edge or if a repeated index leaves a loop of only two points. */
// @retail 0x239e50
short polygon2d_get_convex_hull_indices(short count, point2f const *points, short *indices)
{
	short hull_count = 0;

	if (polygon2d_get_affine_dimension(count, points) == _affine_dimension_plane)
	{
		// The start is near the bottom. Each point is compared with the best one so far. A point more than 0.0001
		// lower wins. A slightly lower one wins unless it lies 0.0001 or more to the right. A slightly higher one
		// wins if it lies more than 0.0001 to the left, so several such steps can end above the lowest point.
		short current;
		bool has_left_start = false;
		real previous_angle = 0.f;
		real start_y = FLT_MAX;
		real start_x = FLT_MAX;
		for (short i = 0; i < count; ++i)
		{
			if (start_y - k_real_epsilon > points[i].y ||
				start_y > points[i].y && start_x + k_real_epsilon > points[i].x ||
				start_y + k_real_epsilon > points[i].y && start_x - k_real_epsilon > points[i].x)
			{
				start_x = points[i].x;
				start_y = points[i].y;
				current = i;
			}
		}

		// Walk around the hull. Add a full turn to clockwise angles beyond the tolerance.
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

				// For turns within tolerance, favor the start and then the farther point.
				for (short j = 0; j < count; j++)
				{
					real dx = points[current].x - points[j].x;
					real dy = points[current].y - points[j].y;
					real distance = (real)sqrt(dx * dx + dy * dy);
					if (distance > k_convex_hull_minimum_edge_length)
					{
						real angle = (real)atan2(points[j].y - points[current].y, points[j].x - points[current].x);
						real delta = angle - previous_angle;
						while (delta < -k_real_epsilon)
						{
							delta += g_polygon2d_full_turn_radians;
						}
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

				// Returning to the starting position can close the hull at a different index.
				current = next;
				previous_angle = best_angle;
				if (current == NONE)
				{
					break;
				}
				if (!has_left_start)
				{
					has_left_start = points2d_differ(&points[indices[0]], &points[current]);
				}
				if (current == indices[0])
				{
					break;
				}
			}
			else
			{
				// The walk has taken as many steps as there are points. If an index repeats, only the first loop
				// between two equal indices stays. Otherwise the whole walk stays.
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
					{
						goto done_loop;
					}
				}
				break;
			}
		}
		while (!(has_left_start && polygon2d_is_same_point(&points[indices[0]], &points[current], k_real_epsilon)));
done_loop:;
	}

	return hull_count;
}

/* Gives the vector from one point to another. */
PRIVATE __forceinline void polygon2d_subtract_points(point2f const *to, point2f const *from, vector2f *result)
{
	result->i = to->x - from->x;
	result->j = to->y - from->y;
}

// Returns true if the point is inside the convex polygon or at most |radius| outside each nonzero edge's line.
// Near a corner, a point farther than |radius| from the polygon can still pass.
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
		// The length is taken from copies of the components to match the original's code. The distance test below
		// compares squares, which avoids dividing by the edge length.
		real edge_y = edge.j;
		real edge_x = edge.i;
		real length_squared = edge_x * edge_x + edge_y * edge_y;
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

/* Tests whether the point is inside a convex polygon, allowing a tolerance at each edge.
   Each edge's cross product with the offset to the point must be at least -epsilon.
   A positive epsilon admits points outside an edge by up to epsilon divided by its length.
   An edge of length zero has a cross product of zero, which fails only a negative epsilon. */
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

/* Clips a nonempty polygon to the side the normal points to and returns the remaining point count.
   If the output is full before the next point, the original points go to the output and the result is NONE.
   Edges cross at zero distance. Only a completed walk uses the side tests to decide which polygon to return.
   It gives zero if no point lies more than epsilon on the kept
   side, and the original polygon if one does and none lies more than epsilon on the other side. Any other result
   of fewer than three points is zero too.
   The output must hold the input. In place, the limit is 512 points.
   point_mask and clipped are optional. The mask has one bit for each of 32 points. A kept point carries its bit
   along and an intersection sets its own. clipped is set if any edge crosses the line.
   A point within epsilon of the one before it or of the first is dropped again. Its bit stays until the next point
   takes its place, so it can lie beyond the returned count. A dropped intersection has set clipped as well.
   When the original points return, the mask still holds the bits from the clipping walk. */
// @retail 0x23a6f0
short polygon2d_clip_with_vertex_mask(point2f *output, short count, point2f const *points,
	plane2f const *plane, short capacity, dword *point_mask, bool *clipped, real epsilon)
{
	point2f copy[k_maximum_clip_polygon_points];
	short output_count = 0;
	bool has_positive = false;
	bool has_negative = false;
	// As in the original, the shifts check no bounds. Without point_mask the code still builds output_mask
	// but leaves out the shift that reads an input bit.
	dword output_mask = 0;
	if (clipped)
	{
		*clipped = false;
	}

	// In place, protect unread edges and keep the original points for either copy below.
	if (points == output)
	{
		memcpy(copy, points, count * sizeof(point2f));
		points = copy;
	}

	// Clip at zero. The epsilon band decides whether to keep the result after the walk.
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
		{
			has_positive = true;
		}
		else if (0.f - epsilon > distance)
		{
			has_negative = true;
		}

		// A full output ends the walk before the crossing is marked. The mark comes before the comparison
		// with the first and last output vertices, so it outlasts a crossing that is dropped there.
		if (inside != previous_inside)
		{
			if (output_count == capacity)
			{
				output_count = NONE;
				break;
			}
			if (clipped)
			{
				*clipped = true;
			}
			real dx = previous->x - current->x;
			real fraction = 0.f;
			real dy = previous->y - current->y;
			real denominator = plane->n.i * dx + dy * plane->n.j;
			real unclamped;
			if (denominator != 0.f)
			{
				unclamped = 0.f - (current->y * plane->n.j + plane->n.i * current->x - plane->d) / denominator;
			}
			else
			{
				unclamped = fraction;
			}
			fraction = unclamped < 0.f ? 0.f : unclamped > 1.f ? 1.f : unclamped;
			output[output_count].x = dx * fraction + current->x;
			output[output_count].y = dy * fraction + current->y;
			output_mask |= FLAG(output_count);
			output_count++;
			if (output_count != 1 && (polygon2d_is_same_point(output, &output[output_count - 1], epsilon) ||
				polygon2d_is_same_point(&output[output_count - 2], &output[output_count - 1], epsilon)))
			{
				output_count--;
			}
		}

		// Carry the original bit with each vertex on the retained side.
		if (inside)
		{
			if (output_count == capacity)
			{
				output_count = NONE;
				break;
			}
			output[output_count] = *current;
			SET_FLAG(output_mask, output_count, point_mask ? TEST_FLAG(*point_mask, i) : false);
			output_count++;
			if (output_count != 1 && (polygon2d_is_same_point(output, &output[output_count - 1], epsilon) ||
				polygon2d_is_same_point(&output[output_count - 2], &output[output_count - 1], epsilon)))
			{
				output_count--;
			}
		}
		previous = current;
		previous_inside = inside;
	}

	// Overflow restores the input and returns NONE. Otherwise no distance above epsilon means no polygon.
	// With a positive distance above epsilon and none below -epsilon, the original count and points
	// override the three-point minimum. Neither copy restores the mask or checks capacity.
	if (output_count != NONE)
	{
		if (output_count < k_minimum_polygon_points)
		{
			output_count = 0;
		}
		if (!has_positive)
		{
			output_count = 0;
		}
		else if (!has_negative)
		{
			memcpy(output, points, total * sizeof(point2f));
			output_count = total;
		}
	}
	else
	{
		memcpy(output, points, total * sizeof(point2f));
	}
	if (point_mask)
	{
		*point_mask = output_mask;
	}
	return output_count;
}

// Clips the input polygon to the inside of the convex polygon clip, one edge after the other, and returns the
// remaining point count. Each cut takes at most 128 points, also those of an intermediate polygon. The caller
// has to see to that, as nothing here checks it. A polygon that an edge leaves uncut is copied in full regardless
// of capacity, and so is any polygon at an edge shorter than 0.0001.
// With no clip edges, returns the input count without writing.
// @retail 0x23a2b0
short polygon2d_clip_to_polygon(short count, point2f const *points, short clip_count,
	point2f const *clip, short capacity, point2f *output, real epsilon)
{
	// The cuts alternate between two scratch buffers and the last edge writes to the caller.
	// An empty polygon ends the loop early, and then the caller's buffer stays as it was.
	point2f buffers[2][k_maximum_clip_polygon_points];
	for (short i = 0; i < clip_count && count > 0; i++)
	{
		short previous = i ? i - 1 : clip_count - 1;
		point2f *destination = i == clip_count - 1 ? output : buffers[i & 1];
		plane2f plane;
		plane.n.i = clip[previous].y - clip[i].y;
		plane.n.j = clip[i].x - clip[previous].x;
		real length = (real)sqrt(plane.n.i * plane.n.i + plane.n.j * plane.n.j);
		// The clipping loop scales the edge normal to unit length here to match the original's code.
		// normalize2d multiplies the first component in the opposite order.
		if (!(fabs(length) < k_real_epsilon))
		{
			real inverse_length = 1.f / length;
			plane.n.i *= inverse_length;
			plane.n.j *= inverse_length;
		}
		else
		{
			length = 0.f;
		}
		if (length != 0.f)
		{
			plane.d = plane.n.i * clip[i].x + plane.n.j * clip[i].y;
			count = polygon2d_clip_to_line(count, points, &plane, epsilon, capacity, destination);
			// polygon2d_clip_to_line never returns NONE. The original has this test all the same.
			if (count == NONE)
			{
				return NONE;
			}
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
