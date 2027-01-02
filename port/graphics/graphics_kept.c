/* port/graphics/graphics_kept.c: caches frequently read texture levels as
   rows of 32-bit texels for the software renderer. Drawing threads can
   share the decoded rows across bands and draws. The queue tells the
   cache when the source bytes may have changed.

   Start with port_kept_ask. It chooses a cached level or direct reads
   from memory for the draw. If another thread is checking the level,
   the caller reads memory for now and can ask again later. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_settings.h"
#include "graphics_plan.h"

/* A cached level keeps its source bytes, its palette if any, and the
   value of port_kept_epoch when they last matched memory. The game waits
   before writing a texture or advances the memory epoch (graphics_target.h).
   The queue (graphics_queue.c, graphics_queue_rows.c) reports three kinds
   of change.

   - port_pixel_kept_moved advances port_kept_epoch. The queue calls it
     after a wait for all draws, when it queues the copy of a presented
     frame, and when the memory epoch advances beyond its own draws,
     clears and copies. Every cached level needs a check against memory
     before reuse.
   - port_pixel_kept_changes clears checked on levels whose data or
     palette overlaps the given range. A wait for that range alone
     requires a check of just those levels.
   - port_pixel_kept_written marks ranges that draws, clears or copies
     write in queue order. Read overlapping levels directly from memory
     while those writes are recent.

   A check holds for all bands of a draw because the game waits before
   changing its textures. port_kept_ahead checks recently used levels at
   draw setup. port_plan_alike_of can check more levels during setup.
   Otherwise the first band to ask checks the level. Other bands read
   memory while it is busy and can try again later.

   Beats measure use. Each raster draw, queued clear or queued swizzled
   write adds one beat. Each advance of port_kept_epoch adds PORT_KEPT_MOVE.
   This counts repeated draws even on a loading screen with no waits.
   Beat counts alone never establish that a cached level still matches
   memory. Compare beat counts by subtraction because the counter wraps.

   Cache levels after repeated, sufficiently spaced reads, up to
   PORT_KEPT_BYTES in total. Bypass levels that change too often.
   port_pixel_kept_tidy frees unused levels once their readers finish.

   HALO2_PORT_PIXEL_KEPT defaults to 1. The value 0 bypasses the cache.
   The value "check" compares even a level marked current with memory, on
   its first use in each draw, and counts stale copies. port_kept_mode
   returns 1 by default, 0 for "0" and 2 for "check". */
#define PORT_KEPT_LEVELS 8192            /* a power of two; at most three quarters of them used */
#define PORT_KEPT_BYTES ((size_t)128 << 20)
#define PORT_KEPT_MOVE 256u              /* beats added when the epoch advances */
#define PORT_KEPT_APART 16u              /* reads so many beats apart count as two */
#define PORT_KEPT_TIMES 4                /* minimum counted reads before the first decode */
#define PORT_KEPT_READS_PER_CHANGE 8u
#define PORT_KEPT_FREE_CHANGES 8u        /* initial allowance before the read rate matters */
#define PORT_KEPT_AHEAD (64 * PORT_KEPT_MOVE)       /* age limit in beats for port_kept_ahead */
#define PORT_KEPT_WRITES 48              /* the ranges of memory draws write that are kept */
#define PORT_KEPT_SCAN_INTERVAL (32 * PORT_KEPT_MOVE)  /* minimum beats between retirement scans */
#define PORT_KEPT_UNREAD (256 * PORT_KEPT_MOVE)     /* may retire a level unseen for more than this many beats */
#define PORT_KEPT_WRITTEN (2048 * PORT_KEPT_MOVE)   /* age in beats at which a recorded write stops counting as recent */

struct port_kept_level const port_kept_nothing;
static struct port_kept_level port_kept_levels[PORT_KEPT_LEVELS];
/* The memory ranges of all known levels and of their palettes.
   port_pixel_kept_changes searches them at each wait for some memory: a
   hundred and more times a frame, and thousands while the game brings in
   a new part of a level. So the starts and the ends lie in arrays of
   their own and are compared four at a time. port_kept_place turns over
   the top bit of each address because the processor compares signed
   numbers. */
