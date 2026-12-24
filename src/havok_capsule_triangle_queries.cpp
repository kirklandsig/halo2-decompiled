// @flags /O2 /GL-
// Havok (third-party physics library): a capsule against a triangle: up to
// two contacts, from the capsule's ends projected onto the triangle, from the
// closest points of its segment and the triangle's edges, or where the
// segment passes through the triangle. The agent that keeps contacts (with
// ids the owner hands out while a contact lies within the tolerance, and
// takes back when it no longer does) gets up to three: when the segment lies
// outside an edge at both ends, the edges are taken as segments of a capsule.
// The queries are marked in the timing stream.
// The cached and uncached queries share the same endpoint and edge tests.
#include "havok_agent_queries.h"
#include "havok_timer_marks.h"
#include "havok_growable_array.h"
#include "havok_capsule_triangle.h"
#include <math.h>
#include <xmmintrin.h>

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

// a point taken out of a frame
inline __m128 havok_capsule_triangle_place_point(s_havok_capsule_triangle_frame const *m, __m128 const *point)
{
	__m128 p = *point;
	__m128 z = _mm_add_ps(_mm_mul_ps(m->axes[2], _mm_shuffle_ps(p, p, 0xaa)), m->position);
	__m128 y = _mm_mul_ps(m->axes[1], _mm_shuffle_ps(p, p, 0x55));
	__m128 x = _mm_mul_ps(m->axes[0], _mm_shuffle_ps(p, p, 0x00));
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
	__m128 points[3];
};

// one side of a query: a shape, the key of the part concerned, where it sits,
// and the side it is a part of
struct s_havok_capsule_triangle_body
{
	s_havok_capsule_triangle_shape const *shape;
	long key;
	s_havok_capsule_triangle_placement const *placement;
	s_havok_capsule_triangle_body const *parent;
};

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
	virtual void add_pair(void const *a, void const *b) {}
};

// a contact: its point, with the separation in the fourth term, its normal,
// and the two sides
struct s_havok_capsule_triangle_contact
{
	__m128 point;
	__m128 normal;
	void const *a;
	void const *b;
};

// the closest point on the first segment, the offset from the closest point
// on the second, and the square of that offset's length (havok_segments_find_closest_points)
struct s_havok_segment_closest_points
{
	__m128 first_point;
	__m128 offset;
	float distance_squared;
};

int __cdecl havok_segments_find_closest_points(__m128 const *first_start, __m128 const *first_direction, __m128 const *second_start, __m128 const *second_direction, s_havok_segment_closest_points *result);

// the weight of each edge, of the normal, and of the last row (havok_triangle_build_plane_matrix)
struct s_havok_triangle_plane_weights
{
	float edges[3];
	float normal;
	float last;
};

struct s_havok_triangle_plane_row
{
	__m128 value;
};

// the triangle's edge planes and its plane, as a frame
struct s_havok_triangle_planes
{
	s_havok_triangle_plane_row rows[4];
};

void __cdecl havok_triangle_build_plane_matrix(__m128 const *corners, s_havok_triangle_plane_weights const *weights, s_havok_triangle_planes *out, __m128 *normal);

// the object kept for the pair: the triangle's weights from its 20th byte
struct s_havok_capsule_triangle_weights_view
{
	char unknown0[0x14];
	s_havok_triangle_plane_weights weights;
};

// the cross product of two vectors' first three terms
inline __m128 havok_capsule_triangle_cross(__m128 const &a, __m128 const &b)
{
	__m128 b_yzx = _mm_shuffle_ps(b, b, 0xc9);
	__m128 a_zxy = _mm_shuffle_ps(a, a, 0xd2);
	__m128 second = _mm_mul_ps(a_zxy, b_yzx);
	__m128 b_zxy = _mm_shuffle_ps(b, b, 0xd2);
	__m128 a_yzx = _mm_shuffle_ps(a, a, 0xc9);
	return _mm_sub_ps(_mm_mul_ps(a_yzx, b_zxy), second);
}

// the sum of a vector's first three terms, in the first
inline __m128 havok_capsule_triangle_sum_xyz(__m128 const &v)
{
	return _mm_add_ss(_mm_shuffle_ps(v, v, 0xaa), _mm_add_ss(_mm_shuffle_ps(v, v, 0x55), v));
}

