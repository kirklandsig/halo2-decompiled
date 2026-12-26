/* port/graphics/graphics_kept.c: the levels of textures that draws of the
   software path keep reading, worked out once as plain rows of 32-bit texels.
   Without this every band of every draw takes a texture apart again, its
   compressed blocks or its swizzled order, though most textures hardly ever
   change. The queue tells this file when the memory may have changed
   (graphics_stages.h), and a level is held against its bytes before it is read
   again. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_plan.h"

/* When a level is right. A kept level has the bytes it was worked out from
   (and a palette's 256 colours), and the time it was last found equal to the
   memory. The game writes a texture's memory only after a wait that comes
   through graphics_queue.c (a lock, a busy test, the device's waits), or
   without one in a place where the device moves the memory's epoch
   (graphics_target.h). So there are three notices:

   - port_pixel_kept_moved (every wait for all, every move of the epoch but
     the software's own draws and clears) moves the time on: each kept
     level is compared with the memory again before its next use;
   - port_pixel_kept_changes (a wait for some memory alone) marks the
     levels over that memory for the same;
   - port_pixel_kept_written (the memory a queued draw, clear or copy
     writes) puts the levels over it out of use: such memory changes in the
     queue's order, with no wait, so its readers read the memory itself.

   Who compares. A queued draw's textures do not change while it waits in the
   queue (the game waits first), so what one band finds right stays right for
   the draw's other bands. The levels read lately are compared when the draw
   is set up, before any band has it (port_kept_ahead). Any other is compared
   by the first band to ask, alone; bands that ask meanwhile read the memory
   and ask again.

   Which are kept. A level is worked out when draws some way apart have read
   it, and only up to PORT_KEPT_BYTES in all; one whose bytes keep changing is
   left alone. Levels are given up in port_pixel_kept_tidy, once no draw can
   read them.

   How often and how lately a level is read is counted in beats: one a draw,
   clear or copy of the device's thread (port_pixel_kept_beat), and
   PORT_KEPT_MOVE a move of the time. The time alone says too little there: a
   loading screen draws the same pictures for hundreds of frames without one
   wait that moves it. Beats say nothing about what is right: a level is stale
   by the time and the marks alone. They have 32 bits in the 32-bit program and
   run over after some hours of play, so two are only ever compared by their
   distance.

   HALO2_PORT_PIXEL_KEPT: unset or 1, this; 0, every draw reads the memory;
   check: every draw's first use compares the level with the memory
   whatever the time says, and the levels found stale are counted. */
#define PORT_KEPT_LEVELS 8192            /* a power of two; at most three quarters of them used */
#define PORT_KEPT_BYTES ((size_t)128 << 20)
#define PORT_KEPT_MOVE 256u              /* the beats of a move of the time */
#define PORT_KEPT_APART 16u              /* reads so many beats apart count as two */
#define PORT_KEPT_TIMES 4                /* a level is worked out when so many reads counted */
#define PORT_KEPT_AHEAD (64 * PORT_KEPT_MOVE)       /* a level a band asked for within so many beats is compared ahead */
#define PORT_KEPT_WRITES 48              /* the ranges of memory draws write that are kept */
#define PORT_KEPT_UNREAD (256 * PORT_KEPT_MOVE)     /* a level not read for so many beats may be given up */
#define PORT_KEPT_WRITTEN (2048 * PORT_KEPT_MOVE)   /* memory no draw wrote for so many beats is a texture's again */

struct port_kept_level const port_kept_nothing;
static struct port_kept_level port_kept_levels[PORT_KEPT_LEVELS];
/* the memory of each level known (and of its palette), one after another,
   for the waits for some memory: a hundred and more a frame ask, and
   thousands while the game brings in a new part of a level. So the spans'
   ends lie in rows of their own, looked at four at a time, each address
   with its top bit turned over: the processor compares signed numbers */
