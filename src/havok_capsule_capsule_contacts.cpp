// @flags /O2 /GL- /GX
// Havok (third-party physics library): the agent for two capsules, which keeps the ids of up to three
// contacts between them, and the search for those contacts, which also serves a capsule and a segment.

#include "havok_bounded_pair_agent.h"
#include "havok_growable_array.h"
#include "havok_timer_marks.h"
#include <math.h>
#include <xmmintrin.h>

struct s_havok_capsule_segment_body;
struct s_havok_capsule_capsule_update_input;
struct s_havok_capsule_capsule_results;

class c_havok_capsule_capsule_agent : public c_havok_tree_agent_base
{
public:
	REFERENCED_NEW_2D88A0(0x1a)

	// the ids of the contacts, 0xffff for none
	unsigned short indices[3];

	c_havok_capsule_capsule_agent(long value_) : c_havok_tree_agent_base(value_)
	{
		indices[0] = 0xffff;
		indices[1] = 0xffff;
		indices[2] = 0xffff;
	}

	void havok_capsule_capsule_agent_update(s_havok_capsule_segment_body const *a, s_havok_capsule_segment_body const *b, s_havok_capsule_capsule_update_input const *input, s_havok_capsule_capsule_results *results);

#if GAME_BUILD
	// The PC version calls the agents through their virtual table, so it needs the seven entries that follow
	// the destructor in the original's table. They are defined at the end of this file.
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start);
	virtual void process_collision(s_havok_capsule_segment_body const *a, s_havok_capsule_segment_body const *b, s_havok_capsule_capsule_update_input const *input, s_havok_capsule_capsule_results *results);
	virtual void cleanup();
	virtual void is_symmetric(bool *result);
	virtual void update_filter(void const *a, void const *b, void const *input);
#endif
};

// Creates the agent of two capsules with its three contact ids unset. value is the contact manager of the
// pair; the two sides and the query's input are not used.
// @retail 0x2f28b0
c_havok_capsule_capsule_agent *__cdecl havok_capsule_capsule_agent_create(long first_side, long second_side, long input, long value)
{
	return new c_havok_capsule_capsule_agent(value);
}

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// three axes and a position
struct s_havok_capsule_segment_frame
{
	__m128 axes[3];
	__m128 position;
};

// a point of a body's own space placed in the world by the body's frame
inline __m128 havok_capsule_segment_place_point(s_havok_capsule_segment_frame const *m, __m128 const *point)
{
	__m128 p = *point;
	__m128 const *axes = m->axes;
	__m128 z = _mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(p, p, 0xaa)), m->position);
	__m128 y = _mm_mul_ps(axes[1], _mm_shuffle_ps(p, p, 0x55));
	__m128 x = _mm_mul_ps(axes[0], _mm_shuffle_ps(p, p, 0x00));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// where a body sits: two vectors, then its frame
struct s_havok_capsule_segment_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_capsule_segment_frame frame;
};

// a capsule: its radius and the two ends of its segment
struct s_havok_capsule_segment_shape
{
	void const *table;
	long field_4;
	long field_8;
	float radius;
	__m128 ends[2];
};

// one side of a query: a capsule, the key of the part concerned, and where it sits
struct s_havok_capsule_segment_body
{
	s_havok_capsule_segment_shape const *shape;
	long key;
	s_havok_capsule_segment_placement const *placement;
};

// A contact found: its point and its normal. The fourth term of the point is the separation, negative when
// the shapes overlap. Before the search it holds how far away a contact still counts, and it keeps that value
// when no contact is found.
struct s_havok_capsule_segment_contact
{
	__m128 point;
	__m128 normal;
	__m128 field_20;
};

// what a query asks: how far away a contact still counts
struct s_havok_capsule_capsule_update_input
{
	long field_0;
	long field_4;
	float tolerance;
};

// a contact kept: its point, with the separation in the fourth term, its normal, and its id
struct s_havok_capsule_capsule_kept_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

ELEMENTS_2D91D0_ALIGNED(s_havok_capsule_capsule_kept_contacts, s_havok_capsule_capsule_kept_contact);

struct s_havok_capsule_capsule_results
{
	s_havok_capsule_capsule_kept_contacts *contacts;
};

// the contact manager of the pair, which hands the contacts' ids out and takes them back
class c_havok_capsule_capsule_contact_owner
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(void const *a, void const *b, void const *input, s_havok_capsule_segment_contact *point) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// the sum of a vector's first three terms, in the first
inline __m128 havok_capsule_segment_sum_xyz(__m128 const &v)
{
	__m128 const *terms = &v;
	return _mm_add_ss(_mm_shuffle_ps(*terms, *terms, 0xaa), _mm_add_ss(_mm_shuffle_ps(*terms, *terms, 0x55), *terms));
}