// a vector of four copies of a float
inline __m128 havok_capsule_triangle_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// a vector scaled to unit length
inline __m128 havok_capsule_triangle_normalized(__m128 const &v)
{
	__m128 const sum = havok_capsule_triangle_sum_xyz(_mm_mul_ps(v, v));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	return _mm_mul_ps(_mm_shuffle_ps(scale, scale, 0), v);
}

// a vector of three terms and a zero
inline void havok_capsule_triangle_set_vector(__m128 &v, float x, float y, float z)
{
	float *terms = (float *)&v;
	terms[3] = 0.0f;
	terms[0] = x;
	terms[1] = y;
	terms[2] = z;
}

// the library's true or false value: one byte
struct s_havok_capsule_triangle_flag
{
	bool value;

	s_havok_capsule_triangle_flag(bool value_)
	{
		value = value_;
	}
};

// a vector, copied a lane group at a time, with its lanes as floats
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

// a contact found by a query: its point, with the separation in the fourth
// term, its normal, and an id
struct s_havok_capsule_triangle_candidate
{
	s_havok_capsule_triangle_vector point;
	s_havok_capsule_triangle_vector normal;
	unsigned short id;
};

struct s_havok_capsule_segment_contact;
struct s_havok_capsule_segment_body;

void __cdecl havok_capsule_segment_get_contacts(s_havok_capsule_segment_body const *body, __m128 const *segment, float radius, s_havok_capsule_segment_contact *points);

typedef void *(__fastcall *constructor_proc)(void *);
void __stdcall vector_constructor_iterator(void *array, unsigned size, int count, constructor_proc constructor);
void *__fastcall havok_noop_constructor(void *arg_0);