static struct __attribute__((aligned(16))) port_kept_spans
{
	int32_t from[2 * PORT_KEPT_LEVELS], to[2 * PORT_KEPT_LEVELS];
	struct port_kept_level *level[2 * PORT_KEPT_LEVELS];
} port_kept_spans;
static unsigned port_kept_span_count;
static size_t port_kept_bytes;                   /* the memory of all levels worked out */
static unsigned port_kept_count;
static int port_kept_lock, port_kept_crowded;
static unsigned long port_kept_now = 1;          /* the time: moved on by the device's thread */
unsigned long port_kept_beats = PORT_KEPT_MOVE;   /* and the beats, by it too */
static struct port_kept_write
{
	BYTE const *from, *to;
	unsigned long at;
} port_kept_writes[PORT_KEPT_WRITES];
/* what is counted, for the queue's notes: how often a level was asked for, found
   right at the time or compared (and the bytes); worked out; found changed;
   found stale (the check's); and left to the memory: as draws write it or its
   kind is not kept, as it is read too seldom, for want of room, as it keeps
   changing, or while another thread is at it */
enum port_kept_told
{
	PORT_TOLD_ASKED, PORT_TOLD_RIGHT, PORT_TOLD_COMPARED, PORT_TOLD_COMPARED_BYTES, PORT_TOLD_WORKED_OUT,
	PORT_TOLD_CHANGED, PORT_TOLD_STALE, PORT_TOLD_LEFT, PORT_TOLD_LEFT_SELDOM, PORT_TOLD_LEFT_NO_ROOM,
	PORT_TOLD_LEFT_CHANGING, PORT_TOLD_LEFT_BUSY, PORT_TOLD_COUNTS
};
/* each thread has counts of its own (one shared count was a third of an ask's
   time); the threads past the last share it, and may lose some */
#define PORT_KEPT_TALLIES 96
static struct port_kept_tally
{
	unsigned long long n[PORT_TOLD_COUNTS];
	char apart[32];
} __attribute__((aligned(64))) port_kept_tallies[PORT_KEPT_TALLIES];
static unsigned port_kept_tally_threads;
static __thread struct port_kept_tally *port_kept_tally_own;

static inline __attribute__((always_inline)) void port_kept_tell(enum port_kept_told which, size_t by)
{
	struct port_kept_tally *own = port_kept_tally_own;
	if (!own)
	{
		unsigned at = __atomic_fetch_add(&port_kept_tally_threads, 1, __ATOMIC_RELAXED);
		own = port_kept_tally_own = &port_kept_tallies[at < PORT_KEPT_TALLIES ? at : PORT_KEPT_TALLIES - 1];
	}
	__atomic_store_n(&own->n[which], __atomic_load_n(&own->n[which], __ATOMIC_RELAXED) + by, __ATOMIC_RELAXED);
}

static unsigned long long port_kept_count_of(enum port_kept_told which)
{
	unsigned long long all = 0;
	unsigned i;
	for (i = 0; i < PORT_KEPT_TALLIES; i++)
		all += __atomic_load_n(&port_kept_tallies[i].n[which], __ATOMIC_RELAXED);
	return all;
}

static void port_kept_last_report(void);

static int port_kept_mode(void)
{
	static int told;
	static int mode = -1;
	int got = __atomic_load_n(&mode, __ATOMIC_RELAXED);
	if (got < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_KEPT");
		got = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
		if (got == 2)
			port_at_end(port_kept_last_report, &told);
		__atomic_store_n(&mode, got, __ATOMIC_RELAXED);
	}
	return got;
}

static void port_kept_take(void)
{
	while (__atomic_exchange_n(&port_kept_lock, 1, __ATOMIC_ACQUIRE))
		_mm_pause();
}

static void port_kept_leave(void)
{
	__atomic_store_n(&port_kept_lock, 0, __ATOMIC_RELEASE);
}

static int port_kept_over(struct port_kept_level const *k, BYTE const *from, BYTE const *to)
{
	return (from < k->bits + k->bytes && k->bits < to) ||
		(k->palette && from < (BYTE const *)(k->palette + 256) && (BYTE const *)k->palette < to);
}

/* an address as the list of spans has it */
static int32_t port_kept_place(void const *at)
{
	return (int32_t)((uint32_t)(uintptr_t)at ^ 0x80000000u);
}