// the sum of the products of two vectors' first three terms
inline float havok_capsule_segment_dot(__m128 const &a, __m128 const &b)
{
	float result;
	_mm_store_ss(&result, havok_capsule_segment_sum_xyz(_mm_mul_ps(a, b)));
	return result;
}

// a vector of four copies of a float
inline __m128 havok_capsule_segment_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// a vector scaled by a float
inline __m128 havok_capsule_segment_scale(float scale, __m128 const &v)
{
	return _mm_mul_ps(havok_capsule_segment_splat(scale), v);
}

// Scales a vector to unit length, with an estimate of the inverse length refined by one Newton step.
__forceinline void havok_capsule_segment_normalize(__m128 &vector)
{
	__m128 const normal = vector;
	__m128 const sum = havok_capsule_segment_sum_xyz(_mm_mul_ps(normal, normal));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	vector = _mm_mul_ps(_mm_shuffle_ps(scale, scale, 0), normal);
}

// Finds the contacts of a capsule and a segment of the given radius. The closest points of the two segments
// give the first one. When the segments are close to parallel, their starts and their ends give up to two
// more. A contact's point lies on the surface around the segment, and its normal points from the segment to
// the capsule. The bits of clamped tell which ends the closest points were held to: 1 the capsule's end, 2
// its start, 4 the segment's end, 8 its start. The capsule's ends are exchanged first when the two directions
// are opposed.
__forceinline void havok_capsule_segment_find_contacts(s_havok_capsule_segment_body const *body, __m128 const *segment, float radius, s_havok_capsule_segment_contact *points)
{
	s_havok_capsule_segment_shape const *capsule = body->shape;
	__m128 ends[2];
	{
		s_havok_capsule_segment_frame const *frame = &body->placement->frame;
		__m128 const *end = capsule->ends;
		__m128 *placed = ends;
		for (int count = 2; count != 0; count--)
		{
			*placed = havok_capsule_segment_place_point(frame, end);
			placed++;
			end++;
		}
	}
	__m128 direction = _mm_sub_ps(ends[1], ends[0]);
	__m128 const other_start = segment[0];
	__m128 other_direction = _mm_sub_ps(segment[1], other_start);
	float along = havok_capsule_segment_dot(direction, other_direction);
	float cosine = along;
	if (along < 0.0f)
	{
		cosine = -along;
		direction = _mm_xor_ps(direction, *(__m128 const *)g_havok_vector_sign_mask);
		__m128 const swapped = ends[0];
		ends[0] = ends[1];
		ends[1] = swapped;
	}
	__m128 const offset = _mm_sub_ps(other_start, ends[0]);
	float offset_along = havok_capsule_segment_dot(direction, offset);
	float offset_along_other = havok_capsule_segment_dot(other_direction, offset);
	float length_squared = havok_capsule_segment_dot(direction, direction);
	float other_length_squared = havok_capsule_segment_dot(other_direction, other_direction);

	float product = other_length_squared * length_squared;
	float const cosine_squared = cosine * cosine;
	float const determinant = (float)fabs(product - cosine_squared);
	float numerator = other_length_squared * offset_along - offset_along_other * cosine;
	float fraction;
	int clamped;
	if (numerator * determinant >= determinant * determinant)
	{
		fraction = 1.0f;
		clamped = 1;
	}
	else if (numerator <= 0.0f)
	{
		fraction = 0.0f;
		clamped = 2;
	}
	else if (determinant > ((float)fabs(product) + cosine_squared) * 9.5367431640625e-07f)
	{
		fraction = numerator / determinant;
		clamped = 0;
	}
	else
	{
		fraction = 1.0f;
		clamped = 1;
	}
	float other_fraction = cosine * fraction - offset_along_other;
	if (other_fraction >= other_length_squared)
	{
		other_fraction = 1.0f;
		clamped = 4;
	}
	else if (other_fraction <= 0.0f)
	{
		other_fraction = 0.0f;
		clamped = 8;
	}
	else
	{
		other_fraction = other_fraction / other_length_squared;
		goto found;
	}
	numerator = other_fraction * cosine + offset_along;
	if (numerator <= 0.0f)
	{
		clamped |= 2;
		fraction = 0.0f;
	}
	else if (numerator >= length_squared)
	{
		clamped |= 1;
		fraction = 1.0f;
	}
	else
	{
		fraction = numerator / length_squared;
	}
found:
	__m128 const closest = _mm_add_ps(ends[0], havok_capsule_segment_scale(fraction, direction));
	float const radii = radius + capsule->radius;
	float const reach = radii + points->point.m128_f32[3];
	__m128 const other_closest = _mm_add_ps(other_start, havok_capsule_segment_scale(other_fraction, other_direction));
	__m128 const between = _mm_sub_ps(closest, other_closest);
	float distance_squared = havok_capsule_segment_dot(between, between);
	if (distance_squared < reach * reach)
	{
		float const distance = (float)sqrt(distance_squared);
		points->normal = between;
		// The segments meet: the normal is at right angles to the capsule's segment.
		if (distance_squared < 1.192092896e-07f)
		{
			float minimum = fabsf(direction.m128_f32[0]);
			int smallest = 0;
			int second = 1;
			float const y = fabsf(direction.m128_f32[1]);
			int third = 2;
			float const z = fabsf(direction.m128_f32[2]);
			if (y < minimum)
			{
				second = 0;
				minimum = y;
				smallest = 1;
			}
			if (z < minimum)
			{
				third = smallest;
				smallest = 2;
			}
			points->normal.m128_f32[smallest] = 0.0f;
			points->normal.m128_f32[second] = direction.m128_f32[third];
			points->normal.m128_f32[third] = -direction.m128_f32[second];
		}
		havok_capsule_segment_normalize(points->normal);

		points->point = _mm_add_ps(closest, havok_capsule_segment_scale(radius - distance, points->normal));
		points->point.m128_f32[3] = distance - radii;

		// The first contact is all there is, unless the squared sine of the angle between the segments is at
		// most 0.2.
		if (determinant > product * 0.2f)
		{
			return;
		}
		float const inverse_product = 1.0f / product;
		float const inverse_length_squared = other_length_squared * inverse_product;
		float const other_inverse_length_squared = inverse_product * length_squared;
		s_havok_capsule_segment_contact *point = points + 1;
		int end = 0;
		int ends_clamped = 0xa;
		__m128 end_point = ends[0];
		__m128 other_end_point = segment[0];
		float other_projection = -offset_along_other;
		float projection = offset_along;
		// The first turn takes the two starts, the second the two ends. A turn is left out when a closest
		// point was held to one of its ends, since the first contact is that one.
		for (; ;)
		{
			if ((clamped & ends_clamped) == 0)
			{
				if (other_projection > 0.0f)
				{
					if (other_projection > other_length_squared)
					{
						goto next;
					}
					if (projection > 0.0f)
					{
						if (projection > length_squared)
						{
							goto next;
						}
						if (other_projection * other_projection * other_inverse_length_squared > projection * projection * inverse_length_squared)
						{
							end_point = _mm_add_ps(end_point, havok_capsule_segment_scale(inverse_length_squared * projection, direction));
						}
						else
						{
							other_end_point = _mm_add_ps(other_end_point, havok_capsule_segment_scale(other_projection * other_inverse_length_squared, other_direction));
						}
					}
					else
					{
						other_end_point = _mm_add_ps(other_end_point, havok_capsule_segment_scale(other_projection * other_inverse_length_squared, other_direction));
					}
				}
				else if (projection > 0.0f)
				{
					if (projection > length_squared)
					{
						goto next;
					}
					end_point = _mm_add_ps(end_point, havok_capsule_segment_scale(inverse_length_squared * projection, direction));
				}
				{
					float const end_radii = radius + capsule->radius;
					__m128 const end_between = _mm_sub_ps(end_point, other_end_point);
					float const end_reach = end_radii + point->point.m128_f32[3];
					float end_distance_squared = havok_capsule_segment_dot(end_between, end_between);
					if (end_distance_squared < end_reach * end_reach)
					{
						float const end_distance = (float)sqrt(end_distance_squared);
						point->normal = end_between;
						if (end_distance_squared > 1.192092896e-07f)
						{
							havok_capsule_segment_normalize(point->normal);
						}
						else
						{
							point->normal = points->normal;
						}
						point->point = _mm_add_ps(end_point, havok_capsule_segment_scale(radius - end_distance, point->normal));
						point->point.m128_f32[3] = end_distance - end_radii;
					}
				}
			}
		next:
			if (end == 1)
			{
				break;
			}
			end_point = ends[1];
			other_end_point = segment[1];
			other_projection = other_length_squared - other_projection - cosine;
			direction = _mm_xor_ps(direction, *(__m128 const *)g_havok_vector_sign_mask);
			other_direction = _mm_xor_ps(other_direction, *(__m128 const *)g_havok_vector_sign_mask);
			projection = length_squared - projection - cosine;
			point++;
			end++;
			ends_clamped = 5;
		}
	}
}

