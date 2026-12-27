// @flags /O2 /GL- /GX
// Ray and box casts find possible collisions by crossing sorted endpoints in order of travel.
// Each endpoint marks the low or high face of a box along one axis.
// havok_sweep_cast_rays follows rays that share one origin. havok_sweep_cast_box follows a moving box,
// whose leading and trailing faces cross endpoints separately.
// A collector receives the owner of each matching box and the ray index. Grid cells are skipped.
// The collector can shorten the cast by returning a smaller fraction of the path.
#include <float.h>
#include "havok_sweep_search.h"
#include <math.h>

// A cast keeps one byte per box with one bit for each axis on which the box overlaps. The box cast uses the
// low half. The ray cast keeps the overlaps of the shared origin there and those of the current ray in the
// high half. The x bit is 0x11 in both halves together and 0x10 in the ray half alone. Shifting left
// selects y and then z. Both casts reserve 16 extra bytes because the clear writes a full final block.
// Box zero owns the sentinels at the ends of the axes. Its bit lies above the axis bits,
// so a sentinel passes the test for a full overlap. A ray stops scanning that axis.
// The leading face of a moving box stops scanning the axis when it reaches box zero.
// The trailing face stops when box zero has at least one axis bit set after the toggle.
enum
{
	k_havok_sweep_flag_block_bytes = 1 << k_havok_sweep_block_shift,
	k_havok_sweep_flag_word_shift = 2, // Four box bytes per word.
	k_havok_sweep_ray_shift = 4,
	k_havok_sweep_box_x_bit = 1,
	k_havok_sweep_origin_and_ray_x_bits = 0x11,
	k_havok_sweep_ray_x_bit = 0x10,
	k_havok_sweep_axis_bits = 0x07,
	k_havok_sweep_sentinel_bit = 0x08,
	k_havok_sweep_ray_axis_bits = 0x70,
	k_havok_sweep_ray_sentinel_bit = 0x80,

	// One copy per byte lets a single test cover four boxes.
	k_havok_sweep_increment_bytes = 0x01010101,
	k_havok_sweep_carry_bits = 0x08080808,
	k_havok_sweep_origin_bits = 0x0f0f0f0f
};

// For negligible motion the crossing fraction is zero minus the offset, beyond the end of the path.
#define k_havok_sweep_inactive_offset -2.0f
#define k_havok_sweep_past_end 2.0f

struct s_havok_byte_array
{
	char *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_byte_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_byte_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(char),
				k_havok_array_block_tag);
		}
	}
};

// The allocator supplies temporary storage from its stack area.
struct s_havok_stack_byte_array : s_havok_byte_array
{
	char *stack_block;
	long stack_capacity;

	s_havok_stack_byte_array(long capacity);
	~s_havok_stack_byte_array();
};

// The ceiling of 65531 keeps the starting point of a ray and both starting corners of a box
// below the upper sentinel. havok_sweep_collect_endpoints builds shorter lists for boxes
// that overlap the query bounds. Their upper sentinel is 65532.
#define k_havok_sweep_cast_ceiling 65531.0f
static __declspec(align(16)) const float g_havok_sweep_cast_ceiling[k_havok_sweep_lane_count] =
{
	k_havok_sweep_cast_ceiling, k_havok_sweep_cast_ceiling, k_havok_sweep_cast_ceiling, k_havok_sweep_cast_ceiling
};

// The segment runs between the two box centers. The extent gives the half size on each axis.
// A null axes pointer selects the full sweep.
struct s_havok_sweep_box_cast
{
	__m128 from;
	__m128 to;
	__m128 extent;
	s_havok_sweep_axis const *axes;
};

// The collector returns a stopping fraction along the segment. A single box cast uses ray index zero.
// The casts never call the first function, and no code here shows what it does.
class c_havok_sweep_cast_collector
{
public:
	virtual void unused_collector_slot() {}
	virtual float add_box(long owner, long ray_index) { return 0.0f; }
};

union s_havok_vector_terms
{
	__m128 vector;
	float terms[k_havok_sweep_lane_count];
	unsigned long bits[k_havok_sweep_lane_count];
};

// Reports a box that overlaps the cast's starting box, and lowers *cutoff_fraction to the collector's fraction if
// that is shorter. All three axis bits must be set. An odd owner identifies a grid cell, which receives no hit.
__forceinline void havok_sweep_report_initial_overlap(char const &flags, long const &owner, c_havok_sweep_cast_collector *collector, float *cutoff_fraction)
{
	if (flags == k_havok_sweep_axis_bits && (owner & k_havok_sweep_cell_flag) == 0)
	{
		float const reported_fraction = collector->add_box(owner, 0);
		if (!(*cutoff_fraction < reported_fraction))
		{
			*cutoff_fraction = reported_fraction;
		}
	}
}