/* a level just known into the list of spans (with the lock, or with no draw queued) */
static void port_kept_list(struct port_kept_level *k)
{
	unsigned n = port_kept_span_count;
	port_kept_spans.from[n] = port_kept_place(k->bits);
	port_kept_spans.to[n] = port_kept_place(k->bits + k->bytes);
	port_kept_spans.level[n++] = k;
	if (k->palette)
	{
		port_kept_spans.from[n] = port_kept_place(k->palette);
		port_kept_spans.to[n] = port_kept_place(k->palette + 256);
		port_kept_spans.level[n++] = k;
	}
	__atomic_store_n(&port_kept_span_count, n, __ATOMIC_RELEASE);
}

/* 1 when draws write some of the level's memory, or did lately (with the lock).
   The device's thread may count beats and write a range's AT between this
   look at the beats and the one at the range (it takes no lock for a range it
   knows): AT is then the later of the two, and that is lately too */
static int port_kept_is_written(struct port_kept_level const *k)
{
	unsigned long beats = __atomic_load_n(&port_kept_beats, __ATOMIC_ACQUIRE);
	unsigned i;
	for (i = 0; i < PORT_KEPT_WRITES; i++)
		if (port_kept_writes[i].from &&
			(long)(beats - __atomic_load_n(&port_kept_writes[i].at, __ATOMIC_RELAXED)) < (long)PORT_KEPT_WRITTEN &&
			port_kept_over(k, port_kept_writes[i].from, port_kept_writes[i].to))
			return 1;
	return 0;
}

/* the device's thread: the memory may have changed anywhere (the time
   leaves out 0 when it goes round, the mark of a level that is not
   compared yet) */
void port_pixel_kept_moved(void)
{
	__atomic_store_n(&port_kept_now, port_kept_now + 1 ? port_kept_now + 1 : 1, __ATOMIC_RELEASE);
	__atomic_store_n(&port_kept_beats, port_kept_beats + PORT_KEPT_MOVE, __ATOMIC_RELEASE);
}

/* the device's thread: a draw, a clear or a copy of its own comes */
void port_pixel_kept_beat(void)
{
	__atomic_store_n(&port_kept_beats, port_kept_beats + 1, __ATOMIC_RELEASE);
}

/* the device's thread: the memory of BYTES from BITS on may change, and no queued draw reads it any more */
void port_pixel_kept_changes(void const *bits, size_t bytes)
{
	int32_t from = port_kept_place(bits), to = port_kept_place((BYTE const *)bits + bytes);
	__m128i first = _mm_set1_epi32(from), last = _mm_set1_epi32(to);
	unsigned i, count = __atomic_load_n(&port_kept_span_count, __ATOMIC_ACQUIRE);
	/* (whole fours only: past COUNT a drawing thread may be adding one) */
	for (i = 0; i + 4 <= count; i += 4)
	{
		__m128i over = _mm_and_si128(_mm_cmpgt_epi32(_mm_load_si128((__m128i const *)&port_kept_spans.to[i]), first),
			_mm_cmpgt_epi32(last, _mm_load_si128((__m128i const *)&port_kept_spans.from[i])));
		int found = _mm_movemask_ps(_mm_castsi128_ps(over));
		for (; found; found &= found - 1)
			__atomic_store_n(&port_kept_spans.level[i + (unsigned)__builtin_ctz((unsigned)found)]->checked, 0, __ATOMIC_RELEASE);
	}
	for (; i < count; i++)
		if (from < port_kept_spans.to[i] && port_kept_spans.from[i] < to)
			__atomic_store_n(&port_kept_spans.level[i]->checked, 0, __ATOMIC_RELEASE);
}

/* the beats since a range was last written; the most there are for a free place */
static unsigned long port_kept_write_age(unsigned i)
{
	return port_kept_writes[i].from ? port_kept_beats - port_kept_writes[i].at : ~0ul;
}

/* the ranges no draw wrote for PORT_KEPT_WRITTEN beats, forgotten: left in the list
   until the beats have run over, one would count as written lately once more */
static void port_kept_writes_forget(void)
{
	unsigned i;
	for (i = 0; i < PORT_KEPT_WRITES; i++)
		if (port_kept_writes[i].from && port_kept_write_age(i) >= PORT_KEPT_WRITTEN)
		{
			port_kept_take();
			port_kept_writes[i].from = NULL;
			port_kept_leave();
		}
}

