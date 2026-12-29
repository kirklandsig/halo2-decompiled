// @flags /O2 /GL-
// The physics library tests a capsule against both faces of a triangle with a radius of its own. The capsule is a
// segment thickened by its radius. The triangle's radius rounds its edges.
// Start at physlib_capsule_triangle_find_contacts, the search behind every query here. It supplies up to
// three contacts for the update and up to two candidates for the closest point and overlap tests.
// The agent, which tracks the pair across updates, stores the factors used to normalize the triangle's
// edge and face normals. The free functions compute them on each call.
// Each query marks its start and end when the timing buffer has room.
#include "physlib_shuffle_orders.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_collection_queries.h"
#include "physlib_segment_closest_points.h"
#include "physlib_shape_type_names.h"
#include "physlib_agent_queries.h"
#include "array_construction.h"
#include "physlib_timer_marks.h"
#include "physlib_growable_array.h"
#include "physlib_capsule_triangle.h"
#include <math.h>
#include <xmmintrin.h>
#include "physlib_capsule_triangle_queries.h"
#include "physlib_triangle_distance_queries.h"
#include "physlib_capsule_capsule_contacts.h"
#include "physlib_default_construction.h"

// What the search does if both ends of the capsule lie outside the same edge of the triangle: it either looks for
// one closest contact or tests each such edge as a segment, which can give up to three contacts.
enum
{
	_outside_edge_mode_closest = 0,
	_outside_edge_mode_segments = 1
};

// The axis runs from fraction 0 to 1. The edge test allows 0.0001 beyond either end.
#define k_capsule_axis_fraction_min (-0.0001f)
#define k_capsule_axis_fraction_max 1.0001f

// One bit for each negative distance from the three edge planes and the face, in that order.
#define k_inside_all_edges_mask 7
#define k_below_plane_mask 8
// Three edge distances precede the signed height above the face.
enum { k_triangle_height_lane = 3 };
#define k_float_max 3.402823466e+38f
#define k_degenerate_length_squared 1.4210854715202004e-14f

// Each array fills one vector. XOR with the sign bits reverses all four components.
static __declspec(align(16)) const float g_physlib_interpolation_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4] =
{
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask
};

// corner indices: the corner before a corner at [i], and after it at [i + 2]
static const signed char g_physlib_triangle_neighbor_table[5] = {2, 0, 1, 2, 0};

// Transforms a point to world coordinates or four signed distances to the triangle's planes.
inline __m128 physlib_capsule_triangle_place_point(c_query_transform const *frame, __m128 const *point)
{
	__m128 local_point = *point;
	__m128 z = _mm_add_ps(_mm_mul_ps(frame->axes[2], _mm_shuffle_ps(local_point, local_point, k_shuffle_splat_z)),
		frame->position);
	__m128 y = _mm_mul_ps(frame->axes[1], _mm_shuffle_ps(local_point, local_point, k_shuffle_splat_y));
	__m128 x = _mm_mul_ps(frame->axes[0], _mm_shuffle_ps(local_point, local_point, k_shuffle_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// A moving body supplies its previous and current centers of mass and a coordinate frame.
// A placed query stores its bounds in the two center fields.
// The contact search uses the frame to put the capsule ends and triangle corners in world space.
struct s_physlib_capsule_triangle_placement
{
	__m128 previous_center;
	__m128 current_center;
	c_query_transform frame;
};

// The shape of either side as the search reads it: a radius, then the triangle's three corners or the
// capsule's two endpoints. s_physlib_capsule_query_triangle has the same fields for a triangle alone.
struct s_physlib_capsule_triangle_shape
{
	void const *table; // the virtual function table
	long reference_data; // size and flags followed by the reference count
	long user_value;
	float radius;
	__m128 vertices[k_physlib_triangle_corner_count];
};

// one side of a query: a shape, the key of the part concerned, where it sits, and the side it is a part of
struct s_physlib_capsule_triangle_body
{
	s_physlib_capsule_triangle_shape const *shape;
	long key;
	s_physlib_capsule_triangle_placement const *placement;
	s_physlib_capsule_triangle_body const *parent;
};

// takes the pairs a query finds
class c_physlib_capsule_triangle_overlap_collector
{
public:
	virtual void unused_destructor_slot() {}
	virtual void add_pair(void const *capsule_body, void const *triangle_body) {}
};

// a contact as a collector takes it: its point, with the separation in the fourth term, its normal, and the
// two sides
struct s_physlib_capsule_triangle_contact
{
	__m128 point;
	__m128 normal;
	void const *capsule_body;
	void const *triangle_body;
};

// the cross product of two vectors' first three terms
inline __m128 physlib_capsule_triangle_cross(__m128 const &first, __m128 const &second)
{
	__m128 second_yzx = _mm_shuffle_ps(second, second, k_shuffle_yzx);
	__m128 first_zxy = _mm_shuffle_ps(first, first, k_shuffle_zxy);
	__m128 second_term = _mm_mul_ps(first_zxy, second_yzx);
	__m128 second_zxy = _mm_shuffle_ps(second, second, k_shuffle_zxy);
	__m128 first_yzx = _mm_shuffle_ps(first, first, k_shuffle_yzx);
	return _mm_sub_ps(_mm_mul_ps(first_yzx, second_zxy), second_term);
}

// the sum of a vector's first three terms, in the first
inline __m128 physlib_capsule_triangle_sum_xyz(__m128 const &vector)
{
	return _mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_y), vector));
}

