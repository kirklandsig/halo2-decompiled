// @flags /O2 /GL-
// Havok (third-party physics library): the contacts, the closest point and the overlap of a capsule and a
// triangle, which has two sides and a radius of its own. The agent stores the triangle's measures.
// The free functions compute them on each call. Each query marks its start and end when the timing
// buffer has room.
#include "havok_agent_queries.h"
#include "array_construction.h"
#include "havok_timer_marks.h"
#include "havok_growable_array.h"
#include "havok_capsule_triangle.h"
#include <math.h>
#include <xmmintrin.h>
#include "havok_capsule_triangle_queries.h"
#include "havok_triangle_distance_queries.h"
#include "havok_capsule_capsule_contacts.h"
#include "havok_default_construction.h"

enum
{
	k_capsule_endpoint_count = 2,
	k_triangle_corner_count = 3,
	k_triangle_edge_count = 3,
	k_capsule_triangle_contact_count = 3,
	k_invalid_contact_id = 0xffff
};

enum
{
	_outside_edge_mode_closest = 0,
	_outside_edge_mode_segments = 1
};

#define k_inside_all_edges_mask 7
#define k_below_plane_mask 8
#define k_float_max 3.402823466e+38f
#define k_degenerate_length_squared 1.4210854715202004e-14f

static __declspec(align(16)) const float g_havok_interpolation_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// corner indices: the corner before a corner at [i], and after it at [i + 2]
static const signed char g_havok_triangle_neighbor_table[5] = {2, 0, 1, 2, 0};

// three axes and a position
struct s_havok_capsule_triangle_frame
{
	__m128 axes[3];
	__m128 position;
};

// Converts a local point to the coordinate system in which the frame is defined.
inline __m128 havok_capsule_triangle_place_point(s_havok_capsule_triangle_frame const *frame, __m128 const *point)
{
	__m128 local_point = *point;
	__m128 z = _mm_add_ps(_mm_mul_ps(frame->axes[2], _mm_shuffle_ps(local_point, local_point, 0xaa)), frame->position);
	__m128 y = _mm_mul_ps(frame->axes[1], _mm_shuffle_ps(local_point, local_point, 0x55));
	__m128 x = _mm_mul_ps(frame->axes[0], _mm_shuffle_ps(local_point, local_point, 0x00));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// where a body sits: two vectors, then its frame
struct s_havok_capsule_triangle_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_capsule_triangle_frame frame;
};

// a capsule or a triangle: its radius and its points (two ends or three corners)
struct s_havok_capsule_triangle_shape
{
	void const *table;
	long field_4;
	long field_8;
	float radius;
	__m128 points[k_triangle_corner_count];
};

// one side of a query: a shape, the key of the part concerned, where it sits, and the side it is a part of
struct s_havok_capsule_triangle_body
{
	s_havok_capsule_triangle_shape const *shape;
	long key;
	s_havok_capsule_triangle_placement const *placement;
	s_havok_capsule_triangle_body const *parent;
};

// The settings of a query. A contact counts while its separation is below the tolerance.
struct s_havok_capsule_triangle_input
{
	long field_0;
	long field_4;
	float tolerance;
};

// takes the pairs a query finds
class c_havok_capsule_triangle_overlap_collector
{
public:
	virtual void slot_0() {}
	virtual void add_pair(void const *capsule_body, void const *triangle_body) {}
};

// a contact as a collector takes it: its point, with the separation in the fourth term, its normal, and the
// two sides
struct s_havok_capsule_triangle_contact
{
	__m128 point;
	__m128 normal;
	void const *a;
	void const *b;
};

// what havok_segments_find_closest_points gives: the closest point on the first segment, the offset to it
// from the closest point on the second, and the square of that offset's length
struct s_havok_segment_closest_points
{
	__m128 first_point;
	__m128 offset;
	float distance_squared;
};

// Returns 0 when both closest points lie inside their segments, else bits for the ends they were held to: 1
// the first segment's end, 2 its start, 4 the second segment's end, 8 its start.
int __cdecl havok_segments_find_closest_points(__m128 const *first_start, __m128 const *first_direction, __m128 const *second_start, __m128 const *second_direction, s_havok_segment_closest_points *result);