/* the device's thread: a draw, a clear or a copy about to be queued (or
   drawn) writes the memory of BYTES from BITS on */
void port_pixel_kept_written(void const *bits, size_t bytes)
{
	BYTE const *from = (BYTE const *)bits, *to;
	unsigned i, oldest = 0;
	if (!bits || !bytes || !port_kept_mode())
		return;
	to = from + bytes;
	/* (this thread alone changes the ranges) */
	for (i = 0; i < PORT_KEPT_WRITES; i++)
	{
		if (port_kept_writes[i].from && port_kept_writes[i].from <= from && to <= port_kept_writes[i].to)
		{
			/* known, and lately enough that no level over it is in use */
			if (port_kept_beats - port_kept_writes[i].at < PORT_KEPT_WRITTEN / 2)
			{
				__atomic_store_n(&port_kept_writes[i].at, port_kept_beats, __ATOMIC_RELAXED);
				return;
			}
			oldest = i;
			break;
		}
		if (port_kept_write_age(i) > port_kept_write_age(oldest))
			oldest = i;
	}
	port_kept_take();
	port_kept_writes[oldest].from = from;
	port_kept_writes[oldest].to = to;
	port_kept_writes[oldest].at = port_kept_beats;
	for (i = 0; i < PORT_KEPT_LEVELS; i++)
		if (port_kept_levels[i].hash && port_kept_over(&port_kept_levels[i], from, to))
			__atomic_store_n(&port_kept_levels[i].written, 1, __ATOMIC_RELEASE);
	port_kept_leave();
}

/* the device's thread, once a frame and at each wait for every draw: of
   the draws ever queued (QUEUED) DRAWN are drawn. When room was short, the
   levels no draw has read lately are put out of use, and their memory is
   given back once every draw queued before that is drawn. The table itself
   is made anew, without the levels given up, only when no draw is queued */
void port_pixel_kept_tidy(unsigned long queued, unsigned long drawn)
{
	static unsigned long looked, until;
	static int retiring;
	struct port_kept_level *copy;
	unsigned i, at, left = 0;
	port_kept_writes_forget();
	if (retiring && (long)(drawn - until) >= 0)
	{
		retiring = 0;
		for (i = 0; i < PORT_KEPT_LEVELS; i++)
		{
			struct port_kept_level *k = &port_kept_levels[i];
			if (!k->retired)
				continue;
			port_kept_take();
			port_kept_bytes -= k->room;
			port_kept_leave();
			free(k->memory);
			k->memory = NULL;
			k->texels = NULL;
			k->room = 0;
			k->times = k->changes = 0;
			k->checked = 0;
			__atomic_store_n(&k->retired, 0, __ATOMIC_RELEASE);
		}
	}
	/* when room was short, but not again at once */
	if (retiring || !__atomic_load_n(&port_kept_crowded, __ATOMIC_ACQUIRE) ||
		port_kept_beats - looked < 32 * PORT_KEPT_MOVE)
		return;
	looked = port_kept_beats;
	port_kept_crowded = 0;
	for (i = 0; i < PORT_KEPT_LEVELS; i++)
		if (port_kept_levels[i].texels && port_kept_beats - __atomic_load_n(&port_kept_levels[i].seen, __ATOMIC_RELAXED) > PORT_KEPT_UNREAD)
		{
			__atomic_store_n(&port_kept_levels[i].retired, 1, __ATOMIC_RELEASE);
			retiring = 1;
		}
	until = queued;
	/* the table anew: the levels read lately put into it one after another */
	if (queued != drawn || port_kept_count < PORT_KEPT_LEVELS / 2)
		return;
	copy = (struct port_kept_level *)malloc(sizeof(port_kept_levels));
	if (!copy)
		return;
	memcpy(copy, port_kept_levels, sizeof(port_kept_levels));
	memset(port_kept_levels, 0, sizeof(port_kept_levels));
	port_kept_span_count = 0;
	retiring = 0;
	for (i = 0; i < PORT_KEPT_LEVELS; i++)
	{
		if (!copy[i].hash)
			continue;
		if (port_kept_beats - copy[i].seen > PORT_KEPT_UNREAD)
		{
			port_kept_bytes -= copy[i].room;
			free(copy[i].memory);
			continue;
		}
		for (at = (unsigned)copy[i].hash % PORT_KEPT_LEVELS; port_kept_levels[at].hash; at = (at + 1) % PORT_KEPT_LEVELS)
			;
		port_kept_levels[at] = copy[i];
		port_kept_list(&port_kept_levels[at]);
		left++;
	}
	port_kept_count = left;
	free(copy);
}