static struct __attribute__((aligned(16))) port_kept_spans
{
	int32_t from[2 * PORT_KEPT_LEVELS], to[2 * PORT_KEPT_LEVELS];
	struct port_kept_level *level[2 * PORT_KEPT_LEVELS];
} port_kept_spans;
static unsigned port_kept_span_count;
static size_t port_kept_bytes;                   /* bytes reserved for levels, including allocations in progress */
static unsigned port_kept_count;
static int port_kept_lock, port_kept_crowded;
static int port_kept_begun;                      /* a level or a written range has been kept */
static unsigned long port_kept_epoch = 1;          /* validity counter advanced by the device thread */
unsigned long port_kept_beats = PORT_KEPT_MOVE;   /* usage counter advanced by the same thread */
static struct port_kept_write
{
	BYTE const *from, *to;
	unsigned long at;
} port_kept_writes[PORT_KEPT_WRITES];
/* These counters record how the cache answers requests for texture levels.
   RIGHT counts copies accepted on the first epoch test. COMPARED counts
   matches. COMPARED_BYTES counts their source bytes, excluding palettes.
   WORKED_OUT counts decodes. CHANGED counts mismatches. STALE counts
   mismatches that check mode finds in copies still marked current.

   LEFT counts requests that bypass the cache because it is off, the level
   is ineligible, the lookup fails or a write overlaps the level.
   Separate counters cover too few reads, too little room, frequent changes
   and requests that find another thread checking the level. */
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
		got = port_graphics_check_mode(getenv("HALO2_PORT_PIXEL_KEPT"));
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
		(k->palette && from < (BYTE const *)(k->palette + PORT_PALETTE_ENTRIES) && (BYTE const *)k->palette < to);
}

/* an address as the list of spans has it */
static int32_t port_kept_place(void const *at)
{
	return (int32_t)((uint32_t)(uintptr_t)at ^ 0x80000000u);
}

/* Adds the new level's source range and any palette range to the list
   of spans. The caller must hold the lock or have no draws queued. */
static void port_kept_list(struct port_kept_level *k)
{
	unsigned n = port_kept_span_count;
	port_kept_spans.from[n] = port_kept_place(k->bits);
	port_kept_spans.to[n] = port_kept_place(k->bits + k->bytes);
	port_kept_spans.level[n++] = k;
	if (k->palette)
	{
		port_kept_spans.from[n] = port_kept_place(k->palette);
		port_kept_spans.to[n] = port_kept_place(k->palette + PORT_PALETTE_ENTRIES);
		port_kept_spans.level[n++] = k;
	}
	__atomic_store_n(&port_kept_span_count, n, __ATOMIC_RELEASE);
}

/* Tests under the lock whether a recent write overlaps the level or its palette.
   The device thread can refresh a known range without the lock after we read beats.
   Its signed age is then negative and still counts as recent. */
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

/* Makes every cached level require another check because memory may
   have changed anywhere. The device thread advances port_kept_epoch
   and adds PORT_KEPT_MOVE beats. The counter skips 0 when it wraps
   because 0 marks a level that still needs a check. */
void port_pixel_kept_moved(void)
{
	__typeof__(port_kept_epoch) const next = port_kept_epoch + 1;
	__atomic_store_n(&port_kept_epoch, next ? next : 1, __ATOMIC_RELEASE);
	__atomic_store_n(&port_kept_beats, port_kept_beats + PORT_KEPT_MOVE, __ATOMIC_RELEASE);
}

/* Returns 1 until a level or written range has been kept. The device thread
   asks while no drawing threads are running, so it can skip a full wait. */
int port_pixel_kept_none(void)
{
	return !port_kept_begun;
}

/* Count one draw, clear or copy on the device thread. */
void port_pixel_kept_beat(void)
{
	__atomic_store_n(&port_kept_beats, port_kept_beats + 1, __ATOMIC_RELEASE);
}

/* Clears the check on every level whose source or palette overlaps
   the bytes starting at bits. The device thread calls this when the
   range may change and no queued draw still reads it. */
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

/* Drop old writes before the beat counter wraps and makes them look recent again. */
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

/* Records a write so that reads of overlapping levels bypass the cache.
   The device thread calls this before it queues or performs a draw,
   clear or copy that writes bytes starting at bits. */
void port_pixel_kept_written(void const *bits, size_t bytes)
{
	BYTE const *from = (BYTE const *)bits, *to;
	unsigned i, kept_slot = 0;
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
			kept_slot = i;
			break;
		}
		if (port_kept_write_age(i) > port_kept_write_age(kept_slot))
			kept_slot = i;
	}
	port_kept_take();
	port_kept_begun = 1;
	port_kept_writes[kept_slot].from = from;
	port_kept_writes[kept_slot].to = to;
	port_kept_writes[kept_slot].at = port_kept_beats;
	for (i = 0; i < PORT_KEPT_LEVELS; i++)
		if (port_kept_levels[i].hash && port_kept_over(&port_kept_levels[i], from, to))
			__atomic_store_n(&port_kept_levels[i].written, 1, __ATOMIC_RELEASE);
	port_kept_leave();
}

