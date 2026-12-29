/* port/graphics/graphics_queue_state.c: copies the parts of a pixel state that a
   queued draw reads, and compares two states by them.

   A queued draw's pixel state (some 3,000 bytes) is copied into the draw's
   place on the device's thread, and out of it into the band's own copy for
   every band of every draw. Three fifths of it are the four stages' tables
   of 16 levels, of which a stage that is on reads its mip_levels first ones
   and a stage that is off none. So the cache lines that hold only levels
   nobody reads are left out of both copies. On x86 the partial copy into the place
   uses streaming stores, as the triangles' does (graphics_queue_triangles.c).
   The drawing threads read the place, and the lines were last in their caches.

   Start at port_raster_state_keep. With HALO2_PORT_RASTER_KEEP unset or 1,
   both copies omit unused lines. Set it to 0 to copy the whole state.
   With check, both copies fill omitted lines with 0xa5 so stray reads
   can show up in the picture. */

#define _GNU_SOURCE

#include <stddef.h>
#include <string.h>

#include "graphics_settings.h"
#include "graphics_queue_internal.h"

static int port_raster_keep_mode = -1;   /* -1 not read yet, 0 all, 1 the parts, 2 the check */

static __attribute__((noinline)) void port_raster_keep_read(void)
{
	port_raster_keep_mode = port_graphics_check_mode(getenv("HALO2_PORT_RASTER_KEEP"));
}

/* how many levels of its table a stage reads */
static inline DWORD port_raster_levels_read(struct port_sampler const *s)
{
	return !s->on ? 0 : s->mip_levels < PORT_SAMPLER_LEVELS ? s->mip_levels : PORT_SAMPLER_LEVELS;
}

/* the state's bytes from FROM up to TO, whole cache lines of 64; STREAM
   selects streaming stores on x86 (OUT is then at a line's start) */
static inline __attribute__((always_inline)) void port_raster_state_lines(char *out, char const *in, size_t from,
	size_t to, int stream)
{
	for (; from < to; from += 64)
	{
		__m128i a = _mm_loadu_si128((__m128i const *)(in + from)), b = _mm_loadu_si128((__m128i const *)(in + from + 16));
		__m128i c = _mm_loadu_si128((__m128i const *)(in + from + 32)), d = _mm_loadu_si128((__m128i const *)(in + from + 48));
		if (stream)
		{
			_mm_stream_si128((__m128i *)(out + from), a);
			_mm_stream_si128((__m128i *)(out + from + 16), b);
			_mm_stream_si128((__m128i *)(out + from + 32), c);
			_mm_stream_si128((__m128i *)(out + from + 48), d);
		}
		else
		{
			_mm_storeu_si128((__m128i *)(out + from), a);
			_mm_storeu_si128((__m128i *)(out + from + 16), b);
			_mm_storeu_si128((__m128i *)(out + from + 32), c);
			_mm_storeu_si128((__m128i *)(out + from + 48), d);
		}
	}
}

static inline __attribute__((always_inline)) void port_raster_state_parts(struct port_pixel_state *to,
	struct port_pixel_state const *from, int stream)
{
	size_t const lines = sizeof(*from) & ~(size_t)63;
	size_t done = 0, stage;
	int check = port_raster_keep_mode == 2;
	for (stage = 0; stage <= PORT_TEXTURE_STAGES; stage++)
	{
		/* Each turn copies one part of the state. The first part goes from
		   the state's start to the last level that the first stage reads.
		   The next ones go from their stage's first byte to the last level
		   it reads. The last part has no stage: it goes from the end of the
		   stages to the end of the state. */
		size_t begin = stage ? offsetof(struct port_pixel_state, samplers) + stage * sizeof(struct port_sampler) : 0;
		size_t end = sizeof(*from);
		if (stage < PORT_TEXTURE_STAGES)
		{
			DWORD const levels = port_raster_levels_read(&from->samplers[stage]);
			end = offsetof(struct port_pixel_state, samplers) + stage * sizeof(struct port_sampler) +
				offsetof(struct port_sampler, mips) + levels * sizeof(struct port_sampler_level);
		}
		begin &= ~(size_t)63;
		end = (end + 63) & ~(size_t)63;
		if (begin < done)
			begin = done;
		if (end > lines)
			end = lines;
		if (check && begin > done)
			memset((char *)to + done, 0xa5, begin - done);
		if (begin < end)
		{
			port_raster_state_lines((char *)to, (char const *)from, begin, end, stream);
			done = end;
		}
	}
	/* the bytes after the last whole line */
	memcpy((char *)to + lines, (char const *)from + lines, sizeof(*from) - lines);
}

/* Copies a draw's state into its place in the queue, which is at a cache
   line's start. port_raster_state_take copies it from there into a band's
   own copy. */
__attribute__((noinline)) void port_raster_state_keep(struct port_pixel_state *to,
	struct port_pixel_state const *from)
{
	if (port_raster_keep_mode < 0)
		port_raster_keep_read();
	if (port_raster_keep_mode == 0)
	{
		*to = *from;
		return;
	}
	port_raster_state_parts(to, from, 1);
	/* (seen before the place is published: port_raster_place_filled) */
	_mm_sfence();
}

void port_raster_state_take(struct port_pixel_state *to, struct port_pixel_state const *from)
{
	if (port_raster_keep_mode > 0)
		port_raster_state_parts(to, from, 0);
	else
		*to = *from;
}

/* whether a draw's state is the queued one's (whose levels past those a
   stage reads need not be kept: port_raster_state_keep) */
int port_raster_state_same(struct port_pixel_state const *a, struct port_pixel_state const *b)
{
	unsigned stage;
	size_t past = offsetof(struct port_pixel_state, samplers) + sizeof(a->samplers);
	if (memcmp(a, b, offsetof(struct port_pixel_state, samplers)) != 0 ||
		memcmp((char const *)a + past, (char const *)b + past, sizeof(*a) - past) != 0)
		return 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &a->samplers[stage];
		DWORD const levels = port_raster_levels_read(s);
		if (memcmp(s, &b->samplers[stage], offsetof(struct port_sampler, mips)) != 0 ||
			memcmp(s->mips, b->samplers[stage].mips, levels * sizeof(s->mips[0])) != 0)
			return 0;
	}
	return 1;
}