// a vector of four copies of a float
inline __m128 physlib_capsule_triangle_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

// Scales all four components using the length of the first three.
// One Newton step refines the processor's estimate of the reciprocal length.
inline __m128 physlib_capsule_triangle_normalized(__m128 const &vector)
{
	__m128 const sum = physlib_capsule_triangle_sum_xyz(_mm_mul_ps(vector, vector));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	return _mm_mul_ps(_mm_shuffle_ps(scale, scale, k_shuffle_splat_x), vector);
}

// Writes x, y and z into the vector and sets its fourth component to zero.
inline void physlib_capsule_triangle_set_vector(__m128 &vector, float x, float y, float z)
{
	float *terms = vector.m128_f32;
	terms[3] = 0.0f;
	terms[0] = x;
	terms[1] = y;
	terms[2] = z;
}

// a truth value of one byte, written this way to match the original's code
struct s_physlib_capsule_triangle_flag
{
	bool value;

	s_physlib_capsule_triangle_flag(bool value_)
	{
		value = value_;
	}
};

// a vector whose terms can be used as floats
struct s_physlib_capsule_triangle_vector
{
	__m128 value;

	void operator=(__m128 const &other)
	{
		value = other;
	}
	float &operator()(int index)
	{
		return value.m128_f32[index];
	}
	float const &operator()(int index) const
	{
		return value.m128_f32[index];
	}
};

// One of the three slots that the contact search fills with a point and its normal. The point's fourth
// term holds the separation.
// The segment search reads these slots as s_physlib_capsule_segment_contact and takes
// the fourth term as the limit that a new contact has to beat. Only an improvement in slot 0
// lets nearly parallel segments improve slots 1 and 2. The search leaves IDs unset.
struct s_physlib_capsule_triangle_candidate
{
	s_physlib_capsule_triangle_vector point;
	s_physlib_capsule_triangle_vector normal;
	unsigned short id;
};