void port_pixel_kept_report(FILE *out)
{
	fprintf(out, "raster notes, kept levels: known %u, million bytes %u, asked for %llu, found right at the time %llu, "
		"compared %llu, million bytes compared %llu, worked out %llu, changed %llu, left as draws write them %llu, "
		"left as read too seldom %llu, left for want of room %llu, left as they change %llu, "
		"left while another thread was at them %llu, stale %llu\n",
		port_kept_count, (unsigned)(port_kept_bytes / 1000000), port_kept_count_of(PORT_TOLD_ASKED),
		port_kept_count_of(PORT_TOLD_RIGHT), port_kept_count_of(PORT_TOLD_COMPARED),
		port_kept_count_of(PORT_TOLD_COMPARED_BYTES) / 1000000ull, port_kept_count_of(PORT_TOLD_WORKED_OUT),
		port_kept_count_of(PORT_TOLD_CHANGED), port_kept_count_of(PORT_TOLD_LEFT), port_kept_count_of(PORT_TOLD_LEFT_SELDOM),
		port_kept_count_of(PORT_TOLD_LEFT_NO_ROOM), port_kept_count_of(PORT_TOLD_LEFT_CHANGING),
		port_kept_count_of(PORT_TOLD_LEFT_BUSY), port_kept_count_of(PORT_TOLD_STALE));
}

static void port_kept_last_report(void)
{
	if (port_kept_count_of(PORT_TOLD_STALE) || (port_kept_count_of(PORT_TOLD_ASKED) && port_kept_mode() == 2))
		port_pixel_kept_report(stderr);
}

/* where a level's copy keeps its palette: after its BYTES, at the next whole
   colour (a small level's bytes can be an odd number) */
static size_t port_kept_palette_at(size_t bytes)
{
	return (bytes + 3) & ~(size_t)3;
}

/* the texels worked out from the bytes kept */
static void port_kept_work_out(struct port_kept_level *k)
{
	DWORD x, y;
	if (k->read == PORT_PLAN_READ_BLOCKS)
	{
		DWORD block_bytes = k->kind == PORT_TEXEL_DXT1 ? 8 : 16, across = (k->width + 3) / 4, down = (k->height + 3) / 4;
		for (y = 0; y < down; y++)
			for (x = 0; x < across; x++)
			{
				uint32_t __attribute__((aligned(16))) texels[16];
				uint32_t *to = k->texels + (size_t)(4 * y) * k->row + 4 * x;
				BYTE const *block = k->from + (size_t)y * k->pitch + (size_t)x * block_bytes;
				unsigned row;
				if (k->kind == PORT_TEXEL_DXT1)
					port_wide_block_texels(texels, block, PORT_TEXEL_DXT1, 0);
				else
					port_wide_block_texels(texels, block, k->kind, 0);
				for (row = 0; row < 4; row++)
					memcpy(to + (size_t)row * k->row, texels + 4 * row, 16);
			}
	}
	else
	{
		struct port_sampler s;
		DWORD bytes = port_wide_bytes(k->kind);
		memset(&s, 0, sizeof(s));
		s.palette = k->palette ? (void *)(k->from + port_kept_palette_at(k->bytes)) : NULL;
		for (y = 0; y < k->height; y++)
		{
			uint32_t *to = k->texels + (size_t)y * k->row;
			/* (the two coordinates' bits lie apart) */
			DWORD down = port_swizzle(0, y, k->width, k->height), across = 0, side = port_swizzle(k->width - 1, 0, k->width, k->height);
			for (x = 0; x < k->width; x++)
			{
				to[x] = port_wide_word(&s, k->kind, k->from + (size_t)(down | across) * bytes);
				across = (across - side) & side;
			}
		}
	}
	/* the first column again after the last, for a pixel between the two */
	for (y = 0; y < k->height; y++)
		k->texels[(size_t)y * k->row + k->width] = k->texels[(size_t)y * k->row];
	/* whether the level is one colour (port_plan_alike_of) */
	k->alike = 1;
	for (y = 0; y < k->height && k->alike; y++)
		for (x = 0; x < k->width; x++)
			if (k->texels[(size_t)y * k->row + x] != k->texels[0])
			{
				k->alike = 0;
				break;
			}
}