/* Retires seldom-read texture levels when the cache runs short of space.
   The device thread calls it when it queues a frame copy, after a wait
   for all draws and periodically during drawing.
   Frees them once all draws queued at retirement have finished, using the
   device thread's cumulative counts. Rebuilds the table only when the queue is empty. */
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
			__atomic_store_n(&k->room, 0, __ATOMIC_RELAXED);
			k->times = k->changes = 0;
			__atomic_store_n(&k->checked, 0, __ATOMIC_RELEASE);
			__atomic_store_n(&k->retired, 0, __ATOMIC_RELEASE);
		}
	}
	/* when room was short, but not again at once */
	if (retiring || !__atomic_load_n(&port_kept_crowded, __ATOMIC_RELAXED) ||
		port_kept_beats - looked < PORT_KEPT_SCAN_INTERVAL)
		return;
	looked = port_kept_beats;
	__atomic_exchange_n(&port_kept_crowded, 0, __ATOMIC_ACQUIRE);
	for (i = 0; i < PORT_KEPT_LEVELS; i++)
		if (__atomic_load_n(&port_kept_levels[i].room, __ATOMIC_ACQUIRE) &&
			port_kept_beats - __atomic_load_n(&port_kept_levels[i].seen, __ATOMIC_RELAXED) > PORT_KEPT_UNREAD)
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
	unsigned count;
	size_t bytes;
	/* Workers can add levels and reserve memory while the device reports the queue. */
	port_kept_take();
	count = port_kept_count;
	bytes = port_kept_bytes;
	port_kept_leave();
	fprintf(out, "raster notes, kept levels: known %u, million bytes %u, asked for %llu, found right at the time %llu, "
		"compared %llu, million bytes compared %llu, worked out %llu, changed %llu, left as draws write them %llu, "
		"left as read too seldom %llu, left for want of room %llu, left as they change %llu, "
		"left while another thread was at them %llu, stale %llu\n",
		count, (unsigned)(bytes / 1000000), port_kept_count_of(PORT_TOLD_ASKED),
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

/* Number of bytes to reserve, compare and copy for a palette. */
static inline __attribute__((always_inline)) size_t port_kept_palette_bytes(struct port_kept_level const *k)
{
	return PORT_PALETTE_ENTRIES * sizeof(*k->palette);
}

/* where a level's copy keeps its palette: after its BYTES, at the next whole
   color (a small level's bytes can be an odd number) */
static size_t port_kept_palette_at(size_t bytes)
{
	return (bytes + 3) & ~(size_t)3;
}

/* Decodes the kept source bytes into the level's rows of 32-bit texels.
   Repeats each row's first texel after its last. Sets alike to 1 when
   every texel of the level is the same, else to 0. */
static void port_kept_work_out(struct port_kept_level *k)
{
	DWORD x, y;
	if (k->read == PORT_PLAN_READ_BLOCKS)
	{
		DWORD block_bytes = port_wide_block_bytes(k->kind), across = (k->width + 3) / 4, down = (k->height + 3) / 4;
		for (y = 0; y < down; y++)
			for (x = 0; x < across; x++)
			{
				uint32_t __attribute__((aligned(16))) texels[16];
				uint32_t *to = k->texels + (size_t)(4 * y) * k->row + 4 * x;
				BYTE const *block = k->from + (size_t)y * k->pitch + (size_t)x * block_bytes;
				unsigned row;
				/* Keep the two block sizes constant when the decoder is inlined.
				   A variable size can cost a memcpy call per block. */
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
			/* down holds the row bits. Swizzling the last column gives
			   a mask of all the column bits, so (across - side) & side
			   advances one column without changing the row. */
			DWORD down = port_swizzle(0, y, k->width, k->height), across = 0,
				side = port_swizzle(k->width - 1, 0, k->width, k->height);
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
	/* whether the level is one color (port_plan_alike_of) */
	k->alike = 1;
	for (y = 0; y < k->height && k->alike; y++)
		for (x = 0; x < k->width; x++)
			if (k->texels[(size_t)y * k->row + x] != k->texels[0])
			{
				k->alike = 0;
				break;
			}
}

/* Builds the lookup key for a texture level. Returns 1 if the cache can
   keep the level. Returns 0 if it is neither in blocks nor swizzled,
   has no bytes, has a side of more than 2048 texels, or is swizzled
   with a side that is not a power of two. On failure the function
   leaves key->hash untouched. The caller must ignore the key. */
static int port_kept_key_of(struct port_plan_level const *l, struct port_kept_level *key)
{
	int const blocks = l->read == PORT_PLAN_READ_BLOCKS;
	unsigned long hash;
	key->bits = l->s.bits;
	key->palette = l->s.kind == PORT_TEXEL_P8 ? (DWORD const *)l->s.palette : NULL;
	key->width = l->s.width;
	key->height = l->s.height;
	key->pitch = blocks ? l->s.pitch : 0;
	key->kind = port_wide_kind(l->s.kind);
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

/* Insert key into slot k under the cache lock. Return 1 on success.
   Return 0 if another thread takes the slot first or the table reaches
   its limit. At the limit, also set port_kept_crowded. */
static int port_kept_add(struct port_kept_level *k, struct port_kept_level const *key)
{
	int added = 0;
	port_kept_take();
	if (port_kept_count >= PORT_KEPT_LEVELS / 4 * 3)
		__atomic_store_n(&port_kept_crowded, 1, __ATOMIC_RELEASE);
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
		port_kept_begun = 1;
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

#define PORT_KEPT_PAD_TEXELS 32        /* at each end */
#define PORT_KEPT_ALIGN_BYTES 64

/* Allocate storage for the first decode once the level has enough reads
   and the cache has room. Return 0 on success or the reason to read
   memory directly. The decoded texels come first, followed by the source
   bytes and any palette. Leave space for 32 texels at each end so a load
   can start before the first row or end after the last. */
static enum port_kept_told port_kept_room_for(struct port_kept_level *k)
{
	unsigned const row = (((k->width + 3) & ~3u) + 1 + 15) & ~15u;
	size_t const rows = (k->height + 3) & ~3u;
	size_t const kept = port_kept_palette_at(k->bytes) + (k->palette ? port_kept_palette_bytes(k) : 0);
	size_t const texels = rows * row + 2 * PORT_KEPT_PAD_TEXELS;
	size_t const room = texels * sizeof(*k->texels) + PORT_KEPT_ALIGN_BYTES + kept;
	size_t const mask = PORT_KEPT_ALIGN_BYTES - 1;
	int fits;
	if (k->times < PORT_KEPT_TIMES)
		return PORT_TOLD_LEFT_SELDOM;
	port_kept_take();
	fits = port_kept_bytes + room <= PORT_KEPT_BYTES;
	if (fits)
		port_kept_bytes += room;
	else
		__atomic_store_n(&port_kept_crowded, 1, __ATOMIC_RELEASE);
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
	k->row = row;
	k->from = (BYTE *)k->memory + (room - kept);
	k->texels = (uint32_t *)(((size_t)k->memory + mask) & ~mask) + PORT_KEPT_PAD_TEXELS;
	/* A scan that sees the allocation must also see the read that earned it. */
	__atomic_store_n(&k->room, room, __ATOMIC_RELEASE);
	return 0;
}

static int port_kept_changing(struct port_kept_level const *k)
{
	return k->changes > PORT_KEPT_FREE_CHANGES + k->times / PORT_KEPT_READS_PER_CHANGE;
}

/* Decides whether a changed level changes too often to keep in the cache.
   Returns 0 to decode it again or PORT_TOLD_LEFT_CHANGING to read memory directly.
   If marked_current is set, check mode caught a stale copy still marked current. */
static enum port_kept_told port_kept_record_change(struct port_kept_level *k, int marked_current)
{
	port_kept_tell(PORT_TOLD_CHANGED, 1);
	if (marked_current)
	{
		port_kept_tell(PORT_TOLD_STALE, 1);
		if (port_kept_count_of(PORT_TOLD_STALE) <= 5)
			fprintf(stderr, "raster kept levels: a level of %lu by %lu (kind %d) changed in the memory with no wait\n",
				(unsigned long)k->width, (unsigned long)k->height, k->kind);
	}
	k->changes++;
	if (!port_kept_changing(k))
		return 0;
	__atomic_store_n(&k->checked, 0, __ATOMIC_RELEASE);
	return PORT_TOLD_LEFT_CHANGING;
}

/* Checks the cached level against memory for the given epoch.
   Decodes the level if it is new or has changed and the cache can keep it.
   The caller must hold the level's busy flag to exclude other checks.
   Bands that already have the cached level can still read its texels.
   Returns 0 when the cached texels are ready to use. Otherwise returns
   the reason to read memory directly. */
static enum port_kept_told port_kept_bring(struct port_kept_level *k, unsigned long epoch)
{
	int const marked_current = __atomic_load_n(&k->checked, __ATOMIC_ACQUIRE) == epoch;
	if (marked_current && port_kept_mode() != 2)
		return 0;
	if (k->texels && memcmp(k->from, k->bits, k->bytes) == 0 &&
		(!k->palette || memcmp(k->from + port_kept_palette_at(k->bytes), k->palette, port_kept_palette_bytes(k)) == 0))
	{
		port_kept_tell(PORT_TOLD_COMPARED, 1);
		port_kept_tell(PORT_TOLD_COMPARED_BYTES, k->bytes);
	}
	else
	{
		enum port_kept_told const left = k->texels ? port_kept_record_change(k, marked_current) : port_kept_room_for(k);
		if (left)
			return left;
		memcpy(k->from, k->bits, k->bytes);
		if (k->palette)
			memcpy(k->from + port_kept_palette_at(k->bytes), k->palette, port_kept_palette_bytes(k));
		port_kept_work_out(k);
		port_kept_tell(PORT_TOLD_WORKED_OUT, 1);
	}
	__atomic_store_n(&k->checked, epoch, __ATOMIC_RELEASE);
	return 0;
}

/* Publishes the source of this texture level to the bands for the rest of
   the draw. They use the cached level k or read memory directly if k is port_kept_none. */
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

/* Choose how the draw reads level l. Return a cached level to use its
   texels or port_kept_none to read memory directly. Store either choice
   in l->kept for the rest of the draw.
   Return NULL to leave the choice open. At draw setup, ahead limits
   the work to known, recently used levels. A band that finds another
   thread checking the level gets NULL and reads memory for this request. */
struct port_kept_level const *port_kept_ask(struct port_plan_level const *l, int ahead)
{
	unsigned long const epoch = __atomic_load_n(&port_kept_epoch, __ATOMIC_ACQUIRE);
	unsigned long const beats = __atomic_load_n(&port_kept_beats, __ATOMIC_ACQUIRE);
	struct port_kept_level key, *k;
	enum port_kept_told left;
	port_kept_tell(PORT_TOLD_ASKED, 1);
	if (!port_kept_mode() || !port_kept_key_of(l, &key))
		return port_kept_leave_to_memory(l, PORT_TOLD_LEFT);
	k = port_kept_find(&key, !ahead);
	if (!k)
		return ahead ? NULL : port_kept_leave_to_memory(l, PORT_TOLD_LEFT);
	/* Setup can see a band allocating the level. Room is only a hint to try
	   it here. The checked epoch and busy flag below protect the texels.
	   Compare ages as signed numbers because a band can update seen
	   after setup reads beats. */
	if (ahead && ((!__atomic_load_n(&k->checked, __ATOMIC_ACQUIRE) && !__atomic_load_n(&k->room, __ATOMIC_RELAXED)) ||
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
	if (port_kept_mode() != 2 && __atomic_load_n(&k->checked, __ATOMIC_ACQUIRE) == epoch)
	{
		port_kept_tell(PORT_TOLD_RIGHT, 1);
		return port_kept_give(l, k);
	}
	if (__atomic_exchange_n(&k->busy, 1, __ATOMIC_ACQUIRE))
	{
		port_kept_tell(PORT_TOLD_LEFT_BUSY, 1);
		return NULL;
	}
	/* The saved bytes stopped tracking memory. Let the level age out even if draws continue. */
	if (port_kept_changing(k))
	{
		__atomic_store_n(&k->busy, 0, __ATOMIC_RELEASE);
		return port_kept_leave_to_memory(l, PORT_TOLD_LEFT_CHANGING);
	}
	if (!k->times || beats - k->last >= PORT_KEPT_APART)
	{
		k->times++;
		k->last = beats;
	}
	if (!ahead)
		__atomic_store_n(&k->seen, beats, __ATOMIC_RELAXED);
	left = port_kept_bring(k, epoch);
	__atomic_store_n(&k->busy, 0, __ATOMIC_RELEASE);
	return left ? port_kept_leave_to_memory(l, left) : port_kept_give(l, k);
}

struct port_kept_level const *port_kept_of(struct port_plan_level const *l)
{
	return port_kept_ask(l, 0);
}

/* Check recently used levels in the new draw plan before the bands
   start drawing. Visit the levels of each fast texture reader and all
   six faces of a fast cube map reader. A NULL choice stays open for
   port_plan_alike_of or the bands. */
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