// Finds contacts between the capsule and the rounded triangle. Every caller must supply three slots,
// even for queries that use only two. The search sets all three separations first.
// A slot that gets no contact keeps the largest float or the tolerance there.
// Negative separation means overlap. Points include the triangle's radius. Normals usually point outward.
// If both ends lie outside the same edge, edges_as_segments (an _outside_edge_mode_ value) lets that edge yield
// up to three contacts.
__forceinline void physlib_capsule_triangle_find_contacts(void const *capsule_body, void const *triangle_body,
	void const *input, s_physlib_triangle_measures const *measures, int edges_as_segments,
	s_physlib_capsule_triangle_candidate *contacts)
{
	s_physlib_capsule_triangle_shape const *capsule = ((s_physlib_capsule_triangle_body const *)capsule_body)->shape;
	s_physlib_capsule_triangle_shape const *triangle = ((s_physlib_capsule_triangle_body const *)triangle_body)->shape;
	__m128 ends[k_capsule_endpoint_count];
	__m128 corners[k_physlib_triangle_corner_count];
	__m128 direction;
	// Transform both shapes into world space and build the triangle's edge and face planes.
	{
		c_query_transform const *frame = &((s_physlib_capsule_triangle_body const *)capsule_body)->placement->frame;
		__m128 const *end = capsule->vertices;
		__m128 *placed = ends;
		for (int count = k_capsule_endpoint_count; count != 0; count--)
		{
			*placed = physlib_capsule_triangle_place_point(frame, end);
			placed++;
			end++;
		}
	}
	{
		__m128 const *corner = triangle->vertices;
		c_query_transform const *frame = &((s_physlib_capsule_triangle_body const *)triangle_body)->placement->frame;
		__m128 *placed = corners;
		for (int count = k_physlib_triangle_corner_count; count != 0; count--)
		{
			*placed = physlib_capsule_triangle_place_point(frame, corner);
			placed++;
			corner++;
		}
	}
	s_physlib_triangle_planes planes;
	__m128 normal;
	physlib_triangle_build_plane_matrix(corners, measures, &planes, &normal);

	// each end's distances outside the three edges and, as the fourth term, its height above the triangle
	__m128 plane_distances[k_capsule_endpoint_count];
	plane_distances[0] = _mm_sub_ps(ends[0], corners[0]);
	plane_distances[1] = _mm_sub_ps(ends[1], corners[0]);
	{
		// The four plane columns fit the three axes and translation of a transform.
		c_query_transform const *frame = (c_query_transform const *)&planes;
		__m128 *end_distances = plane_distances;
		for (int count = k_capsule_endpoint_count; count != 0; count--)
		{
			*end_distances = physlib_capsule_triangle_place_point(frame, end_distances);
			end_distances++;
		}
	}
	float const combined_radius = capsule->radius + triangle->radius;
	float const reach = combined_radius + ((s_physlib_contact_query_input const *)input)->tolerance;
	// Unused slots keep the largest float or the tolerance itself. Callers test for strictly less.
	contacts[0].point(s_physlib_closest_hit::k_physlib_hit_distance_lane) = k_float_max;
	contacts[1].point(s_physlib_closest_hit::k_physlib_hit_distance_lane) = k_float_max;
	contacts[2].point(s_physlib_closest_hit::k_physlib_hit_distance_lane) = k_float_max;
	// Reject pairs whose endpoints both lie past the reach outside one plane or below the triangle.
	__m128 const reach4 = physlib_capsule_triangle_splat(reach);
	if (_mm_movemask_ps(_mm_cmplt_ps(reach4, plane_distances[1])) & _mm_movemask_ps(_mm_cmplt_ps(reach4, plane_distances[0])))
	{
		return;
	}
	if (plane_distances[0].m128_f32[k_triangle_height_lane] < -reach && plane_distances[1].m128_f32[k_triangle_height_lane] < -reach)
	{
		return;
	}

	// Bits 0 to 2 mark the edges an end lies inside. Bit 3 marks an end below the face. Negative zero sets a bit.
	int signs[k_capsule_endpoint_count];
	signs[0] = _mm_movemask_ps(plane_distances[0]);
	signs[1] = _mm_movemask_ps(plane_distances[1]);
	if ((signs[0] ^ signs[1]) & k_below_plane_mask)
	{
		// Interpolate the three edge distances where the segment meets the face plane.
		float const along = plane_distances[0].m128_f32[k_triangle_height_lane] /
			(plane_distances[0].m128_f32[k_triangle_height_lane] - plane_distances[1].m128_f32[k_triangle_height_lane]);
		__m128 const along4 = physlib_capsule_triangle_splat(along);
		__m128 const crossing = _mm_add_ps(
			_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, along4), plane_distances[0]),
			_mm_mul_ps(along4, plane_distances[1]));
		if ((_mm_movemask_ps(crossing) & k_inside_all_edges_mask) == k_inside_all_edges_mask)
		{
			// The intersection counts as inside the triangle. Keep just one contact in slot 1.
			// First try escaping through a face using the end nearest the plane whose projection
			// lies inside the triangle. Then try escaping past each edge.
			s_physlib_capsule_triangle_candidate *contact = &contacts[1];
			contact->point(s_physlib_closest_hit::k_physlib_hit_distance_lane) = -k_float_max;
			for (int end = 0; end < k_capsule_endpoint_count; end++)
			{
				int const sign = signs[end];
				if ((sign & k_inside_all_edges_mask) == k_inside_all_edges_mask)
				{
					float const separation = -(float)fabs(plane_distances[end].m128_f32[k_triangle_height_lane]) - combined_radius;
					if (separation > contact->point(s_physlib_closest_hit::k_physlib_hit_distance_lane))
					{
						if (sign & k_below_plane_mask)
						{
							contact->normal = normal;
							float const shift = triangle->radius - plane_distances[end].m128_f32[k_triangle_height_lane];
							contact->point = _mm_add_ps(ends[end], _mm_mul_ps(physlib_capsule_triangle_splat(shift), normal));
						}
						else
						{
							contact->normal = _mm_xor_ps(normal, *(__m128 const *)g_physlib_vector_sign_mask);
							float const shift = -triangle->radius - plane_distances[end].m128_f32[k_triangle_height_lane];
							contact->point = _mm_add_ps(ends[end], _mm_mul_ps(physlib_capsule_triangle_splat(shift), normal));
						}
						contact->point(s_physlib_closest_hit::k_physlib_hit_distance_lane) = separation;
					}
				}
			}
			// Check whether exiting past an edge is shallower than exiting through a face.
			// Each lane measures how far the capsule axis extends along one plane normal.
			__m128 change = _mm_sub_ps(plane_distances[1], plane_distances[0]);
			float const rise_squared = change.m128_f32[k_triangle_height_lane] * change.m128_f32[k_triangle_height_lane];
			float const height = plane_distances[0].m128_f32[k_triangle_height_lane];
			for (int edge = 0; edge < k_physlib_triangle_edge_count; edge++)
			{
				float height_change = change.m128_f32[k_triangle_height_lane];
				float edge_distance_change = change.m128_f32[edge];
				float const inverse = 1.0f / (edge_distance_change * edge_distance_change + rise_squared);
				// Find the squared distance to the edge's line using the height and signed edge distance.
				// For a shallower escape, axis_fraction locates the closest point on the capsule axis
				// to the edge line. Only points near or between the capsule ends qualify.
				// Combine the outward edge normal and the face normal to get a direction perpendicular
				// to both the capsule axis and the edge. Choose its sign to point out past the edge.
				// The distance calculation is written this way to match the original's code.
				float const volatile &height_for_offset = plane_distances[0].m128_f32[k_triangle_height_lane];
				float const offset = height_for_offset * edge_distance_change -
					change.m128_f32[k_triangle_height_lane] * plane_distances[0].m128_f32[edge];
				float const distance_squared = offset * offset * inverse;
				if (distance_squared < (contact->point(s_physlib_closest_hit::k_physlib_hit_distance_lane) + combined_radius) *
					(contact->point(s_physlib_closest_hit::k_physlib_hit_distance_lane) + combined_radius))
				{
					float const axis_fraction = -((edge_distance_change * plane_distances[0].m128_f32[edge]) +
						change.m128_f32[k_triangle_height_lane] * height) * inverse;
					if (axis_fraction > k_capsule_axis_fraction_min && axis_fraction < k_capsule_axis_fraction_max)
					{
						__m128 edge_normal;
						physlib_capsule_triangle_set_vector(edge_normal,
							planes.columns[0].value.m128_f32[edge],
							planes.columns[1].value.m128_f32[edge],
							planes.columns[2].value.m128_f32[edge]);
						if (change.m128_f32[k_triangle_height_lane] < 0.0f)
						{
							height_change = -change.m128_f32[k_triangle_height_lane];
							edge_distance_change = -edge_distance_change;
						}
						__m128 const edge_normal_factor = physlib_capsule_triangle_splat(height_change);
						float const distance = (float)sqrt(distance_squared);
						edge_normal = _mm_mul_ps(edge_normal_factor, edge_normal);
						__m128 const face_normal_factor = physlib_capsule_triangle_splat(-edge_distance_change);
						contact->normal = physlib_capsule_triangle_normalized(
							_mm_add_ps(edge_normal, _mm_mul_ps(face_normal_factor, normal)));
						__m128 const axis_fraction4 = physlib_capsule_triangle_splat(axis_fraction);
						float const negative_distance = -distance;
						contact->point = _mm_add_ps(
							_mm_add_ps(
								_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, axis_fraction4), ends[0]),
								_mm_mul_ps(axis_fraction4, ends[1])),
							_mm_mul_ps(physlib_capsule_triangle_splat(triangle->radius - negative_distance), contact->normal.value));
						contact->point(s_physlib_closest_hit::k_physlib_hit_distance_lane) = negative_distance - combined_radius;
					}
				}
			}
			return;
		}
	}

	// Normally each end gives a face contact or one search against the edges it lies outside.
	// If both ends lie outside the same edge, the update tests such edges as rounded segments.
	// Other queries make one search over all edges that either end lies outside.
	{
		direction = _mm_sub_ps(ends[1], ends[0]);
		int end = 0;
		s_physlib_capsule_triangle_candidate *contact = contacts;
		s_physlib_capsule_triangle_flag search_both_ends_together = false;
		if (((signs[0] | signs[1]) & k_inside_all_edges_mask) != k_inside_all_edges_mask)
		{
			if (edges_as_segments)
			{
				// each edge that both ends lie outside of, taken as a segment with the triangle's radius
				float const tolerance = ((s_physlib_contact_query_input const *)input)->tolerance;
				contacts[0].point(s_physlib_closest_hit::k_physlib_hit_distance_lane) = tolerance;
				contacts[1].point(s_physlib_closest_hit::k_physlib_hit_distance_lane) = tolerance;
				contacts[2].point(s_physlib_closest_hit::k_physlib_hit_distance_lane) = tolerance;
				__m128 segment[k_capsule_endpoint_count];
				// The original runs the empty constructor for each endpoint before filling it.
				vector_constructor_iterator(segment, sizeof(__m128), k_capsule_endpoint_count,
					physlib_noop_constructor);
				int mask = signs[0] | signs[1];
				int bit = 1;
				for (int edge = 0; edge < k_physlib_triangle_edge_count; bit <<= 1, edge++)
				{
					if (mask & bit)
					{
						continue;
					}
					segment[0] = corners[g_physlib_triangle_neighbor_table[edge + 2]];
					segment[1] = corners[g_physlib_triangle_neighbor_table[edge]];
					physlib_capsule_segment_get_contacts((s_physlib_capsule_segment_body const *)capsule_body,
						segment, triangle->radius, (s_physlib_capsule_segment_contact *)contacts);
				}
				return;
			}
			// Jump straight to one edge search for both ends. The break below skips the second pass.
			// The jump into the loop is written this way to match the original's code.
			search_both_ends_together = true;
			goto edges;
		}
		// Emit a face contact for an endpoint inside all edges, or search eligible edges otherwise.
		for (; end < k_capsule_endpoint_count;)
		{
			if ((signs[end] & k_inside_all_edges_mask) == k_inside_all_edges_mask)
			{
				if (signs[end] & k_below_plane_mask)
				{
					float const shift = -triangle->radius - plane_distances[end].m128_f32[k_triangle_height_lane];
					contact->point = _mm_add_ps(ends[end], _mm_mul_ps(physlib_capsule_triangle_splat(shift), normal));
					contact->point(s_physlib_closest_hit::k_physlib_hit_distance_lane) = -plane_distances[end].m128_f32[k_triangle_height_lane] - combined_radius;
					contact->normal = _mm_xor_ps(normal, *(__m128 const *)g_physlib_vector_sign_mask);
				}
				else
				{
					float const shift = triangle->radius - plane_distances[end].m128_f32[k_triangle_height_lane];
					contact->point = _mm_add_ps(ends[end], _mm_mul_ps(physlib_capsule_triangle_splat(shift), normal));
					contact->point(s_physlib_closest_hit::k_physlib_hit_distance_lane) = plane_distances[end].m128_f32[k_triangle_height_lane] - combined_radius;
					contact->normal = normal;
				}
			}
			else
			{
			edges:
				int bit = 1;
				for (int edge = 0; edge < k_physlib_triangle_edge_count; bit <<= 1, edge++)
				{
					if (!search_both_ends_together.value)
					{
						if (signs[end] & bit)
						{
							continue;
						}
					}
					else if (signs[0] & (bit & signs[1]))
					{
						continue;
					}
					__m128 const *start = &corners[g_physlib_triangle_neighbor_table[edge + 2]];
					__m128 const side = _mm_sub_ps(corners[g_physlib_triangle_neighbor_table[edge]], *start);
					s_physlib_segment_closest_points closest;
					int const clamped = physlib_segments_find_closest_points(&ends[0], &direction, start, &side, &closest);
					float const limit = combined_radius + contact->point(s_physlib_closest_hit::k_physlib_hit_distance_lane);
					if (!(closest.distance_squared < limit * limit))
					{
						continue;
					}
					// Skip contacts clamped to the other capsule endpoint when each end is handled separately.
					// A search for both ends together keeps them. There the store to end chooses nothing. The later
					// edges then test the other flag here, which leads to the same path, and the loop over the ends
					// stops after this search.
					if (clamped & (k_first_segment_end_flag << end))
					{
						if (!search_both_ends_together.value)
						{
							continue;
						}
						end = 1;
					}
					// Interior points use the cross product. A clamped point uses the edge-to-axis offset.
					// If that offset is at most 2^-23 long, use the cross product or, if also that small,
					// the outward edge normal. In both cases the edge normal also replaces the offset.
					// Reverse the normal if its dot product with the offset or its replacement is negative.
					// The separation then comes from the edge normal's extent along the chosen direction,
					// not from the tiny distance itself. It also sets the distance limit for the next edge.
					__m128 across;
					if (clamped == 0)
					{
						across = physlib_capsule_triangle_cross(direction, side);
					}
					else if (!(closest.distance_squared <= k_degenerate_length_squared))
					{
						across = closest.offset;
					}
					else
					{
						physlib_capsule_triangle_set_vector(closest.offset,
							planes.columns[0].value.m128_f32[edge],
							planes.columns[1].value.m128_f32[edge],
							planes.columns[2].value.m128_f32[edge]);
						across = physlib_capsule_triangle_cross(direction, side);
						float length_squared;
						_mm_store_ss(&length_squared, physlib_capsule_triangle_sum_xyz(_mm_mul_ps(across, across)));
						if (length_squared <= k_degenerate_length_squared)
						{
							across = closest.offset;
						}
					}
					across = physlib_capsule_triangle_normalized(across);
					float dot;
					_mm_store_ss(&dot, physlib_capsule_triangle_sum_xyz(_mm_mul_ps(across, closest.offset)));
					float distance = dot;
					if (dot < 0.0f)
					{
						across = _mm_xor_ps(across, *(__m128 const *)g_physlib_vector_sign_mask);
						distance = -dot;
					}
					contact->point = _mm_add_ps(closest.first_point,
						_mm_mul_ps(physlib_capsule_triangle_splat(triangle->radius - distance), across));
					contact->point(s_physlib_closest_hit::k_physlib_hit_distance_lane) = distance - combined_radius;
					contact->normal = across;
				}
				if (search_both_ends_together.value)
				{
					break;
				}
			}
			contact++;
			end++;
		}
	}
}