struct s_havok_triangle_plane_row
{
	__m128 value;
};

// The planes of the triangle as a frame. It turns an offset from the first corner into the distances outside
// the three edges and, as the fourth term, the height above the triangle.
struct s_havok_triangle_planes
{
	s_havok_triangle_plane_row rows[4];
};

// The agent stores the triangle measures after its three contact identifiers.
struct s_havok_capsule_triangle_weights_view
{
	char unknown0[0x14];
	s_havok_triangle_measures measures;
};

// the cross product of two vectors' first three terms
inline __m128 havok_capsule_triangle_cross(__m128 const &first, __m128 const &second)
{
	__m128 second_yzx = _mm_shuffle_ps(second, second, 0xc9);
	__m128 first_zxy = _mm_shuffle_ps(first, first, 0xd2);
	__m128 second_term = _mm_mul_ps(first_zxy, second_yzx);
	__m128 second_zxy = _mm_shuffle_ps(second, second, 0xd2);
	__m128 first_yzx = _mm_shuffle_ps(first, first, 0xc9);
	return _mm_sub_ps(_mm_mul_ps(first_yzx, second_zxy), second_term);
}

// the sum of a vector's first three terms, in the first
inline __m128 havok_capsule_triangle_sum_xyz(__m128 const &vector)
{
	return _mm_add_ss(_mm_shuffle_ps(vector, vector, 0xaa), _mm_add_ss(_mm_shuffle_ps(vector, vector, 0x55), vector));
}

// a vector of four copies of a float
inline __m128 havok_capsule_triangle_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// Scales all four components using the length of the first three.
inline __m128 havok_capsule_triangle_normalized(__m128 const &vector)
{
	__m128 const sum = havok_capsule_triangle_sum_xyz(_mm_mul_ps(vector, vector));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	return _mm_mul_ps(_mm_shuffle_ps(scale, scale, 0), vector);
}

// a vector of three terms and a zero
inline void havok_capsule_triangle_set_vector(__m128 &vector, float x, float y, float z)
{
	float *terms = (float *)&vector;
	terms[3] = 0.0f;
	terms[0] = x;
	terms[1] = y;
	terms[2] = z;
}

// a truth value of one byte, written this way to match the original's code
struct s_havok_capsule_triangle_flag
{
	bool value;

	s_havok_capsule_triangle_flag(bool value_)
	{
		value = value_;
	}
};

// a vector whose terms can be used as floats
struct s_havok_capsule_triangle_vector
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

// a contact found: its point, with the separation in the fourth term, its normal, and room for an id, which
// is not set here
struct s_havok_capsule_triangle_candidate
{
	s_havok_capsule_triangle_vector point;
	s_havok_capsule_triangle_vector normal;
	unsigned short id;
};

struct s_havok_capsule_segment_contact;
struct s_havok_capsule_segment_body;