// Finds up to three contacts between a capsule and a segment of the given radius, whose ends are in the
// world. The caller sets the fourth term of each of the three points to how far away a contact still counts.
// @retail 0x2f28f0
void __cdecl havok_capsule_segment_get_contacts(s_havok_capsule_segment_body const *body, __m128 const *segment, float radius, s_havok_capsule_segment_contact *points)
{
	havok_capsule_segment_find_contacts(body, segment, radius, points);
}

typedef void *(__fastcall *constructor_proc)(void *);
void __stdcall vector_constructor_iterator(void *array, unsigned size, int count, constructor_proc constructor);
void *__fastcall havok_noop_constructor(void *object);

// Finds the contacts of the two capsules and adds those within the tolerance to the results. Each of the
// three keeps the id that the contact manager gave it as long as it is found, and gives the id back after
// that. A contact for which the manager has no id is left out.
// @retail 0x2f3030
void c_havok_capsule_capsule_agent::havok_capsule_capsule_agent_update(s_havok_capsule_segment_body const *a, s_havok_capsule_segment_body const *b, s_havok_capsule_capsule_update_input const *input, s_havok_capsule_capsule_results *results)
{
	havok_timer_try_append("TtCapsCaps");
	s_havok_capsule_segment_shape const *capsule = b->shape;
	s_havok_capsule_segment_contact points[3];
	float const tolerance = input->tolerance;
	points[0].point.m128_f32[3] = tolerance;
	points[1].point.m128_f32[3] = tolerance;
	points[2].point.m128_f32[3] = tolerance;
	{
		__m128 segment[2];
		vector_constructor_iterator(segment, sizeof(__m128), 2, havok_noop_constructor);
		{
			s_havok_capsule_segment_frame const *frame = &b->placement->frame;
			__m128 const *end = capsule->ends;
			__m128 *placed = segment;
			for (int count = 2; count != 0; count--)
			{
				*placed = havok_capsule_segment_place_point(frame, end);
				placed++;
				end++;
			}
		}
		havok_capsule_segment_find_contacts(a, segment, capsule->radius, points);
	}
	s_havok_capsule_segment_contact *point = points;
	unsigned short *id = indices;
	for (int count = 3; count != 0; count--)
	{
		if (point->point.m128_f32[3] < input->tolerance)
		{
			if (*id == 0xffff)
			{
				*id = ((c_havok_capsule_capsule_contact_owner *)value)->add_contact(a, b, input, point);
				if (*id == 0xffff)
				{
					goto next;
				}
			}
			{
				s_havok_capsule_capsule_kept_contact &kept = results->contacts->next_slot();
				kept.point = point->point;
				kept.normal = point->normal;
				kept.id = *id;
			}
		}
		else if (*id != 0xffff)
		{
			((c_havok_capsule_capsule_contact_owner *)value)->release_id(*id);
			*id = 0xffff;
		}
	next:
		id++;
		point++;
	}
	havok_timer_try_append("Et");
}

