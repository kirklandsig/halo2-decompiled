// @flags /O2 /GL- /GX
// Havok (third-party physics library): a three-axis sweep of boxes
// (havok_axis_sweep.h): the boxes a box reaches as it moves along a segment,
// walked endpoint by endpoint through the three sorted axes.
#include "havok_sweep_quantization.h"
#include "havok_referenced_objects.h"
#include <math.h>

// an array of bytes whose storage comes from the allocator's stack area
// (src/havok_axis_sweep.cpp)
struct s_havok_byte_array
{
	char *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_byte_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_byte_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(char), 0x12);
		}
	}
};

struct s_havok_stack_byte_array : s_havok_byte_array
{
	char *stack_block;
	long stack_capacity;

	s_havok_stack_byte_array(long capacity);
	~s_havok_stack_byte_array();
};

// the largest quantized corner a moving box may have
static __declspec(align(16)) const float g_havok_sweep_cast_ceiling[4] = {65531.0f, 65531.0f, 65531.0f, 65531.0f};

// the moving box: its centre at the start and at the end, its half extent,
// and the axes to start from (the sweep's own when null)
struct s_havok_sweep_box_cast
{
	__m128 from;
	__m128 to;
	__m128 extent;
	s_havok_sweep_axis const *axes;
};

// takes each box the moving box reaches, and gives back how far along the
// segment the walk still has to go
class c_havok_sweep_cast_collector
{
public:
	virtual void slot_0() {}
	virtual float add_box(long owner, long arg_1) { return 0.0f; }
};

union s_havok_vector_terms
{
	__m128 vector;
	float terms[4];
	unsigned long bits[4];
};

// a box whose byte counts all three axes is passed on, unless it is a grid
// cell's; the smaller distance left is kept
__forceinline void havok_sweep_report_initial_overlap(char const &flags, long const &owner, c_havok_sweep_cast_collector *collector, float *left)
{
	if (flags == 7 && (owner & 1) == 0)
	{
		float const distance = collector->add_box(owner, 0);
		if (!(*left < distance))
		{
			*left = distance;
		}
	}
}

// the axis whose next time is the smallest
__forceinline int havok_sweep_cast_earliest_axis(float const *times)
{
	if (times[0] < times[1])
	{
		return times[0] < times[2] ? 0 : 2;
	}
	return times[1] < times[2] ? 1 : 2;
}

// an array of longs whose storage comes from the allocator's stack area
// (src/havok_axis_sweep.cpp)
struct s_havok_long_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_long_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_long_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(long), 0x12);
		}
	}
};

struct s_havok_stack_long_array : s_havok_long_array
{
	long *stack_block;
	long stack_capacity;

	s_havok_stack_long_array(long capacity);
	~s_havok_stack_long_array();
};

// segments that all start at one point: their count, where their ends are
// and how far apart, and the axes to start from (the sweep's own when null)
struct s_havok_sweep_ray_bundle
{
	__m128 start;
	long count;
	char const *ends;
	long end_stride;
	s_havok_sweep_axis const *axes;
};