// a contact kept: its point, with the separation in the fourth term, its normal, and its id
struct s_physlib_capsule_triangle_kept_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_capsule_triangle_kept_contacts, s_physlib_capsule_triangle_kept_contact);

// The collision output, which starts with the address of the list that contacts are added to.
struct s_physlib_capsule_triangle_results
{
	s_physlib_capsule_triangle_kept_contacts *contacts;
};

// The contact manager of the pair, which gives out the ids of contacts and takes them back. The id
// k_physlib_contact_id_none means that it did not take the contact.
class c_physlib_capsule_triangle_contact_owner
{
public:
	virtual void unused_destructor_slot() {}
	virtual unsigned short add_contact(void const *capsule_body, void const *triangle_body, void const *input, s_physlib_capsule_segment_contact *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// The agent as the update sees it: the contact manager, the ids of the three contacts (k_physlib_contact_id_none
// for none), and the triangle's measures.
struct s_physlib_capsule_triangle_agent_layout
{
	char reference_header[8]; // virtual table pointer, size and flags, reference count
	c_physlib_capsule_triangle_contact_owner *owner;
	unsigned short ids[k_capsule_triangle_contact_count];
	s_physlib_triangle_measures measures;
};

// Adds the contacts within the tolerance to the results. Each slot keeps the id that the contact manager
// gave it while its separation stays below the tolerance, and gives the id back after that. A contact for
// which the manager has no id is left out.
// @retail 0x2f4440
void c_physlib_capsule_triangle_update::physlib_capsule_triangle_agent_update(
	void const *capsule_body, void const *triangle_body, void const *input, void *output)
{
	physlib_timer_try_append("TtCapsuleTri");
	s_physlib_capsule_triangle_agent_layout *agent = (s_physlib_capsule_triangle_agent_layout *)this;
	s_physlib_capsule_triangle_candidate points[k_capsule_triangle_contact_count];
	physlib_capsule_triangle_find_contacts(capsule_body, triangle_body, input, &agent->measures, _outside_edge_mode_segments, points);
	for (int i = 0; i < k_capsule_triangle_contact_count; i++)
	{
		if (points[i].point(s_physlib_closest_hit::k_physlib_hit_distance_lane) < ((s_physlib_contact_query_input const *)input)->tolerance)
		{
			if (agent->ids[i] == k_physlib_contact_id_none)
			{
				agent->ids[i] = agent->owner->add_contact(capsule_body, triangle_body, input, (s_physlib_capsule_segment_contact *)&points[i]);
				if (agent->ids[i] == k_physlib_contact_id_none)
				{
					continue;
				}
			}
			// The update needs the growable array behind the output to reserve a slot.
			s_physlib_capsule_triangle_kept_contact &kept = ((s_physlib_capsule_triangle_results *)output)->contacts->next_slot();
			kept.point = points[i].point.value;
			kept.normal = points[i].normal.value;
			kept.id = agent->ids[i];
		}
		else if (agent->ids[i] != k_physlib_contact_id_none)
		{
			agent->owner->release_id(agent->ids[i]);
			agent->ids[i] = k_physlib_contact_id_none;
		}
	}
	physlib_timer_try_append("Et");
}

// takes the contacts a query finds
class c_physlib_capsule_triangle_collector
{
public:
	virtual void unused_destructor_slot() {}
	virtual void add_contact(s_physlib_capsule_triangle_contact const *contact) {}
};

// Returns true and writes the closer contact's point and normal if its separation is below tolerance.
// Otherwise returns false and leaves out unchanged.
__forceinline bool physlib_capsule_triangle_get_closest(void const *capsule_body, void const *triangle_body, void const *input, s_physlib_triangle_measures const *measures, s_physlib_capsule_triangle_contact *out)
{
	s_physlib_capsule_triangle_candidate contacts[k_capsule_triangle_contact_count];
	physlib_capsule_triangle_find_contacts(capsule_body, triangle_body, input, measures, _outside_edge_mode_closest, contacts);
	if (contacts[0].point(s_physlib_closest_hit::k_physlib_hit_distance_lane) <
		contacts[1].point(s_physlib_closest_hit::k_physlib_hit_distance_lane))
	{
		if (contacts[0].point(s_physlib_closest_hit::k_physlib_hit_distance_lane) < ((s_physlib_contact_query_input const *)input)->tolerance)
		{
			out->point = contacts[0].point.value;
			out->normal = contacts[0].normal.value;
			return true;
		}
		return false;
	}
	if (contacts[1].point(s_physlib_closest_hit::k_physlib_hit_distance_lane) < ((s_physlib_contact_query_input const *)input)->tolerance)
	{
		out->point = contacts[1].point.value;
		out->normal = contacts[1].normal.value;
		return true;
	}
	return false;
}

// Returns true if the separation is negative, which means the shapes overlap.
// The conversion through double is written this way to match the original's code.
inline bool physlib_capsule_triangle_is_below_zero(float value)
{
	double const wide = value;
	return (float)wide < 0.0f;
}

// Passes the pair to the collector when either contact has a negative separation.
__forceinline void physlib_capsule_triangle_report_pair(s_physlib_capsule_triangle_candidate const *contacts, void const *capsule_body, void const *triangle_body, void *collector)
{
	if (physlib_capsule_triangle_is_below_zero(contacts[0].point(s_physlib_closest_hit::k_physlib_hit_distance_lane)) ||
		contacts[1].point(s_physlib_closest_hit::k_physlib_hit_distance_lane) < 0.0f)
	{
		((c_physlib_capsule_triangle_overlap_collector *)collector)->add_pair(capsule_body, triangle_body);
	}
}

// Passes the closer contact to the collector if its separation is strictly below tolerance.
// The search uses the triangle measures that the agent keeps.
// @retail 0x2f4f00
void c_physlib_capsule_triangle_distance::physlib_capsule_triangle_agent_closest(void const *capsule_body, void const *triangle_body, void const *input, void *collector)
{
	physlib_timer_try_append("TtCapsuleTriangle");
	s_physlib_capsule_triangle_contact contact;
	contact.capsule_body = capsule_body;
	contact.triangle_body = triangle_body;
	if (physlib_capsule_triangle_get_closest(capsule_body, triangle_body, input,
		&((s_physlib_capsule_triangle_agent_layout const *)this)->measures, &contact))
	{
		((c_physlib_capsule_triangle_collector *)collector)->add_contact(&contact);
	}
	physlib_timer_try_append("Et");
}

// Reports the closer contact if its separation is below tolerance.
// Without an agent, this query computes the triangle's measures on each call.
// @retail 0x2f5960
void __cdecl physlib_capsule_triangle_closest_points(void const *capsule_body, void const *triangle_body, void const *input, void *collector)
{
	physlib_timer_try_append("TtCapsuleTriangle");
	s_physlib_triangle_measures measures;
	physlib_triangle_get_normalization_factors(((s_physlib_capsule_triangle_body const *)triangle_body)->shape->vertices, &measures);
	s_physlib_capsule_triangle_contact contact;
	contact.capsule_body = capsule_body;
	contact.triangle_body = triangle_body;
	if (physlib_capsule_triangle_get_closest(capsule_body, triangle_body, input,
		(s_physlib_triangle_measures const *)&measures, &contact))
	{
		((c_physlib_capsule_triangle_collector *)collector)->add_contact(&contact);
	}
	physlib_timer_try_append("Et");
}

// Reports the pair to the collector if either contact has negative separation.
// The search uses the supplied triangle measures.
__forceinline void physlib_capsule_triangle_report_overlap(void const *capsule_body, void const *triangle_body, void const *input, s_physlib_triangle_measures const *measures, void *collector)
{
	s_physlib_capsule_triangle_candidate contacts[k_capsule_triangle_contact_count];
	physlib_capsule_triangle_find_contacts(capsule_body, triangle_body, input, measures, _outside_edge_mode_closest, contacts);
	physlib_capsule_triangle_report_pair(contacts, capsule_body, triangle_body, collector);
}

// Passes the pair to the collector if either candidate has negative separation.
// The search uses the triangle measures that the agent keeps.
// @retail 0x2f63d0
void c_physlib_capsule_triangle_overlap::physlib_capsule_triangle_agent_penetrations(void const *capsule_body, void const *triangle_body, void const *input, void *collector)
{
	physlib_timer_try_append("TtCapsuleTriangle");
	s_physlib_capsule_triangle_body const *capsule_side = (s_physlib_capsule_triangle_body const *)capsule_body;
	physlib_capsule_triangle_report_overlap(capsule_side, triangle_body, input,
		&((s_physlib_capsule_triangle_agent_layout const *)this)->measures, collector);
	physlib_timer_try_append("Et");
}

// Reports the pair if either contact has negative separation.
// Without an agent, this query computes the triangle's measures on each call.
// @retail 0x2f6db0
void __cdecl physlib_capsule_triangle_penetrations(void const *capsule_body, void const *triangle_body, void const *input, void *collector)
{
	physlib_timer_try_append("TtCapsuleTriangle");
	s_physlib_triangle_measures measures;
	physlib_triangle_get_normalization_factors(((s_physlib_capsule_triangle_body const *)triangle_body)->shape->vertices, &measures);
	s_physlib_capsule_triangle_body const *capsule_side = (s_physlib_capsule_triangle_body const *)capsule_body;
	physlib_capsule_triangle_report_overlap(capsule_side, triangle_body, input,
		(s_physlib_triangle_measures const *)&measures, collector);
	physlib_timer_try_append("Et");
}