// Returns the axis with the earliest crossing time. Ties go to the axis with the higher index.
__forceinline int havok_sweep_cast_earliest_axis(float const *times)
{
	if (times[0] < times[1])
	{
		return times[0] < times[2] ? 0 : 2;
	}
	return times[1] < times[2] ? 1 : 2;
}

// The rays share a start point. The stride gives the byte distance between successive ends.
// A null axes pointer selects the full sweep.
struct s_havok_sweep_ray_bundle
{
	__m128 start;
	long count;
	char const *ends;
	long end_stride;
	s_havok_sweep_axis const *axes;
};

// Reports a box that contains the shared origin to every ray's collector. Both sets of axis bits must be
// set. A grid cell receives no hit. Each ray keeps its own shortest stopping fraction in cutoff_fractions.
__forceinline void havok_sweep_report_origin_box(char const &flags, long const &owner, s_havok_sweep_ray_bundle const *rays,
	c_havok_sweep_cast_collector *collector, long collector_stride, s_havok_stack_long_array const &cutoff_fractions)
{
	if (flags == (k_havok_sweep_axis_bits | k_havok_sweep_ray_axis_bits) && (owner & k_havok_sweep_cell_flag) == 0)
	{
		c_havok_sweep_cast_collector *each = collector;
		for (int r = 0; r < rays->count; r++)
		{
			float &slot = ((float *)cutoff_fractions.data)[r];
			float const reported_fraction = each->add_box(owner, r);
			float const kept = slot;
			((float *)cutoff_fractions.data)[r] = kept < reported_fraction ? kept : reported_fraction;
			each = (c_havok_sweep_cast_collector *)((char *)each + collector_stride);
		}
	}
}

__forceinline long havok_sweep_cast_box_count(s_havok_sweep_box_array const &list)
{
	return list.size;
}