// the up to two contacts of a capsule and a triangle, each with the
// separation in its point's fourth term, or that term left at the largest
// float when there is none; with edges_as_segments, a segment outside an edge
// at both ends gets the contacts of those edges taken as a capsule's segments
// instead
__forceinline void havok_capsule_triangle_find_contacts(void const *a, void const *b, void const *input, s_havok_triangle_plane_weights const *weights, int edges_as_segments, s_havok_capsule_triangle_candidate *contacts)
{
	s_havok_capsule_triangle_shape const *capsule = ((s_havok_capsule_triangle_body const *)a)->shape;
	s_havok_capsule_triangle_shape const *triangle = ((s_havok_capsule_triangle_body const *)b)->shape;
	__m128 ends[2];
	__m128 corners[3];
	__m128 direction;
	{
		s_havok_capsule_triangle_frame const *frame = &((s_havok_capsule_triangle_body const *)a)->placement->frame;
		__m128 const *end = capsule->points;
		__m128 *placed = ends;
		for (int count = 2; count != 0; count--)
		{
			*placed = havok_capsule_triangle_place_point(frame, end);
			placed++;
			end++;
		}
	}
	{
		__m128 const *corner = triangle->points;
		s_havok_capsule_triangle_frame const *frame = &((s_havok_capsule_triangle_body const *)b)->placement->frame;
		__m128 *placed = corners;
		for (int count = 3; count != 0; count--)
		{
			*placed = havok_capsule_triangle_place_point(frame, corner);
			placed++;
			corner++;
		}
	}
	s_havok_triangle_planes planes;
	__m128 normal;
	havok_triangle_build_plane_matrix(corners, weights, &planes, &normal);

	// each end's distances outside the three edges, and above the triangle
	__m128 heights[2];
	heights[0] = _mm_sub_ps(ends[0], corners[0]);
	heights[1] = _mm_sub_ps(ends[1], corners[0]);
	{
		s_havok_capsule_triangle_frame const *frame = (s_havok_capsule_triangle_frame const *)&planes;
		__m128 *height = heights;
		for (int count = 2; count != 0; count--)
		{
			*height = havok_capsule_triangle_place_point(frame, height);
			height++;
		}
	}
	float const radius = capsule->radius + triangle->radius;
	float const reach = radius + ((s_havok_capsule_triangle_input const *)input)->tolerance;
	contacts[0].point(3) = 3.402823466e+38f;
	contacts[1].point(3) = 3.402823466e+38f;
	contacts[2].point(3) = 3.402823466e+38f;
	__m128 const reach4 = havok_capsule_triangle_splat(reach);
	if (_mm_movemask_ps(_mm_cmplt_ps(reach4, heights[1])) & _mm_movemask_ps(_mm_cmplt_ps(reach4, heights[0])))
	{
		return;
	}
	if (heights[0].m128_f32[3] < -reach && heights[1].m128_f32[3] < -reach)
	{
		return;
	}
	int signs[2];
	signs[0] = _mm_movemask_ps(heights[0]);
	signs[1] = _mm_movemask_ps(heights[1]);
	if ((signs[0] ^ signs[1]) & 8)
	{
		// the segment passes through the triangle's plane: where, in the edges' terms
		float const along = heights[0].m128_f32[3] / (heights[0].m128_f32[3] - heights[1].m128_f32[3]);
		__m128 const along4 = havok_capsule_triangle_splat(along);
		__m128 const crossing = _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, along4), heights[0]), _mm_mul_ps(along4, heights[1]));
		if ((_mm_movemask_ps(crossing) & 7) == 7)
		{
			// inside the triangle: the deeper end, or the closest point of an
			// edge to the segment
			s_havok_capsule_triangle_candidate *contact = &contacts[1];
			contact->point(3) = -3.402823466e+38f;
			for (int end = 0; end < 2; end++)
			{
				int const sign = signs[end];
				if ((sign & 7) == 7)
				{
					float const separation = -(float)fabs(heights[end].m128_f32[3]) - radius;
					if (separation > contact->point(3))
					{
						if (sign & 8)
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
			__m128 change = _mm_sub_ps(heights[1], heights[0]);
			float const rise_squared = change.m128_f32[3] * change.m128_f32[3];
			float const height = heights[0].m128_f32[3];
			for (int edge = 0; edge < 3; edge++)
			{
				float scale = change.m128_f32[3];
				float slope = change.m128_f32[edge];
				float const inverse = 1.0f / (slope * slope + rise_squared);
				// Keep the height load before the slope multiplication.
				float const volatile &height_for_offset = heights[0].m128_f32[3];
				float const offset = height_for_offset * slope - change.m128_f32[3] * heights[0].m128_f32[edge];
				float const distance_squared = offset * offset * inverse;
				if (distance_squared < (contact->point(3) + radius) * (contact->point(3) + radius))
				{
					float const at = -((slope * heights[0].m128_f32[edge]) + change.m128_f32[3] * height) * inverse;
					if (at > -0.0001f && at < 1.0001f)
					{
						__m128 plane;
						havok_capsule_triangle_set_vector(plane, planes.rows[0].value.m128_f32[edge], planes.rows[1].value.m128_f32[edge], planes.rows[2].value.m128_f32[edge]);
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
						contact->point = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, at4), ends[0]), _mm_mul_ps(at4, ends[1])), _mm_mul_ps(havok_capsule_triangle_splat(triangle->radius - depth), contact->normal.value));
						contact->point(3) = depth - radius;
					}
				}
			}
			return;
		}
	}

	// each end that lies over the triangle gives a contact, and each that does
	// not, the closest of the edges; when the segment passes outside one edge
	// on both ends, only the closest of the edges
	{
		direction = _mm_sub_ps(ends[1], ends[0]);
		int end = 0;
		s_havok_capsule_triangle_candidate *contact = contacts;
		s_havok_capsule_triangle_flag outside = false;
		if (((signs[0] | signs[1]) & 7) != 7)
		{
			if (edges_as_segments)
			{
				// outside an edge at both ends: each such edge taken as a
				// capsule's segment
				float const tolerance = ((s_havok_capsule_triangle_input const *)input)->tolerance;
				contacts[0].point(3) = tolerance;
				contacts[1].point(3) = tolerance;
				contacts[2].point(3) = tolerance;
				__m128 segment[2];
				vector_constructor_iterator(segment, sizeof(__m128), 2, havok_noop_constructor);
				int mask = signs[0] | signs[1];
				int bit = 1;
				for (int edge = 0; edge < 3; bit <<= 1, edge++)
				{
					if (mask & bit)
					{
						continue;
					}
					segment[0] = corners[g_havok_triangle_neighbor_table[edge + 2]];
					segment[1] = corners[g_havok_triangle_neighbor_table[edge]];
					havok_capsule_segment_get_contacts((s_havok_capsule_segment_body const *)a, segment, triangle->radius, (s_havok_capsule_segment_contact *)contacts);
				}
				return;
			}
			// outside mode goes straight to the edges of end 0
			outside = true;
			goto edges;
		}
		for (; end < 2;)
		{
			if ((signs[end] & 7) == 7)
			{
				if (signs[end] & 8)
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
				for (int edge = 0; edge < 3; bit <<= 1, edge++)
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
					if (clamped & (1 << end))
					{
						if (!outside.value)
						{
							continue;
						}
						end = 1;
					}
					__m128 across;
					if (clamped == 0)
					{
						across = havok_capsule_triangle_cross(direction, side);
					}
					else if (!(closest.distance_squared <= 1.4210854715202004e-14f))
					{
						across = closest.offset;
					}
					else
					{
						havok_capsule_triangle_set_vector(closest.offset, planes.rows[0].value.m128_f32[edge], planes.rows[1].value.m128_f32[edge], planes.rows[2].value.m128_f32[edge]);
						across = havok_capsule_triangle_cross(direction, side);
						float length_squared;
						_mm_store_ss(&length_squared, havok_capsule_triangle_sum_xyz(_mm_mul_ps(across, across)));
						if (length_squared <= 1.4210854715202004e-14f)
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
					contact->point = _mm_add_ps(closest.first_point, _mm_mul_ps(havok_capsule_triangle_splat(triangle->radius - distance), across));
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

// a contact kept: its point, with the separation in the fourth term, its
// normal, and its id
struct s_havok_capsule_triangle_kept_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

ELEMENTS_2D91D0_ALIGNED(s_havok_capsule_triangle_kept_contacts, s_havok_capsule_triangle_kept_contact);

struct s_havok_capsule_triangle_results
{
	s_havok_capsule_triangle_kept_contacts *contacts;
};

// hands out the ids of contacts, and takes them back
class c_havok_capsule_triangle_contact_owner
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(void const *a, void const *b, void const *input, s_havok_capsule_segment_contact *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// the object kept for the pair: the owner, the three contacts' ids, and the
// triangle's weights
struct s_havok_capsule_triangle_agent_layout
{
	char unknown0[8];
	c_havok_capsule_triangle_contact_owner *owner;
	unsigned short ids[3];
	s_havok_triangle_plane_weights weights;
};

// Contacts within the tolerance are added with their persistent owner IDs.
// One instruction pair still differs: the inside case loads the slope
// first in `height * slope`, retail the height; and the edges-as-segments
// loop tests `bit` against the mask with the operands the other way round.
// The contacts of the capsule and the triangle that lie within the tolerance
// added to the results, each with its id from the owner
// @retail 0x2f4440
void c_havok_capsule_triangle_update::havok_capsule_triangle_agent_update(void const *a, void const *b, void const *input, void *collector)
{
	havok_timer_try_append("TtCapsuleTri");
	s_havok_capsule_triangle_agent_layout *agent = (s_havok_capsule_triangle_agent_layout *)this;
	s_havok_capsule_triangle_candidate points[3];
	havok_capsule_triangle_find_contacts(a, b, input, &agent->weights, 1, points);
	for (int i = 0; i < 3; i++)
	{
		if (points[i].point(3) < ((s_havok_capsule_triangle_input const *)input)->tolerance)
		{
			if (agent->ids[i] == 0xffff)
			{
				agent->ids[i] = agent->owner->add_contact(a, b, input, (s_havok_capsule_segment_contact *)&points[i]);
				if (agent->ids[i] == 0xffff)
				{
					continue;
				}
			}
			s_havok_capsule_triangle_kept_contact &kept = ((s_havok_capsule_triangle_results *)collector)->contacts->next_slot();
			kept.point = points[i].point.value;
			kept.normal = points[i].normal.value;
			kept.id = agent->ids[i];
		}
		else if (agent->ids[i] != 0xffff)
		{
			agent->owner->release_id(agent->ids[i]);
			agent->ids[i] = 0xffff;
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

// the closer of a capsule's and a triangle's two contacts, when it is within
// the tolerance
__forceinline bool havok_capsule_triangle_get_closest(void const *a, void const *b, void const *input, s_havok_triangle_plane_weights const *weights, s_havok_capsule_triangle_contact *out)
{
	s_havok_capsule_triangle_candidate contacts[3];
	havok_capsule_triangle_find_contacts(a, b, input, weights, 0, contacts);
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

inline bool havok_capsule_triangle_is_below_zero(float value)
{
	double const wide = value;
	return (float)wide < 0.0f;
}

// the pair passed to the collector when either contact overlaps
__forceinline void havok_capsule_triangle_report_pair(s_havok_capsule_triangle_candidate const *contacts, void const *a, void const *b, void *collector)
{
	// Either contact can admit the pair.
	if (havok_capsule_triangle_is_below_zero(contacts[0].point(3)) || contacts[1].point(3) < 0.0f)
	{
		((c_havok_capsule_triangle_overlap_collector *)collector)->add_pair(a, b);
	}
}

// The closer contact, using the triangle weights cached in the agent.
// One instruction pair still differs: the inside case loads the slope
// first in `height * slope`, retail the height (the operand order is the
// compiler's own; no spelling tried moves it).
// The closer contact of the capsule and the triangle passed to the collector,
// with the triangle's weights kept in the object
// @retail 0x2f4f00
void c_havok_capsule_triangle_distance::havok_capsule_triangle_agent_closest(void const *a, void const *b, void const *input, void *collector)
{
	havok_timer_try_append("TtCapsuleTriangle");
	s_havok_capsule_triangle_contact out;
	out.a = a;
	out.b = b;
	if (havok_capsule_triangle_get_closest(a, b, input, &((s_havok_capsule_triangle_weights_view const *)this)->weights, &out))
	{
		((c_havok_capsule_triangle_collector *)collector)->add_contact(&out);
	}
	havok_timer_try_append("Et");
}

// The closer contact, computing the triangle weights for this query.
// One instruction pair still differs: the inside case loads the slope
// first in `height * slope`, retail the height (the operand order is the
// compiler's own; no spelling tried moves it).
// The closer contact of the capsule and the triangle passed to the collector,
// with the triangle's weights worked out here
// @retail 0x2f5960
void __cdecl havok_capsule_triangle_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	havok_timer_try_append("TtCapsuleTriangle");
	s_havok_triangle_measures measures;
	havok_triangle_get_normalization_factors(((s_havok_capsule_triangle_body const *)b)->shape->points, &measures);
	s_havok_capsule_triangle_contact out;
	out.a = a;
	out.b = b;
	if (havok_capsule_triangle_get_closest(a, b, input, (s_havok_triangle_plane_weights const *)&measures, &out))
	{
		((c_havok_capsule_triangle_collector *)collector)->add_contact(&out);
	}
	havok_timer_try_append("Et");
}

// the overlap query both entry points share: the contacts found with the
// given triangle weights, and the pair reported when either overlaps
__forceinline void havok_capsule_triangle_report_overlap(void const *a, void const *b, void const *input, s_havok_triangle_plane_weights const *weights, void *collector)
{
	s_havok_capsule_triangle_candidate contacts[3];
	havok_capsule_triangle_find_contacts(a, b, input, weights, 0, contacts);
	havok_capsule_triangle_report_pair(contacts, a, b, collector);
}

// The pair passed to the collector when the capsule and the triangle overlap,
// with the triangle's weights kept in the object
// @retail 0x2f63d0
void c_havok_capsule_triangle_overlap::havok_capsule_triangle_agent_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	havok_timer_try_append("TtCapsuleTriangle");
	s_havok_capsule_triangle_body const *capsule_side = (s_havok_capsule_triangle_body const *)a;
	havok_capsule_triangle_report_overlap(capsule_side, b, input, &((s_havok_capsule_triangle_weights_view const *)this)->weights, collector);
	havok_timer_try_append("Et");
}

// The pair passed to the collector when the capsule and the triangle overlap,
// with the triangle's weights worked out here
// @retail 0x2f6db0
void __cdecl havok_capsule_triangle_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	havok_timer_try_append("TtCapsuleTriangle");
	s_havok_triangle_measures measures;
	havok_triangle_get_normalization_factors(((s_havok_capsule_triangle_body const *)b)->shape->points, &measures);
	s_havok_capsule_triangle_body const *capsule_side = (s_havok_capsule_triangle_body const *)a;
	havok_capsule_triangle_report_overlap(capsule_side, b, input, (s_havok_triangle_plane_weights const *)&measures, collector);
	havok_timer_try_append("Et");
}