/* what a level is known by, into KEY; 0 for a kind that is not kept */
static int port_kept_key_of(struct port_plan_level const *l, struct port_kept_level *key)
{
	int const blocks = l->read == PORT_PLAN_READ_BLOCKS;
	unsigned long hash;
	key->bits = l->s.bits;
	key->palette = l->s.kind == PORT_TEXEL_P8 ? (DWORD const *)l->s.palette : NULL;
	key->width = l->s.width;
	key->height = l->s.height;
	key->pitch = blocks ? l->s.pitch : 0;
	key->kind = l->s.kind;
	key->read = l->read;
	key->bytes = blocks ? (size_t)key->pitch * ((key->height + 3) / 4) :
		(size_t)key->width * key->height * port_wide_bytes(key->kind);
	if ((!blocks && l->read != PORT_PLAN_READ_SWIZZLED) || key->width > 2048 || key->height > 2048 || !key->bytes ||
		(!blocks && ((key->width & (key->width - 1)) || (key->height & (key->height - 1)))))
		return 0;
	hash = (unsigned long)(((size_t)key->bits >> 4) * 2654435761u ^ (size_t)key->palette * 40503u ^ key->width * 65599u ^
		key->height * 257u ^ key->pitch * 31u ^ (unsigned)key->kind);
	hash ^= hash >> 15;
	key->hash = hash | 1ul << 31;   /* (never 0: a free place's) */
	return 1;
}

/* the level KEY in the table's free place K; 0 when another thread took the
   place meanwhile, or (CROWDED set too) the table holds its most */
static int port_kept_add(struct port_kept_level *k, struct port_kept_level const *key)
{
	int added = 0;
	port_kept_take();
	if (port_kept_count >= PORT_KEPT_LEVELS / 4 * 3)
		port_kept_crowded = 1;
	else if (!k->hash)
	{
		k->bits = key->bits;
		k->palette = key->palette;
		k->width = key->width;
		k->height = key->height;
		k->pitch = key->pitch;
		k->kind = key->kind;
		k->read = key->read;
		k->bytes = key->bytes;
		k->written = port_kept_is_written(k);
		port_kept_list(k);
		port_kept_count++;
		__atomic_store_n(&k->hash, key->hash, __ATOMIC_RELEASE);
		added = 1;
	}
	port_kept_leave();
	return added;
}

/* the level KEY in the table, put there when it is not known and ADD is set;
   NULL when it is not in it. (A quarter of the table is always free, so the
   search ends) */
static struct port_kept_level *port_kept_find(struct port_kept_level const *key, int add)
{
	unsigned at = (unsigned)key->hash % PORT_KEPT_LEVELS;
	for (;;)
	{
		struct port_kept_level *k = &port_kept_levels[at];
		unsigned long const held = __atomic_load_n(&k->hash, __ATOMIC_ACQUIRE);
		if (held == key->hash && k->bits == key->bits && k->palette == key->palette && k->width == key->width &&
			k->height == key->height && k->pitch == key->pitch && k->kind == key->kind && k->read == key->read)
			return k;
		if (held)
			at = (at + 1) % PORT_KEPT_LEVELS;
		else if (!add)
			return NULL;
		else if (port_kept_add(k, key))
			return k;
		else if (!__atomic_load_n(&k->hash, __ATOMIC_ACQUIRE))
			return NULL;   /* (no room: the place is still free) */
	}
}

/* the memory for a level worked out the first time: the texels (32 before the
   first and after the last are inside, for a load that starts or ends off a
   row), then the bytes and the palette. 0, or why the level is left */
