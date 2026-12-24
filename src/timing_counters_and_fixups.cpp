// @flags /O2 /Ob1 /Gr
// A stopwatch on the processor's time stamp counter, the RGB565 color expansion of the S3TC decoder, and the
// fixups that turn the offsets in a loaded block of geometry into pointers.
#include "base_definitions.h"
#include <xtl.h>
#include "timing_counters_and_fixups.h"

__int64 timing_counter_peek(timing_counter *c);

static inline __int64 read_tsc(void)
{
	volatile __int64 t = 0;
	__asm rdtsc
}

// Clears a counter and starts it.
// @retail 0x223af0
timing_counter *timing_counter_start(timing_counter *c)
{
	((volatile timing_counter *)c)->total = 0;
	c->start = read_tsc();
	c->stopped = false;
	return c;
}

// Lets a stopped counter run on and returns the ticks counted so far.
// @retail 0x223b20
__int64 timing_counter_resume(timing_counter *c)
{
	__int64 total = timing_counter_peek(c);

	if (c->stopped)
	{
		((volatile timing_counter *)c)->stopped = false;
		c->start = read_tsc();
	}
	return total;
}

/* The barrier in timing_counter_stop is there to match the original's code. */
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Stops a counter and returns its total in ticks. A run that would come out negative counts as 0.
// @retail 0x223b60
__int64 timing_counter_stop(timing_counter *c)
{
	if (!c->stopped)
	{
		_ReadWriteBarrier();
		__int64 delta = read_tsc() - c->start;
		if (delta < 0) delta = 0;
		c->total += delta;
		c->stopped = true;
	}
	return c->total;
}
#pragma function(_ReadWriteBarrier)

// Converts time stamp ticks to seconds, at 733,333,333 ticks to a second.
// @retail 0x223bb0
double timing_ticks_to_seconds(__int64 ticks)
{
	const __int64 frequency = 733333333;
	__int64 q = ticks / frequency;
	__int64 r = ticks - q * frequency;
	return (double)r / (double)frequency + (double)q;
}

// Returns the ticks counted so far without stopping the counter.
// @retail 0x223c20
__int64 timing_counter_peek(timing_counter *c)
{
	__int64 total = c->total;
	if (!c->stopped)
	{
		__int64 delta = read_tsc() - c->start;
		if (delta < 0) delta = 0;
		total += delta;
	}
	return total;
}

// Expands a packed RGB565 color into three eight-bit channels by repeating the high bits. Alpha is undefined.
// @retail 0x223e70
void s3tc_expand_rgb565(const word *rgb, S3TC_COLOR *out)
{
	S3TC_COLOR color;
	word w = *rgb;
	color.b = (byte)w;
	w >>= 5;
	color.g = (byte)w;
	w >>= 6;
	color.r = (byte)w;
	color.b <<= 3;
	color.g <<= 2;
	color.r <<= 3;
	color.b |= color.b >> 5;
	color.g |= color.g >> 6;
	color.r |= color.r >> 5;
	*out = color;
}

// Finds the element an entry of type 2 refers to. base8 is the start of the block's data.
PRIVATE inline s_fixup_element *fixup_entry_target(s_fixup_entry *entry, byte *base8)
{
	if (entry->target_index == 0xFFFF)
		return (s_fixup_element *)(base8 + entry->target_offset);
	return (s_fixup_element *)(*(byte **)(base8 + entry->target_offset + 4) + (entry->target_index << 5));
}

// Links the group to the data after the eight-byte header at base and resolves resource offsets.
// Types 0 and 1 set counts and pointers. All other types build the same inline header as type 2.
// @retail 0x223c70
void fixup_group_apply(s_fixup_group *group, byte *base)
{
	byte *base8 = base + 8;
	s_fixup_pointer *root = (s_fixup_pointer *)((byte *)group + group->pointer_offset);
	root->count = 1;
	root->pointer = base8;
	for (long i = 0; i < group->entry_count; i++)
	{
		s_fixup_entry *entry = &group->entries[i];
		if (entry->offset == NONE)
			continue;
		byte *address = base + group->data_offset + entry->offset + 8;
		switch (entry->type)
		{
		case 0:
		{
			s_fixup_pointer *target = (s_fixup_pointer *)(base8 + entry->target_offset);
			target->count = entry->value / entry->target_index;
			target->pointer = address;
			break;
		}
		case 1:
		{
			s_fixup_pointer *target = (s_fixup_pointer *)(base8 + entry->target_offset);
			target->count = entry->value;
			target->pointer = address;
			break;
		}
		default:
		{
			s_fixup_element *element = fixup_entry_target(entry, base8);
			short quotient = (short)((entry->value - element->base) / element->divisor);
			element->relative = (long)address - element->first_vertex_offset;
			element->quotient = quotient;
			s_fixup_trailer *trailer = &element->inline_trailer;
			element->trailer = trailer;
			trailer->count = 1;
			trailer->packed = (dword)address - element->first_vertex_offset;
			trailer->resource_lock = 0;
			trailer->packed &= 0xFFFFFFF;
			break;
		}
		}
	}
}

// Tells whether the graphics device still uses the data of an element.
PRIVATE inline bool fixup_element_is_busy(s_fixup_element *element)
{
	D3DResource *resource = (D3DResource *)element->trailer;
	bool busy = false;
	if (resource)
		busy = resource->IsBusy() > 0;
	return busy;
}

// Tells whether the graphics device still uses any type 2 resource of a block.
// @retail 0x223d80
bool fixup_group_has_resource(s_fixup_group *group, byte *base)
{
	bool result = false;
	byte *base8 = base + 8;
	for (long i = 0; i < group->entry_count; i++)
	{
		s_fixup_entry *entry = &group->entries[i];
		if (entry->offset != NONE && entry->type == 2)
		{
			if (fixup_element_is_busy(fixup_entry_target(entry, base8)))
			{
				result = true;
				break;
			}
		}
	}
	return result;
}

// Waits until the graphics device has finished with every type 2 resource of a block. It frees nothing.
// @retail 0x223e00
void fixup_group_release_resources(s_fixup_group *group, byte *base)
{
	byte *base8 = base + 8;
	for (long i = 0; i < group->entry_count; i++)
	{
		s_fixup_entry *entry = &group->entries[i];
		if (entry->offset != NONE && entry->type == 2)
		{
			D3DResource *resource = (D3DResource *)fixup_entry_target(entry, base8)->trailer;
			if (resource)
				resource->BlockUntilNotBusy();
		}
	}
}