// Finds up to two contacts between capsule_body and triangle_body. Each point includes the triangle's radius.
// The normal points out from the triangle and negative separation means overlap.
// With edges_as_segments, there can be three contacts when both ends lie outside the same edge.
__forceinline void havok_capsule_triangle_find_contacts(void const *capsule_body, void const *triangle_body, void const *input, s_havok_triangle_measures const *measures, int edges_as_segments, s_havok_capsule_triangle_candidate *contacts)
{
	s_havok_capsule_triangle_shape const *capsule = ((s_havok_capsule_triangle_body const *)capsule_body)->shape;
	s_havok_capsule_triangle_shape const *triangle = ((s_havok_capsule_triangle_body const *)triangle_body)->shape;
	__m128 ends[k_capsule_endpoint_count];
	__m128 corners[k_triangle_corner_count];
	__m128 direction;
	// Transform both shapes into world space and build the triangle's edge and face planes.
	{
		s_havok_capsule_triangle_frame const *frame = &((s_havok_capsule_triangle_body const *)capsule_body)->placement->frame;
		__m128 const *end = capsule->points;
		__m128 *placed = ends;
		for (int count = k_capsule_endpoint_count; count != 0; count--)
		{
			*placed = havok_capsule_triangle_place_point(frame, end);
			placed++;
			end++;
		}
	}
	{
		__m128 const *corner = triangle->points;
		s_havok_capsule_triangle_frame const *frame = &((s_havok_capsule_triangle_body const *)triangle_body)->placement->frame;
		__m128 *placed = corners;
		for (int count = k_triangle_corner_count; count != 0; count--)
		{
			*placed = havok_capsule_triangle_place_point(frame, corner);
			placed++;
			corner++;
		}
	}
	s_havok_triangle_planes planes;
	__m128 normal;
	havok_triangle_build_plane_matrix(corners, measures, &planes, &normal);

	// each end's distances outside the three edges and, as the fourth term, above the triangle
	__m128 heights[k_capsule_endpoint_count];
	heights[0] = _mm_sub_ps(ends[0], corners[0]);
	heights[1] = _mm_sub_ps(ends[1], corners[0]);
	{
		s_havok_capsule_triangle_frame const *frame = (s_havok_capsule_triangle_frame const *)&planes;
		__m128 *height = heights;
		for (int count = k_capsule_endpoint_count; count != 0; count--)
		{
			*height = havok_capsule_triangle_place_point(frame, height);
			height++;
		}
	}
	float const radius = capsule->radius + triangle->radius;
	float const reach = radius + ((s_havok_capsule_triangle_input const *)input)->tolerance;
	// Unused slots keep the largest float or the tolerance itself. Callers test for strictly less.
	contacts[0].point(3) = k_float_max;
	contacts[1].point(3) = k_float_max;
	contacts[2].point(3) = k_float_max;
	// Reject pairs whose endpoints both lie past the reach outside one plane or below the triangle.
	__m128 const reach4 = havok_capsule_triangle_splat(reach);
	if (_mm_movemask_ps(_mm_cmplt_ps(reach4, heights[1])) & _mm_movemask_ps(_mm_cmplt_ps(reach4, heights[0])))
	{
		return;
	}
	if (heights[0].m128_f32[3] < -reach && heights[1].m128_f32[3] < -reach)
	{
		return;
	}

	// Bits 0 to 2 mark the edges an end lies inside. Bit 3 marks an end below the face.
	int signs[k_capsule_endpoint_count];
	signs[0] = _mm_movemask_ps(heights[0]);
	signs[1] = _mm_movemask_ps(heights[1]);
	if ((signs[0] ^ signs[1]) & k_below_plane_mask)
	{
		// The segment passes through the triangle's plane. crossing holds that point's distances outside the
		// three edges.
		float const along = heights[0].m128_f32[3] / (heights[0].m128_f32[3] - heights[1].m128_f32[3]);
		__m128 const along4 = havok_capsule_triangle_splat(along);
		__m128 const crossing = _mm_add_ps(
			_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, along4), heights[0]),
			_mm_mul_ps(along4, heights[1]));
		if ((_mm_movemask_ps(crossing) & k_inside_all_edges_mask) == k_inside_all_edges_mask)
		{
			// The segment crosses the triangle itself. Keep just one contact in slot 1.
			// First try escaping through a face using the end nearest the plane whose projection
			// lies inside the triangle. Then try escaping past each edge.
			s_havok_capsule_triangle_candidate *contact = &contacts[1];
			contact->point(3) = -k_float_max;
			for (int end = 0; end < k_capsule_endpoint_count; end++)
			{
				int const sign = signs[end];
				if ((sign & k_inside_all_edges_mask) == k_inside_all_edges_mask)
				{
					float const separation = -(float)fabs(heights[end].m128_f32[3]) - radius;
					if (separation > contact->point(3))
					{
						if (sign & k_below_plane_mask)
						{
							contact->normal = normal;
							float const shift = triangle->radius - heights[end].m128_f32[3];
							contact->point = _mm_add_ps(ends[end], _mm_mul_ps(havok_capsule_triangle_splat(shift), normal));
						}
						else
						{
							contact->normal = _mm_xor_ps(normal, *(__m128 const *)g_havok_vector_sign_mask);
							float const shift = -triangle->radius - heights[end].m128_f32[3];
							contact->point = _mm_add_ps(ends[end], _mm_mul_ps(havok_capsule_triangle_splat(shift), normal));
						}
						contact->point(3) = separation;
					}
				}
			}
			// Check whether exiting past an edge is shallower than exiting through a face.
			__m128 change = _mm_sub_ps(heights[1], heights[0]);
			float const rise_squared = change.m128_f32[3] * change.m128_f32[3];
			float const height = heights[0].m128_f32[3];
			for (int edge = 0; edge < k_triangle_edge_count; edge++)
			{
				float scale = change.m128_f32[3];
				float slope = change.m128_f32[edge];
				float const inverse = 1.0f / (slope * slope + rise_squared);
				// Find the squared distance to the edge's line using the height and signed edge distance. Written
				// this way to match the original's code.
				float const volatile &height_for_offset = heights[0].m128_f32[3];
				float const offset = height_for_offset * slope - change.m128_f32[3] * heights[0].m128_f32[edge];
				float const distance_squared = offset * offset * inverse;
				if (distance_squared < (contact->point(3) + radius) * (contact->point(3) + radius))
				{
					float const at = -((slope * heights[0].m128_f32[edge]) + change.m128_f32[3] * height) * inverse;
					if (at > -0.0001f && at < 1.0001f)
					{
						__m128 plane;
						havok_capsule_triangle_set_vector(plane,
							planes.rows[0].value.m128_f32[edge],
							planes.rows[1].value.m128_f32[edge],
							planes.rows[2].value.m128_f32[edge]);
						if (change.m128_f32[3] < 0.0f)
						{
							scale = -change.m128_f32[3];
							slope = -slope;
						}
						__m128 const scale4 = havok_capsule_triangle_splat(scale);
						float const distance = (float)sqrt(distance_squared);
						plane = _mm_mul_ps(scale4, plane);
						__m128 const slope4 = havok_capsule_triangle_splat(-slope);
						contact->normal = havok_capsule_triangle_normalized(_mm_add_ps(plane, _mm_mul_ps(slope4, normal)));
						__m128 const at4 = havok_capsule_triangle_splat(at);
						float const depth = -distance;
						contact->point = _mm_add_ps(
							_mm_add_ps(
								_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, at4), ends[0]),
								_mm_mul_ps(at4, ends[1])),
							_mm_mul_ps(havok_capsule_triangle_splat(triangle->radius - depth), contact->normal.value));
						contact->point(3) = depth - radius;
					}
				}
			}
			return;
		}
	}

	// Normally each end gives a face contact or a search along the capsule axis for the nearest eligible
	// edge. If both ends lie outside the same edge, the update tests each such edge as a rounded segment.
	// Closest point and overlap queries keep one result among edges with at least one end outside.
	{
		direction = _mm_sub_ps(ends[1], ends[0]);
		int end = 0;
		s_havok_capsule_triangle_candidate *contact = contacts;
		s_havok_capsule_triangle_flag outside = false;
		if (((signs[0] | signs[1]) & k_inside_all_edges_mask) != k_inside_all_edges_mask)
		{
			if (edges_as_segments)
			{
				// each edge that both ends lie outside of, taken as a segment with the triangle's radius
				float const tolerance = ((s_havok_capsule_triangle_input const *)input)->tolerance;
				contacts[0].point(3) = tolerance;
				contacts[1].point(3) = tolerance;
				contacts[2].point(3) = tolerance;
				__m128 segment[2];
				vector_constructor_iterator(segment, sizeof(__m128), 2, havok_noop_constructor);
				int mask = signs[0] | signs[1];
				int bit = 1;
				for (int edge = 0; edge < k_triangle_edge_count; bit <<= 1, edge++)
				{
					if (mask & bit)
					{
						continue;
					}
					segment[0] = corners[g_havok_triangle_neighbor_table[edge + 2]];
					segment[1] = corners[g_havok_triangle_neighbor_table[edge]];
					havok_capsule_segment_get_contacts((s_havok_capsule_segment_body const *)capsule_body,
						segment, triangle->radius, (s_havok_capsule_segment_contact *)contacts);
				}
				return;
			}
			// Jump straight to one edge search for both ends. The break below skips the second pass.
			// The jump into the loop is written this way to match the original's code.
			outside = true;
			goto edges;
		}
		// Emit a face contact for an endpoint inside all edges, or search eligible edges otherwise.
		for (; end < k_capsule_endpoint_count;)
		{
			if ((signs[end] & k_inside_all_edges_mask) == k_inside_all_edges_mask)
			{
				if (signs[end] & k_below_plane_mask)
				{
					float const shift = -triangle->radius - heights[end].m128_f32[3];
					contact->point = _mm_add_ps(ends[end], _mm_mul_ps(havok_capsule_triangle_splat(shift), normal));
					contact->point(3) = -heights[end].m128_f32[3] - radius;
					contact->normal = _mm_xor_ps(normal, *(__m128 const *)g_havok_vector_sign_mask);
				}
				else
				{
					float const shift = triangle->radius - heights[end].m128_f32[3];
					contact->point = _mm_add_ps(ends[end], _mm_mul_ps(havok_capsule_triangle_splat(shift), normal));
					contact->point(3) = heights[end].m128_f32[3] - radius;
					contact->normal = normal;
				}
			}
			else
			{
			edges:
				int bit = 1;
				for (int edge = 0; edge < k_triangle_edge_count; bit <<= 1, edge++)
				{
					if (!outside.value)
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
					__m128 const *start = &corners[g_havok_triangle_neighbor_table[edge + 2]];
					__m128 const side = _mm_sub_ps(corners[g_havok_triangle_neighbor_table[edge]], *start);
					s_havok_segment_closest_points closest;
					int const clamped = havok_segments_find_closest_points(&ends[0], &direction, start, &side, &closest);
					float const limit = radius + contact->point(3);
					if (!(closest.distance_squared < limit * limit))
					{
						continue;
					}
					// Skip contacts clamped to the other capsule endpoint when each end is handled separately.
					if (clamped & (1 << end))
					{
						if (!outside.value)
						{
							continue;
						}
						end = 1;
					}
					// Interior points use the cross product. A clamped point uses the offset unless its
					// length is at most 2^-23. In that case the outward edge normal replaces the offset
					// in the distance and sign tests. It also supplies the normal if the cross product
					// is that small.
					__m128 across;
					if (clamped == 0)
					{
						across = havok_capsule_triangle_cross(direction, side);
					}
					else if (!(closest.distance_squared <= k_degenerate_length_squared))
					{
						across = closest.offset;
					}
					else
					{
						havok_capsule_triangle_set_vector(closest.offset,
							planes.rows[0].value.m128_f32[edge],
							planes.rows[1].value.m128_f32[edge],
							planes.rows[2].value.m128_f32[edge]);
						across = havok_capsule_triangle_cross(direction, side);
						float length_squared;
						_mm_store_ss(&length_squared, havok_capsule_triangle_sum_xyz(_mm_mul_ps(across, across)));
						if (length_squared <= k_degenerate_length_squared)
						{
							across = closest.offset;
						}
					}
					across = havok_capsule_triangle_normalized(across);
					float dot;
					_mm_store_ss(&dot, havok_capsule_triangle_sum_xyz(_mm_mul_ps(across, closest.offset)));
					float distance = dot;
					if (dot < 0.0f)
					{
						across = _mm_xor_ps(across, *(__m128 const *)g_havok_vector_sign_mask);
						distance = -dot;
					}
					contact->point = _mm_add_ps(closest.first_point,
						_mm_mul_ps(havok_capsule_triangle_splat(triangle->radius - distance), across));
					contact->point(3) = distance - radius;
					contact->normal = across;
				}
				if (outside.value)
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
struct s_havok_capsule_triangle_kept_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_capsule_triangle_kept_contacts, s_havok_capsule_triangle_kept_contact);

struct s_havok_capsule_triangle_results
{
	s_havok_capsule_triangle_kept_contacts *contacts;
};

// The contact manager of the pair, which gives out the ids of contacts and takes them back. The id
// k_invalid_contact_id means that it did not take the contact.
class c_havok_capsule_triangle_contact_owner
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(void const *capsule_body, void const *triangle_body, void const *input, s_havok_capsule_segment_contact *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// The agent as the update sees it: the contact manager, the ids of the three contacts (k_invalid_contact_id
// for none), and the triangle's measures.
struct s_havok_capsule_triangle_agent_layout
{
	char unknown0[8];
	c_havok_capsule_triangle_contact_owner *owner;
	unsigned short ids[k_capsule_triangle_contact_count];
	s_havok_triangle_measures measures;
};

// Adds the contacts within the tolerance to the results. Each of the three keeps the id that the contact
// manager gave it as long as it is found, and gives the id back after that. A contact for which the manager
// has no id is left out.
// @retail 0x2f4440
void c_havok_capsule_triangle_update::havok_capsule_triangle_agent_update(void const *capsule_body, void const *triangle_body, void const *input, void *collector)
{
	havok_timer_try_append("TtCapsuleTri");
	s_havok_capsule_triangle_agent_layout *agent = (s_havok_capsule_triangle_agent_layout *)this;
	s_havok_capsule_triangle_candidate points[k_capsule_triangle_contact_count];
	havok_capsule_triangle_find_contacts(capsule_body, triangle_body, input, &agent->measures, _outside_edge_mode_segments, points);
	for (int i = 0; i < k_capsule_triangle_contact_count; i++)
	{
		if (points[i].point(3) < ((s_havok_capsule_triangle_input const *)input)->tolerance)
		{
			if (agent->ids[i] == k_invalid_contact_id)
			{
				agent->ids[i] = agent->owner->add_contact(capsule_body, triangle_body, input, (s_havok_capsule_segment_contact *)&points[i]);
				if (agent->ids[i] == k_invalid_contact_id)
				{
					continue;
				}
			}
			s_havok_capsule_triangle_kept_contact &kept = ((s_havok_capsule_triangle_results *)collector)->contacts->next_slot();
			kept.point = points[i].point.value;
			kept.normal = points[i].normal.value;
			kept.id = agent->ids[i];
		}
		else if (agent->ids[i] != k_invalid_contact_id)
		{
			agent->owner->release_id(agent->ids[i]);
			agent->ids[i] = k_invalid_contact_id;
		}
	}
	havok_timer_try_append("Et");
}

// takes the contacts a query finds
class c_havok_capsule_triangle_collector
{
public:
	virtual void slot_0() {}
	virtual void add_contact(s_havok_capsule_triangle_contact const *contact) {}
};

// Gives the contact with the smaller separation. Returns false when it is not within the tolerance.
__forceinline bool havok_capsule_triangle_get_closest(void const *capsule_body, void const *triangle_body, void const *input, s_havok_triangle_measures const *measures, s_havok_capsule_triangle_contact *out)
{
	s_havok_capsule_triangle_candidate contacts[k_capsule_triangle_contact_count];
	havok_capsule_triangle_find_contacts(capsule_body, triangle_body, input, measures, _outside_edge_mode_closest, contacts);
	if (contacts[0].point(3) < contacts[1].point(3))
	{
		if (contacts[0].point(3) < ((s_havok_capsule_triangle_input const *)input)->tolerance)
		{
			out->point = contacts[0].point.value;
			out->normal = contacts[0].normal.value;
			return true;
		}
		return false;
	}
	if (contacts[1].point(3) < ((s_havok_capsule_triangle_input const *)input)->tolerance)
	{
		out->point = contacts[1].point.value;
		out->normal = contacts[1].normal.value;
		return true;
	}
	return false;
}

// The turn through a double is written this way to match the original's code.
inline bool havok_capsule_triangle_is_below_zero(float value)
{
	double const wide = value;
	return (float)wide < 0.0f;
}

// Passes the pair to the collector when either contact has a negative separation.
__forceinline void havok_capsule_triangle_report_pair(s_havok_capsule_triangle_candidate const *contacts, void const *capsule_body, void const *triangle_body, void *collector)
{
	if (havok_capsule_triangle_is_below_zero(contacts[0].point(3)) || contacts[1].point(3) < 0.0f)
	{
		((c_havok_capsule_triangle_overlap_collector *)collector)->add_pair(capsule_body, triangle_body);
	}
}

// Passes the closer contact of the capsule and the triangle to the collector when it is within the tolerance,
// with the triangle's measures that the agent keeps.
// @retail 0x2f4f00
void c_havok_capsule_triangle_distance::havok_capsule_triangle_agent_closest(void const *capsule_body, void const *triangle_body, void const *input, void *collector)
{
	havok_timer_try_append("TtCapsuleTriangle");
	s_havok_capsule_triangle_contact contact;
	contact.a = capsule_body;
	contact.b = triangle_body;
	if (havok_capsule_triangle_get_closest(capsule_body, triangle_body, input,
		&((s_havok_capsule_triangle_weights_view const *)this)->measures, &contact))
	{
		((c_havok_capsule_triangle_collector *)collector)->add_contact(&contact);
	}
	havok_timer_try_append("Et");
}

// The same without an agent: the triangle's measures are worked out here.
// @retail 0x2f5960
void __cdecl havok_capsule_triangle_closest_points(void const *capsule_body, void const *triangle_body, void const *input, void *collector)
{
	havok_timer_try_append("TtCapsuleTriangle");
	s_havok_triangle_measures measures;
	havok_triangle_get_normalization_factors(((s_havok_capsule_triangle_body const *)triangle_body)->shape->points, &measures);
	s_havok_capsule_triangle_contact contact;
	contact.a = capsule_body;
	contact.b = triangle_body;
	if (havok_capsule_triangle_get_closest(capsule_body, triangle_body, input,
		(s_havok_triangle_measures const *)&measures, &contact))
	{
		((c_havok_capsule_triangle_collector *)collector)->add_contact(&contact);
	}
	havok_timer_try_append("Et");
}

// The overlap query uses the supplied triangle measures.
__forceinline void havok_capsule_triangle_report_overlap(void const *capsule_body, void const *triangle_body, void const *input, s_havok_triangle_measures const *measures, void *collector)
{
	s_havok_capsule_triangle_candidate contacts[k_capsule_triangle_contact_count];
	havok_capsule_triangle_find_contacts(capsule_body, triangle_body, input, measures, _outside_edge_mode_closest, contacts);
	havok_capsule_triangle_report_pair(contacts, capsule_body, triangle_body, collector);
}

// Passes the pair to the collector when the capsule and the triangle overlap, with the triangle's measures
// that the agent keeps.
// @retail 0x2f63d0
void c_havok_capsule_triangle_overlap::havok_capsule_triangle_agent_penetrations(void const *capsule_body, void const *triangle_body, void const *input, void *collector)
{
	havok_timer_try_append("TtCapsuleTriangle");
	s_havok_capsule_triangle_body const *capsule_side = (s_havok_capsule_triangle_body const *)capsule_body;
	havok_capsule_triangle_report_overlap(capsule_side, triangle_body, input,
		&((s_havok_capsule_triangle_weights_view const *)this)->measures, collector);
	havok_timer_try_append("Et");
}

// The same without an agent: the triangle's measures are worked out here.
// @retail 0x2f6db0
void __cdecl havok_capsule_triangle_penetrations(void const *capsule_body, void const *triangle_body, void const *input, void *collector)
{
	havok_timer_try_append("TtCapsuleTriangle");
	s_havok_triangle_measures measures;
	havok_triangle_get_normalization_factors(((s_havok_capsule_triangle_body const *)triangle_body)->shape->points, &measures);
	s_havok_capsule_triangle_body const *capsule_side = (s_havok_capsule_triangle_body const *)capsule_body;
	havok_capsule_triangle_report_overlap(capsule_side, triangle_body, input,
		(s_havok_triangle_measures const *)&measures, collector);
	havok_timer_try_append("Et");
}