static enum port_kept_told port_kept_room_for(struct port_kept_level *k)
{
	unsigned const row = (((k->width + 3) & ~3u) + 1 + 15) & ~15u;
	size_t const rows = (k->height + 3) & ~3u, kept = port_kept_palette_at(k->bytes) + (k->palette ? 1024 : 0);
	size_t const room = (rows * row + 64) * 4 + 64 + kept;
	int fits;
	if (k->times < PORT_KEPT_TIMES)
		return PORT_TOLD_LEFT_SELDOM;
	port_kept_take();
	fits = port_kept_bytes + room <= PORT_KEPT_BYTES;
	if (fits)
		port_kept_bytes += room;
	else
		port_kept_crowded = 1;
	port_kept_leave();
	if (!fits)
		return PORT_TOLD_LEFT_NO_ROOM;
	k->memory = calloc(1, room);
	if (!k->memory)
	{
		port_kept_take();
		port_kept_bytes -= room;
		port_kept_leave();
		k->times = 0;
		return PORT_TOLD_LEFT_NO_ROOM;
	}
	k->room = room;
	k->row = row;
	k->from = (BYTE *)k->memory + (room - kept);
	k->texels = (uint32_t *)(((size_t)k->memory + 63) & ~(size_t)63) + 32;
	return 0;
}

/* a level whose memory has other bytes than it was worked out from; RIGHT: with
   no wait since it was last compared, which only the check finds. 0, or why it
   is left: one that changes at more than every eighth time */
static enum port_kept_told port_kept_has_changed(struct port_kept_level *k, int right)
{
	port_kept_tell(PORT_TOLD_CHANGED, 1);
	if (right)
	{
		port_kept_tell(PORT_TOLD_STALE, 1);
		if (port_kept_count_of(PORT_TOLD_STALE) <= 5)
			fprintf(stderr, "raster kept levels: a level of %lu by %lu (kind %d) changed in the memory with no wait\n",
				(unsigned long)k->width, (unsigned long)k->height, k->kind);
	}
	if (++k->changes * 8 <= k->times + 64)
		return 0;
	__atomic_store_n(&k->checked, 0, __ATOMIC_RELEASE);
	return PORT_TOLD_LEFT_CHANGING;
}

/* the level K, this thread's alone meanwhile, brought up to the memory at the
   time NOW: compared, and worked out when it is new or has changed. 0, or why
   it is left */
static enum port_kept_told port_kept_bring(struct port_kept_level *k, unsigned long now)
{
	int const right = __atomic_load_n(&k->checked, __ATOMIC_ACQUIRE) == now;
	if (right && port_kept_mode() != 2)
		return 0;
	if (k->texels && memcmp(k->from, k->bits, k->bytes) == 0 &&
		(!k->palette || memcmp(k->from + port_kept_palette_at(k->bytes), k->palette, 1024) == 0))
	{
		port_kept_tell(PORT_TOLD_COMPARED, 1);
		port_kept_tell(PORT_TOLD_COMPARED_BYTES, k->bytes);
	}
	else
	{
		enum port_kept_told const left = k->texels ? port_kept_has_changed(k, right) : port_kept_room_for(k);
		if (left)
			return left;
		memcpy(k->from, k->bits, k->bytes);
		if (k->palette)
			memcpy(k->from + port_kept_palette_at(k->bytes), k->palette, 1024);
		port_kept_work_out(k);
		port_kept_tell(PORT_TOLD_WORKED_OUT, 1);
	}
	__atomic_store_n(&k->checked, now, __ATOMIC_RELEASE);
	return 0;
}

/* the draw's reads of L from here on: from the kept level K, or
   (port_kept_none) from the memory, which is counted under WHY */
static struct port_kept_level const *port_kept_give(struct port_plan_level const *l, struct port_kept_level const *k)
{
	__atomic_store_n(&((struct port_plan_level *)l)->kept, k, __ATOMIC_RELEASE);
	return k;
}

static struct port_kept_level const *port_kept_leave_to_memory(struct port_plan_level const *l, enum port_kept_told why)
{
	port_kept_tell(why, 1);
	return port_kept_give(l, port_kept_none);
}