// Reports the boxes each ray meets to its collector, up to that ray's stopping fraction.
// Finds the boxes containing the shared origin once and reports them to every collector first.
// The collector stride is in bytes.
// @retail 0x2e3d40
void c_havok_axis_sweep::havok_sweep_cast_rays(s_havok_sweep_ray_bundle const *rays, c_havok_sweep_cast_collector *collectors, long collector_stride)
{
	__declspec(align(16)) unsigned long start_words[k_havok_sweep_lane_count];
	{
		s_havok_quantized_corner words;
		havok_sweep_quantize_corner(rays->start, lower_offset, scale,
			*(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_cast_ceiling, words);
		start_words[0] = words.words[0];
		start_words[1] = words.words[1];
		start_words[2] = words.words[2];
		start_words[3] = words.words[3];
	}
	// Each half of a byte (nibble) has one bit per axis. The low nibble records the origin's overlaps.
	// The high nibble tracks the current ray as it crosses endpoints.
	int const count = elements.size;
	s_havok_stack_byte_array flags(count + k_havok_sweep_flag_block_bytes);
	havok_sweep_clear_flag_blocks(flags.data, count);
	s_havok_sweep_endpoint *start_position[k_havok_sweep_axis_count];
	{
		// Crossing just one endpoint places the origin inside that interval.
		s_havok_sweep_axis const *const from = rays->axes ? rays->axes : axes;
		char *const bits = flags.data;
		int bit = k_havok_sweep_origin_and_ray_x_bits;
		s_havok_sweep_axis const *axis = from;
		for (int i = 0; i < k_havok_sweep_axis_count; bit <<= 1, axis++, i++)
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

	// The stack array supplies one word per ray, read and written as a float.
	// A fraction of one lets the ray reach its end.
	s_havok_stack_long_array cutoff_fractions(rays->count);
	cutoff_fractions.size = rays->count;
	for (int i = 0; i < rays->count; i++)
	{
		((float *)cutoff_fractions.data)[i] = 1.0f;
	}

	// Each word covers four boxes. The scan skips up to three words with no full overlap at a time.
	// Adding one to a byte with all three origin bits set carries into bit 3.
	{
		s_havok_sweep_box const *element = elements.data;
		unsigned long const *word = (unsigned long const *)flags.data;
		unsigned long const *const words_end = word + (havok_sweep_cast_box_count(elements) >> k_havok_sweep_flag_word_shift) + 1;
		while (word < words_end)
		{
			if (((word[0] + k_havok_sweep_increment_bytes) & k_havok_sweep_carry_bits) == 0)
			{
				if (((word[1] + k_havok_sweep_increment_bytes) & k_havok_sweep_carry_bits) == 0)
				{
					if (((word[2] + k_havok_sweep_increment_bytes) & k_havok_sweep_carry_bits) == 0)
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
			// Every ray starts inside the same set of boxes.
			char const *bytes = (char const *)word;
			havok_sweep_report_origin_box(bytes[0], element[0].owner, rays, collectors, collector_stride, cutoff_fractions);
			havok_sweep_report_origin_box(bytes[1], element[1].owner, rays, collectors, collector_stride, cutoff_fractions);
			havok_sweep_report_origin_box(bytes[2], element[2].owner, rays, collectors, collector_stride, cutoff_fractions);
			havok_sweep_report_origin_box(bytes[3], element[3].owner, rays, collectors, collector_stride, cutoff_fractions);
			element += 4;
			word++;
		}
	}
	// The sentinel bit in the high half makes every sentinel crossing pass the hit test below, which then sets
	// the axis to a crossing time of two, beyond the ray's end. The one in the low half restores it when the
	// next ray copies the low half into the high half.
	flags.data[0] = (char)(k_havok_sweep_sentinel_bit | k_havok_sweep_ray_sentinel_bit);

	c_havok_sweep_cast_collector *collector = collectors;
	for (int r = 0; r < rays->count; collector = (c_havok_sweep_cast_collector *)((char *)collector + collector_stride), r++)
	{
		float cutoff_fraction = ((float *)cutoff_fractions.data)[r];
		s_havok_sweep_endpoint *position[k_havok_sweep_axis_count];
		position[0] = start_position[0];
		position[1] = start_position[1];
		position[2] = start_position[2];
		s_havok_vector_terms inverse;
		s_havok_vector_terms offset;
		long step[k_havok_sweep_axis_count];
		{
			// Each ray follows the endpoints in its direction of travel.
			s_havok_vector_terms end;
			__m128 const *const ray_end = (__m128 const *)(rays->ends + rays->end_stride * r);
			end.vector = *ray_end;
			s_havok_vector_terms direction;
			direction.vector = _mm_sub_ps(*ray_end, rays->start);
			for (int i = 0; i < k_havok_sweep_axis_count; i++)
			{
				float const scaled = direction.terms[i] * scale.m128_f32[i];
				float const magnitude = (float)fabs(scaled);
				float const start = (lower_offset.m128_f32[i] + rays->start.m128_f32[i]) * scale.m128_f32[i];
				float const finish = (end.terms[i] + lower_offset.m128_f32[i]) * scale.m128_f32[i];
				// Negligible motion puts the next crossing beyond the ray.
				if (magnitude < start * FLT_EPSILON || magnitude < FLT_EPSILON * finish)
				{
					inverse.terms[i] = 0.0f;
					offset.terms[i] = k_havok_sweep_inactive_offset;
					continue;
				}
				float const reciprocal = 1.0f / scaled;
				// The step is a signed byte count so the scan can run in either direction.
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

		// Crossing times are fractions of the entire ray.
		float time[k_havok_sweep_axis_count];
		time[0] = (float)position[0]->value * inverse.terms[0] - offset.terms[0];
		time[1] = (float)position[1]->value * inverse.terms[1] - offset.terms[1];
		time[2] = (float)position[2]->value * inverse.terms[2] - offset.terms[2];
		char *const bits = flags.data;
		for (;;)
		{
			int const axis = havok_sweep_cast_earliest_axis(time);
			float *const next_time = &time[axis];
			if (*next_time > cutoff_fraction)
			{
				break;
			}
			// Endpoints at the same coordinate share one crossing time.
			char const mask = (char)((long)k_havok_sweep_ray_x_bit << axis);
			for (;;)
			{
				s_havok_sweep_endpoint *p = position[axis];
				unsigned long const id = p->id;
				unsigned char const reached = bits[id] ^= mask;
				if (reached >= k_havok_sweep_ray_axis_bits)
				{
					if (id == 0)
					{
						*next_time = k_havok_sweep_past_end;
						break;
					}
					// All three axes now overlap at the crossing.
					s_havok_sweep_box const *const element = &elements.data[id];
					if ((element->owner & k_havok_sweep_cell_flag) == 0)
					{
						float const reported_fraction = collector->add_box(element->owner, r);
						if (!(cutoff_fraction < reported_fraction))
						{
							cutoff_fraction = reported_fraction;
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

		// Restore the initial axis bits for the next ray.
		if (r < rays->count - 1)
		{
			unsigned long *word = (unsigned long *)flags.data;
			unsigned long *const words_end = word + (count >> k_havok_sweep_flag_word_shift) + 1;
			for (; word < words_end; word += 2)
			{
				unsigned long first = word[0] & k_havok_sweep_origin_bits;
				unsigned long second = word[1] & k_havok_sweep_origin_bits;
				first |= first << k_havok_sweep_ray_shift;
				second |= second << k_havok_sweep_ray_shift;
				word[0] = first;
				word[1] = second;
			}
		}
	}
}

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

// Moves a box along a segment and reports the boxes it meets, up to the collector's stopping fraction.
// Reports initial overlaps first, then checks all three axis bits at each leading face crossing.
// A box can be reported again if its bits stay set.
// @retail 0x2e4660
void c_havok_axis_sweep::havok_sweep_cast_box(s_havok_sweep_box_cast const *box_cast, c_havok_sweep_cast_collector *collector)
{
	s_havok_vector_terms lower_words;
	unsigned long upper_words[k_havok_sweep_lane_count];
	// The starting corners set the search range on each axis.
	__m128 lower = _mm_sub_ps(box_cast->from, box_cast->extent);
	__m128 upper = _mm_add_ps(box_cast->from, box_cast->extent);
	{
		s_havok_quantized_corner words;
		havok_sweep_quantize_corner(lower, lower_offset, scale,
			*(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_cast_ceiling, words);
		lower_words.bits[0] = words.words[0];
		lower_words.bits[1] = words.words[1];
		lower_words.bits[2] = words.words[2];
		lower_words.bits[3] = words.words[3];
		havok_sweep_quantize_corner(upper, lower_offset, scale,
			*(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_cast_ceiling, words);
		upper_words[0] = words.words[0];
		upper_words[1] = words.words[1];
		upper_words[2] = words.words[2];
		upper_words[3] = words.words[3];
	}

	// Each box has one byte with a bit for each overlapping axis.
	int const count = elements.size;
	s_havok_stack_byte_array flags(count + k_havok_sweep_flag_block_bytes);
	havok_sweep_clear_flag_blocks(flags.data, count);
	s_havok_sweep_endpoint *low_position[k_havok_sweep_axis_count];
	s_havok_sweep_endpoint *high_position[k_havok_sweep_axis_count];
	{
		s_havok_sweep_axis const *const from = box_cast->axes ? box_cast->axes : axes;
		char *const bits = flags.data;
		int bit = k_havok_sweep_box_x_bit;
		s_havok_sweep_axis const *axis = from;
		for (int i = 0; i < k_havok_sweep_axis_count; bit <<= 1, axis++, i++)
		{
			long const size = axis->size;
			s_havok_sweep_endpoint *data = axis->data;
			s_havok_sweep_endpoint *p;
			s_havok_sweep_endpoint const *const middle = data + (size >> 1);
			// Scan from either end to the nearer face. Between the faces, count only
			// lower endpoints going forward or upper endpoints going backward.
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
					bits[p->id] ^= ((p->value & (long)k_havok_sweep_upper_flag) - 1) & bit;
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
					bits[p->id] ^= -(p->value & (long)k_havok_sweep_upper_flag) & bit;
				}
				low_position[i] = p + 1;
			}
		}
	}

	// Adding one carries into bit 3 only when all three axes overlap.
	float cutoff_fraction = 1.0f;
	{
		s_havok_sweep_box const *element = elements.data;
		unsigned long const *word = (unsigned long const *)flags.data;
		unsigned long const *const words_end = word + (havok_sweep_cast_box_count(elements) >> k_havok_sweep_flag_word_shift) + 1;
		for (; word < words_end; element += 4, word++)
		{
			if (((*word + k_havok_sweep_increment_bytes) & k_havok_sweep_carry_bits) == 0)
			{
				continue;
			}
			// Initial overlaps can shorten the cast before the box moves.
			char const *bytes = (char const *)word;
			havok_sweep_report_initial_overlap(bytes[0], element[0].owner, collector, &cutoff_fraction);
			havok_sweep_report_initial_overlap(bytes[1], element[1].owner, collector, &cutoff_fraction);
			havok_sweep_report_initial_overlap(bytes[2], element[2].owner, collector, &cutoff_fraction);
			havok_sweep_report_initial_overlap(bytes[3], element[3].owner, collector, &cutoff_fraction);
		}
	}

	// For negative motion, swap the ends so the high end always leads. An axis with negligible
	// motion gets a crossing time of two, beyond the end of the cast.
	// A face changes a box's axis bit where the low bit of the endpoint differs from the face's toggle.
	// Going forward, the leading face enters boxes at lower endpoints and the trailing face leaves them at
	// upper endpoints. Going backward, the leading face enters at upper endpoints and the trailing face
	// leaves at lower ones.
	s_havok_vector_terms inverse;
	s_havok_vector_terms low_offset;
	s_havok_vector_terms high_offset;
	long step[k_havok_sweep_axis_count];
	long high_toggle[k_havok_sweep_axis_count];
	long low_toggle[k_havok_sweep_axis_count];
	{
		__m128 const delta = _mm_sub_ps(box_cast->to, box_cast->from);
		for (int i = 0; i < k_havok_sweep_axis_count; i++)
		{
			float const scaled = delta.m128_f32[i] * scale.m128_f32[i];
			float const magnitude = (float)fabs(scaled);
			if (scaled > 0.0f)
			{
				// The step is a signed byte count so the scan can run in either direction.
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
			float const trailing_face_start = (lower.m128_f32[i] + lower_offset.m128_f32[i]) * scale.m128_f32[i];
			float const center_finish = (box_cast->to.m128_f32[i] + lower_offset.m128_f32[i]) * scale.m128_f32[i];
			if (magnitude < FLT_EPSILON * trailing_face_start || magnitude < center_finish * FLT_EPSILON)
			{
				inverse.terms[i] = 0.0f;
				low_offset.terms[i] = k_havok_sweep_inactive_offset;
				high_offset.terms[i] = k_havok_sweep_inactive_offset;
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

	// Each axis tracks crossings for both faces of the box.
	float low_time[k_havok_sweep_axis_count];
	float high_time[k_havok_sweep_axis_count];
	low_time[0] = (float)low_position[0]->value * inverse.terms[0] - low_offset.terms[0];
	low_time[1] = (float)low_position[1]->value * inverse.terms[1] - low_offset.terms[1];
	low_time[2] = (float)low_position[2]->value * inverse.terms[2] - low_offset.terms[2];
	high_time[0] = (float)high_position[0]->value * inverse.terms[0] - high_offset.terms[0];
	high_time[1] = (float)high_position[1]->value * inverse.terms[1] - high_offset.terms[1];
	high_time[2] = (float)high_position[2]->value * inverse.terms[2] - high_offset.terms[2];
	char *const bits = flags.data;
	bits[0] = (char)k_havok_sweep_sentinel_bit;

	// The leading face enters boxes and the trailing face leaves them. Exits take priority on ties.
	int low_axis = havok_sweep_cast_earliest_axis(low_time);
	int high_axis = havok_sweep_cast_earliest_axis(high_time);
	for (;;)
	{
		float *const high_next = &high_time[high_axis];
		float *const low_next = &low_time[low_axis];
		if (*high_next < *low_next)
		{
			if (*high_next > cutoff_fraction)
			{
				break;
			}
			// The leading face can encounter several boxes at once.
			for (;;)
			{
				s_havok_sweep_endpoint *p = high_position[high_axis];
				unsigned long const id = p->id;
				unsigned char const reached = bits[id] ^=
					(char)(((p->value & (long)k_havok_sweep_upper_flag) ^ (char)high_toggle[high_axis]) << high_axis);
				if (reached >= k_havok_sweep_axis_bits)
				{
					if (id == 0)
					{
						*high_next = k_havok_sweep_past_end;
						high_axis = havok_sweep_cast_earliest_axis(high_time);
						break;
					}
					// Only a full overlap can shorten the remaining cast.
					s_havok_sweep_box const *const element = &elements.data[id];
					if ((element->owner & k_havok_sweep_cell_flag) == 0)
					{
						float const reported_fraction = collector->add_box(element->owner, 0);
						if (!(cutoff_fraction < reported_fraction))
						{
							cutoff_fraction = reported_fraction;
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
			if (*low_next > cutoff_fraction)
			{
				break;
			}
			// The trailing face clears overlaps without reporting hits.
			char const toggle = (char)low_toggle[low_axis];
			s_havok_sweep_endpoint *p;
			for (;;)
			{
				p = low_position[low_axis];
				unsigned long const id = p->id;
				unsigned char const overlap_bits = bits[id] ^=
					(char)(((p->value & (long)k_havok_sweep_upper_flag) ^ toggle) << low_axis);
				if (overlap_bits > k_havok_sweep_sentinel_bit)
				{
					*low_next = k_havok_sweep_past_end;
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