// a box that holds the start point on all three axes is passed to every
// segment's collector, unless it is a grid cell's; each segment keeps the
// smaller distance left
__forceinline void havok_sweep_report_origin_box(char const &flags, long const &owner, s_havok_sweep_ray_bundle const *rays,
	c_havok_sweep_cast_collector *collector, long collector_stride, s_havok_stack_long_array const &left)
{
	if (flags == 0x77 && (owner & 1) == 0)
	{
		c_havok_sweep_cast_collector *each = collector;
		for (int r = 0; r < rays->count; r++)
		{
			float &slot = ((float *)left.data)[r];
			float const distance = each->add_box(owner, r);
			float const kept = slot;
			((float *)left.data)[r] = kept < distance ? kept : distance;
			each = (c_havok_sweep_cast_collector *)((char *)each + collector_stride);
		}
	}
}
// the number of boxes
__forceinline long havok_sweep_cast_box_count(s_havok_sweep_box_array const &list)
{
	return list.size;
}
// each box a segment's end reaches from the start point, by the axes' high
// nibbles (the low nibbles say which boxes hold the start point, and the
// high ones start the same for each segment), is passed to that segment's
// collector, until its distance left is passed; the boxes that hold the
// start point go to every collector
// @retail 0x2e3d40
void c_havok_axis_sweep::havok_sweep_cast_rays(s_havok_sweep_ray_bundle const *rays, c_havok_sweep_cast_collector *collectors, long collector_stride)
{
	__declspec(align(16)) unsigned long start_words[4];
	{
		s_havok_quantized_corner words;
		havok_sweep_quantize_corner(rays->start, lower_offset, scale, *(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_cast_ceiling, words);
		start_words[0] = words.words[0];
		start_words[1] = words.words[1];
		start_words[2] = words.words[2];
		start_words[3] = words.words[3];
	}
	// one byte per box: the low nibble a bit for each axis whose interval
	// holds the start point, the high nibble the same for the walk
	int const count = elements.size;
	s_havok_stack_byte_array flags(count + 16);
	havok_sweep_clear_flag_blocks(flags.data, count);
	s_havok_sweep_endpoint *start_position[3];
	{
		s_havok_sweep_axis const *const from = rays->axes ? rays->axes : axes;
		char *const bits = flags.data;
		int bit = 0x11;
		s_havok_sweep_axis const *axis = from;
		for (int i = 0; i < 3; bit <<= 1, axis++, i++)
		{
			long const size = axis->size;
			s_havok_sweep_endpoint *data = axis->data;
			s_havok_sweep_endpoint const *const middle = data + (size >> 1);
			unsigned long const point = start_words[i];
			s_havok_sweep_endpoint *p;
			if (point < middle->value)
			{
				s_havok_sweep_endpoint *const end = data + size - 4;
				for (p = data + 1; p < end && p[3].value <= point; p += 4)
				{
					bits[p[0].id] ^= bit;
					bits[p[1].id] ^= bit;
					bits[p[2].id] ^= bit;
					bits[p[3].id] ^= bit;
				}
				for (; p->value <= point; p++)
				{
					bits[p->id] ^= bit;
				}
			}
			else
			{
				s_havok_sweep_endpoint *const begin = data + 4;
				for (p = data + size - 2; p >= begin && p[-3].value > point; p -= 4)
				{
					bits[p[0].id] ^= bit;
					bits[p[-1].id] ^= bit;
					bits[p[-2].id] ^= bit;
					bits[p[-3].id] ^= bit;
				}
				for (; p->value > point; p--)
				{
					bits[p->id] ^= bit;
				}
				p++;
			}
			start_position[i] = p;
		}
	}

	// each segment's distance left
	s_havok_stack_long_array left(rays->count);
	left.size = rays->count;
	for (int i = 0; i < rays->count; i++)
	{
		((float *)left.data)[i] = 1.0f;
	}

	// the boxes that hold the start point
	{
		s_havok_sweep_box const *element = elements.data;
		unsigned long const *word = (unsigned long const *)flags.data;
		unsigned long const *const words_end = word + (havok_sweep_cast_box_count(elements) >> 2) + 1;
		while (word < words_end)
		{
			if (((word[0] + 0x01010101) & 0x08080808) == 0)
			{
				if (((word[1] + 0x01010101) & 0x08080808) == 0)
				{
					if (((word[2] + 0x01010101) & 0x08080808) == 0)
					{
						element += 12;
						word += 3;
						continue;
					}
					element += 8;
					word += 2;
					continue;
				}
				element += 4;
				word++;
				continue;
			}
			char const *bytes = (char const *)word;
			havok_sweep_report_origin_box(bytes[0], element[0].owner, rays, collectors, collector_stride, left);
			havok_sweep_report_origin_box(bytes[1], element[1].owner, rays, collectors, collector_stride, left);
			havok_sweep_report_origin_box(bytes[2], element[2].owner, rays, collectors, collector_stride, left);
			havok_sweep_report_origin_box(bytes[3], element[3].owner, rays, collectors, collector_stride, left);
			element += 4;
			word++;
		}
	}
	// the first box's byte stands for the axes' sentinels
	flags.data[0] = (char)0x88;

	c_havok_sweep_cast_collector *collector = collectors;
	for (int r = 0; r < rays->count; collector = (c_havok_sweep_cast_collector *)((char *)collector + collector_stride), r++)
	{
		float distance_left = ((float *)left.data)[r];
		s_havok_sweep_endpoint *position[3];
		position[0] = start_position[0];
		position[1] = start_position[1];
		position[2] = start_position[2];
		s_havok_vector_terms inverse;
		s_havok_vector_terms offset;
		long step[3];
		{
			s_havok_vector_terms end;
			__m128 const *const ray_end = (__m128 const *)(rays->ends + rays->end_stride * r);
			end.vector = *ray_end;
			s_havok_vector_terms direction;
			direction.vector = _mm_sub_ps(*ray_end, rays->start);
			for (int i = 0; i < 3; i++)
			{
				float const scaled = direction.terms[i] * scale.m128_f32[i];
				float const magnitude = (float)fabs(scaled);
				float const start = (lower_offset.m128_f32[i] + rays->start.m128_f32[i]) * scale.m128_f32[i];
				float const finish = (end.terms[i] + lower_offset.m128_f32[i]) * scale.m128_f32[i];
				if (magnitude < start * 1.192092896e-07f || magnitude < 1.192092896e-07f * finish)
				{
					inverse.terms[i] = 0.0f;
					offset.terms[i] = -2.0f;
					continue;
				}
				float const reciprocal = 1.0f / scaled;
				step[i] = sizeof(s_havok_sweep_endpoint);
				if (scaled < 0.0f)
				{
					step[i] = -(long)sizeof(s_havok_sweep_endpoint);
					position[i] = (s_havok_sweep_endpoint *)((char *)position[i] + step[i]);
				}
				inverse.terms[i] = reciprocal;
				offset.terms[i] = (start - quantization_bias) * reciprocal;
			}
		}
		float time[3];
		time[0] = (float)position[0]->value * inverse.terms[0] - offset.terms[0];
		time[1] = (float)position[1]->value * inverse.terms[1] - offset.terms[1];
		time[2] = (float)position[2]->value * inverse.terms[2] - offset.terms[2];
		char *const bits = flags.data;
		for (;;)
		{
			int const axis = havok_sweep_cast_earliest_axis(time);
			float *const next_time = &time[axis];
			if (*next_time > distance_left)
			{
				break;
			}
			char const mask = (char)(0x10 << axis);
			for (;;)
			{
				s_havok_sweep_endpoint *p = position[axis];
				unsigned long const id = p->id;
				unsigned char const reached = bits[id] ^= mask;
				if (reached >= 0x70)
				{
					if (id == 0)
					{
						*next_time = 2.0f;
						break;
					}
					s_havok_sweep_box const *const element = &elements.data[id];
					if ((element->owner & 1) == 0)
					{
						float const distance = collector->add_box(element->owner, r);
						if (!(distance_left < distance))
						{
							distance_left = distance;
						}
					}
				}
				unsigned short const value = p->value;
				position[axis] = (s_havok_sweep_endpoint *)((char *)p + step[axis]);
				p = position[axis];
				if (value != p->value)
				{
					*next_time = (float)p->value * inverse.terms[axis] - offset.terms[axis];
					break;
				}
			}
		}
		// the high nibbles back to the start point's
		if (r < rays->count - 1)
		{
			unsigned long *word = (unsigned long *)flags.data;
			unsigned long *const words_end = word + (count >> 2) + 1;
			for (; word < words_end; word += 2)
			{
				unsigned long first = word[0] & 0x0f0f0f0f;
				unsigned long second = word[1] & 0x0f0f0f0f;
				first |= first << 4;
				second |= second << 4;
				word[0] = first;
				word[1] = second;
			}
		}
	}
}
// exchanges two values
__forceinline void havok_sweep_cast_swap_bounds(s_havok_sweep_endpoint *&a, s_havok_sweep_endpoint *&b)
{
	s_havok_sweep_endpoint *const kept = a;
	a = b;
	b = kept;
}

__forceinline void havok_sweep_cast_swap_bounds(float &a, float &b)
{
	float const kept = a;
	a = b;
	b = kept;
}

__forceinline void havok_sweep_cast_swap_bounds(unsigned long &a, unsigned long &b)
{
	unsigned long const kept = a;
	a = b;
	b = kept;
}

// each box the moving box overlaps at the start, then each box whose three
// intervals it enters on the way, is passed to the collector, until the
// collector's distance left is passed
// @retail 0x2e4660
void c_havok_axis_sweep::havok_sweep_cast_box(s_havok_sweep_box_cast const *ray, c_havok_sweep_cast_collector *collector)
{
	s_havok_vector_terms lower_words;
	unsigned long upper_words[4];
	__m128 lower = _mm_sub_ps(ray->from, ray->extent);
	__m128 upper = _mm_add_ps(ray->from, ray->extent);
	{
		s_havok_quantized_corner words;
		havok_sweep_quantize_corner(lower, lower_offset, scale, *(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_cast_ceiling, words);
		lower_words.bits[0] = words.words[0];
		lower_words.bits[1] = words.words[1];
		lower_words.bits[2] = words.words[2];
		lower_words.bits[3] = words.words[3];
		havok_sweep_quantize_corner(upper, lower_offset, scale, *(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_cast_ceiling, words);
		upper_words[0] = words.words[0];
		upper_words[1] = words.words[1];
		upper_words[2] = words.words[2];
		upper_words[3] = words.words[3];
	}

	// one byte per box, a bit for each axis whose interval overlaps
	int const count = elements.size;
	s_havok_stack_byte_array flags(count + 16);
	havok_sweep_clear_flag_blocks(flags.data, count);
	s_havok_sweep_endpoint *low_position[3];
	s_havok_sweep_endpoint *high_position[3];
	{
		s_havok_sweep_axis const *const from = ray->axes ? ray->axes : axes;
		char *const bits = flags.data;
		int bit = 1;
		s_havok_sweep_axis const *axis = from;
		for (int i = 0; i < 3; bit <<= 1, axis++, i++)
		{
			long const size = axis->size;
			s_havok_sweep_endpoint *data = axis->data;
			s_havok_sweep_endpoint *p;
			s_havok_sweep_endpoint const *const middle = data + (size >> 1);
			if (lower_words.bits[i] < middle->value)
			{
				s_havok_sweep_endpoint *const end = data + size - 4;
				for (p = data + 1; p < end && p[3].value <= lower_words.bits[i]; p += 4)
				{
					bits[p[0].id] ^= bit;
					bits[p[1].id] ^= bit;
					bits[p[2].id] ^= bit;
					bits[p[3].id] ^= bit;
				}
				for (; p->value <= lower_words.bits[i]; p++)
				{
					bits[p->id] ^= bit;
				}
				low_position[i] = p;
				for (; p->value <= upper_words[i]; p++)
				{
					bits[p->id] ^= ((p->value & 1) - 1) & bit;
				}
				high_position[i] = p;
			}
			else
			{
				s_havok_sweep_endpoint *const begin = data + 4;
				for (p = data + size - 2; p >= begin && p[-3].value > upper_words[i]; p -= 4)
				{
					bits[p[0].id] ^= bit;
					bits[p[-1].id] ^= bit;
					bits[p[-2].id] ^= bit;
					bits[p[-3].id] ^= bit;
				}
				for (; p->value > upper_words[i]; p--)
				{
					bits[p->id] ^= bit;
				}
				high_position[i] = p + 1;
				for (; p->value > lower_words.bits[i]; p--)
				{
					bits[p->id] ^= -(p->value & 1) & bit;
				}
				low_position[i] = p + 1;
			}
		}
	}

	// the boxes overlapped at the start
	float left = 1.0f;
	{
		s_havok_sweep_box const *element = elements.data;
		unsigned long const *word = (unsigned long const *)flags.data;
		unsigned long const *const words_end = word + (havok_sweep_cast_box_count(elements) >> 2) + 1;
		for (; word < words_end; element += 4, word++)
		{
			if (((*word + 0x01010101) & 0x08080808) == 0)
			{
				continue;
			}
			char const *bytes = (char const *)word;
			havok_sweep_report_initial_overlap(bytes[0], element[0].owner, collector, &left);
			havok_sweep_report_initial_overlap(bytes[1], element[1].owner, collector, &left);
			havok_sweep_report_initial_overlap(bytes[2], element[2].owner, collector, &left);
			havok_sweep_report_initial_overlap(bytes[3], element[3].owner, collector, &left);
		}
	}

	// each axis's step, and the times at which the box's ends reach an
	// endpoint
	s_havok_vector_terms inverse;
	s_havok_vector_terms low_offset;
	s_havok_vector_terms high_offset;
	long step[3];
	long high_toggle[3];
	long low_toggle[3];
	{
		__m128 const delta = _mm_sub_ps(ray->to, ray->from);
		for (int i = 0; i < 3; i++)
		{
			float const scaled = delta.m128_f32[i] * scale.m128_f32[i];
			float const magnitude = (float)fabs(scaled);
			if (scaled > 0.0f)
			{
				step[i] = sizeof(s_havok_sweep_endpoint);
				low_toggle[i] = 0;
				high_toggle[i] = 1;
			}
			else
			{
				step[i] = -(long)sizeof(s_havok_sweep_endpoint);
				havok_sweep_cast_swap_bounds(low_position[i], high_position[i]);
				havok_sweep_cast_swap_bounds(lower.m128_f32[i], upper.m128_f32[i]);
				havok_sweep_cast_swap_bounds(lower_words.bits[i], upper_words[i]);
				low_position[i]--;
				high_position[i]--;
				low_toggle[i] = 1;
				high_toggle[i] = 0;
			}
			float const start = (lower.m128_f32[i] + lower_offset.m128_f32[i]) * scale.m128_f32[i];
			float const finish = (ray->to.m128_f32[i] + lower_offset.m128_f32[i]) * scale.m128_f32[i];
			if (magnitude < 1.192092896e-07f * start || magnitude < finish * 1.192092896e-07f)
			{
				inverse.terms[i] = 0.0f;
				low_offset.terms[i] = -2.0f;
				high_offset.terms[i] = -2.0f;
				continue;
			}
			float const reciprocal = 1.0f / scaled;
			inverse.terms[i] = reciprocal;
			{
				low_offset.terms[i] = ((lower.m128_f32[i] + lower_offset.m128_f32[i]) * scale.m128_f32[i] - quantization_bias) * reciprocal;
			}
			{
				high_offset.terms[i] = ((upper.m128_f32[i] + lower_offset.m128_f32[i]) * scale.m128_f32[i] - quantization_bias) * reciprocal;
			}
		}
	}
	float low_time[3];
	float high_time[3];
	low_time[0] = (float)low_position[0]->value * inverse.terms[0] - low_offset.terms[0];
	low_time[1] = (float)low_position[1]->value * inverse.terms[1] - low_offset.terms[1];
	low_time[2] = (float)low_position[2]->value * inverse.terms[2] - low_offset.terms[2];
	high_time[0] = (float)high_position[0]->value * inverse.terms[0] - high_offset.terms[0];
	high_time[1] = (float)high_position[1]->value * inverse.terms[1] - high_offset.terms[1];
	high_time[2] = (float)high_position[2]->value * inverse.terms[2] - high_offset.terms[2];
	char *const bits = flags.data;
	// the first box's byte stands for the axes' sentinels
	bits[0] = 8;

	// the walk: the leading ends enter boxes, the trailing ends leave them
	int low_axis = havok_sweep_cast_earliest_axis(low_time);
	int high_axis = havok_sweep_cast_earliest_axis(high_time);
	for (;;)
	{
		float *const high_next = &high_time[high_axis];
		float *const low_next = &low_time[low_axis];
		if (*high_next < *low_next)
		{
			if (*high_next > left)
			{
				break;
			}
			for (;;)
			{
				s_havok_sweep_endpoint *p = high_position[high_axis];
				unsigned long const id = p->id;
				unsigned char const reached = bits[id] ^= (char)(((p->value & 1) ^ (char)high_toggle[high_axis]) << high_axis);
				if (reached >= 7)
				{
					if (id == 0)
					{
						*high_next = 2.0f;
						high_axis = havok_sweep_cast_earliest_axis(high_time);
						break;
					}
					s_havok_sweep_box const *const element = &elements.data[id];
					if ((element->owner & 1) == 0)
					{
						float const distance = collector->add_box(element->owner, 0);
						if (!(left < distance))
						{
							left = distance;
						}
					}
				}
				unsigned short const value = p->value;
				high_position[high_axis] = (s_havok_sweep_endpoint *)((char *)p + step[high_axis]);
				p = high_position[high_axis];
				if (value != p->value)
				{
					*high_next = (float)p->value * inverse.terms[high_axis] - high_offset.terms[high_axis];
					high_axis = havok_sweep_cast_earliest_axis(high_time);
					break;
				}
			}
		}
		else
		{
			if (*low_next > left)
			{
				break;
			}
			char const toggle = (char)low_toggle[low_axis];
			s_havok_sweep_endpoint *p;
			for (;;)
			{
				p = low_position[low_axis];
				unsigned long const id = p->id;
				unsigned char const left_box = bits[id] ^= (char)(((p->value & 1) ^ toggle) << low_axis);
				if (left_box > 8)
				{
					*low_next = 2.0f;
					low_axis = havok_sweep_cast_earliest_axis(low_time);
					goto resume_cast;
				}
				unsigned short const value = p->value;
				s_havok_sweep_endpoint *&position = low_position[low_axis];
				position = (s_havok_sweep_endpoint *)((char *)p + step[low_axis]);
				p = position;
				if (value == p->value)
				{
					continue;
				}
				break;
			}
			*low_next = (float)p->value * inverse.terms[low_axis] - low_offset.terms[low_axis];
			low_axis = havok_sweep_cast_earliest_axis(low_time);
		resume_cast:
			;
		}
	}
}