/* the kept level of L, right for the draw L is of, and L's from here on;
   port_kept_none where the draw reads the memory; NULL where another
   thread is at work on it (then too, this time). In the draw's bands; or
   AHEAD, where the draw is set up: a level known, worked out and asked for
   lately alone, any other left for the bands to ask */
struct port_kept_level const *port_kept_ask(struct port_plan_level const *l, int ahead)
{
	unsigned long const now = __atomic_load_n(&port_kept_now, __ATOMIC_ACQUIRE);
	unsigned long const beats = __atomic_load_n(&port_kept_beats, __ATOMIC_ACQUIRE);
	struct port_kept_level key, *k;
	enum port_kept_told left;
	port_kept_tell(PORT_TOLD_ASKED, 1);
	if (!port_kept_mode() || !port_kept_key_of(l, &key))
		return port_kept_leave_to_memory(l, PORT_TOLD_LEFT);
	k = port_kept_find(&key, !ahead);
	if (!k)
		return ahead ? NULL : port_kept_leave_to_memory(l, PORT_TOLD_LEFT);
	/* (a band may have asked since this thread looked at the beats) */
	if (ahead && ((!__atomic_load_n(&k->checked, __ATOMIC_ACQUIRE) && !k->room) ||
		(long)(beats - __atomic_load_n(&k->seen, __ATOMIC_RELAXED)) >= (long)PORT_KEPT_AHEAD))
		return NULL;
	if (__atomic_load_n(&k->retired, __ATOMIC_ACQUIRE))
		return port_kept_leave_to_memory(l, PORT_TOLD_LEFT_NO_ROOM);
	if (__atomic_load_n(&k->written, __ATOMIC_ACQUIRE))
	{
		/* (looked at again now and then: memory drawn to long ago) */
		if (beats - __atomic_load_n(&k->seen, __ATOMIC_RELAXED) >= PORT_KEPT_UNREAD)
		{
			port_kept_take();
			__atomic_store_n(&k->seen, beats, __ATOMIC_RELAXED);
			__atomic_store_n(&k->checked, 0, __ATOMIC_RELEASE);
			__atomic_store_n(&k->written, port_kept_is_written(k), __ATOMIC_RELEASE);
			port_kept_leave();
		}
		return port_kept_leave_to_memory(l, PORT_TOLD_LEFT);
	}
	if (port_kept_mode() != 2 && __atomic_load_n(&k->checked, __ATOMIC_ACQUIRE) == now)
	{
		port_kept_tell(PORT_TOLD_RIGHT, 1);
		return port_kept_give(l, k);
	}
	if (__atomic_exchange_n(&k->busy, 1, __ATOMIC_ACQUIRE))
	{
		port_kept_tell(PORT_TOLD_LEFT_BUSY, 1);
		return NULL;
	}
	if (!k->times || beats - k->last >= PORT_KEPT_APART)
	{
		k->times++;
		k->last = beats;
	}
	if (!ahead)
		__atomic_store_n(&k->seen, beats, __ATOMIC_RELAXED);
	left = port_kept_bring(k, now);
	__atomic_store_n(&k->busy, 0, __ATOMIC_RELEASE);
	return left ? port_kept_leave_to_memory(l, left) : port_kept_give(l, k);
}

struct port_kept_level const *port_kept_of(struct port_plan_level const *l)
{
	return port_kept_ask(l, 0);
}

/* a plan just made: the kept levels its stages read */
void port_kept_ahead(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD u, level, levels, face;
	if (!port_kept_mode())
		return;
	for (u = 0; u < plan->used_count; u++)
	{
		struct port_plan_texture *t = &plan->textures[plan->used[u]];
		if (!t->fast && !t->cube_fast)
			continue;
		levels = state->samplers[plan->used[u]].mip_levels;
		if (levels > PORT_SAMPLER_LEVELS)
			levels = PORT_SAMPLER_LEVELS;
		if (t->fast)
			for (level = 0; level < levels; level++)
				port_kept_ask(&t->level[level], 1);
		else
			for (face = 0; face < 6; face++)
				for (level = 0; level < levels; level++)
					port_kept_ask(&t->faces[face][level], 1);
	}
}