#if GAME_BUILD
// The entries of the virtual table that the class above declares for the PC version. Each passes the call on
// to the function that the original's table has in that place. is_symmetric gives its answer itself.
#include "pair_agent_base.h"

class c_havok_capsule_capsule_overlap_view
{
public:
	void havok_capsule_capsule_agent_penetrations(void const *a, void const *b, void const *input, void *collector);
};

class c_havok_capsule_capsule_closest_view
{
public:
	void havok_capsule_capsule_agent_closest(void const *a, void const *b, void const *input, void *collector);
};

class c_havok_three_contact_view
{
public:
	void havok_three_contact_agent_cleanup();
};

void c_havok_capsule_capsule_agent::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	((c_havok_capsule_capsule_overlap_view *)this)->havok_capsule_capsule_agent_penetrations(a, b, input, collector);
}

void c_havok_capsule_capsule_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	((c_havok_capsule_capsule_closest_view *)this)->havok_capsule_capsule_agent_closest(a, b, input, collector);
}

void c_havok_capsule_capsule_agent::linear_cast(void const *a, void const *b, void const *input, void *collector, void *start)
{
	((c_havok_pair_cast_agent *)this)->havok_pair_agent_linear_cast(a, b, input, collector, start);
}

void c_havok_capsule_capsule_agent::process_collision(s_havok_capsule_segment_body const *a, s_havok_capsule_segment_body const *b, s_havok_capsule_capsule_update_input const *input, s_havok_capsule_capsule_results *results)
{
	havok_capsule_capsule_agent_update(a, b, input, results);
}

void c_havok_capsule_capsule_agent::cleanup()
{
	((c_havok_three_contact_view *)this)->havok_three_contact_agent_cleanup();
}

void c_havok_capsule_capsule_agent::is_symmetric(bool *result)
{
	*result = false;
}

void c_havok_capsule_capsule_agent::update_filter(void const *a, void const *b, void const *input)
{
	((c_havok_pair_cast_agent *)this)->callback_ignore_three_arguments(a, b, input);
}
#endif
