/* port/graphics/graphics_queue.h: the software drawing queue and the
   threads that draw from it. Shared by these files:

     graphics_queue.c     the device thread queues draws and waits for them;
                          graphics_queue_internal.h names its other files
     graphics_bands.c     drawing the queue one band of rows at a time
     graphics_meets.c     which earlier draws a draw must wait for because
                          they share memory
     graphics_threads.c   starting, waking and putting drawing threads to sleep
     graphics_census.c    counting draws by shape and measuring their cost

   Start at struct port_raster_queued. It is one place in the queue, also
   called a slot, and holds a draw, a clear or a copy with all it needs until
   it is drawn. struct port_pipe_draw is what the threads add to it while the
   draw is in flight. */

#ifndef PORT_GRAPHICS_QUEUE_H
#define PORT_GRAPHICS_QUEUE_H

#include <fenv.h>
#include <pthread.h>
#include "graphics_stages.h"

#define PORT_RASTER_QUEUE_DRAWS 256   /* the queue's places */
#define PORT_PIPE_DRAWS 128           /* the most draws in flight: graphics_plan.h's PORT_PLAN_POOL */
#define PORT_PIPE_THREADS_AT_MOST 32

/* Both drawing checks use this value when a write may change the bytes being hashed. */
#define PORT_STAGE_HASH_SKIPPED 1ull

/* what a place in the queue holds */
enum port_queued_kind
{
	PORT_QUEUED_DRAW,
	PORT_QUEUED_CLEAR,        /* the mask's bits of each pixel of the rectangle set to CLEAR_COLOR's */
	PORT_QUEUED_COPY,         /* the rectangle's rows copied out to ROWS, one after the other */
	PORT_QUEUED_UNSWIZZLE,    /* a swizzled target's pixels put into rows, at ROWS */
	PORT_QUEUED_SWIZZLE       /* and back into the swizzled order */
};

/* ---- a queued draw's triangles (graphics_queue_triangles.c) ---- */

struct port_queued_triangles
{
	struct port_band_triangles band_list;   /* what the bands read, all of it in MEMORY */
	unsigned used;                          /* its vertices */
	BYTE *memory;                           /* as malloc gave it */
	size_t room;                            /* its bytes from the first cache line's start on */
};

/* port_queued_triangles_put replaces the list in Q. Pass the maximum combined
   triangle count in MOST to reserve space for more corner indices. Pass 0
   if no other draw can join this one.
   port_queued_triangles_add appends a small draw. The caller must keep the
   combined count within MOST. Each draw that joins has at most 32 triangles.
   Both calls return 1 on success and 0 if allocation fails. An append also
   returns 0 if growing the buffer would exceed PORT_QUEUED_MOST.
   A failed append leaves the original list intact. */
int port_queued_triangles_put(struct port_queued_triangles *q, struct port_triangle_list const *list, unsigned most);
int port_queued_triangles_add(struct port_queued_triangles *q, struct port_triangle_list const *list);
void port_queued_triangles_free(struct port_queued_triangles *q);
/* Gives PIECE the triangles of LIST from triangle FROM on, as many as fit into a small memory of their own: piece->count
   says how many. It asks the host for no memory, so it cannot fail. The next call writes over them */
void port_triangles_piece(struct port_band_triangles *piece, struct port_triangle_list const *list, unsigned from);

/* Current and peak capacity in bytes of the queue slots' triangle buffers
   and the device thread's buffer for immediate draws. The opening comment
   in graphics_queue_triangles.c explains the two limits. */
extern unsigned long port_queued_bytes, port_queued_bytes_most;
#define PORT_QUEUED_KEPT (128u << 20)
#define PORT_QUEUED_MOST (256u << 20)
/* every place's memory but this one's given back, once the queue is drawn (graphics_queue.c) */
void port_raster_lists_empty(struct port_queued_triangles const *but);

/* ---- a place in the queue ---- */

struct port_raster_queued
{
	enum port_queued_kind kind;
	struct port_target target;
	struct port_queued_triangles triangles;   /* none for a clear or a copy */
	DWORD x0, y0, x1, y1, mask;
	int pixel_on;
	/* (at the start of a cache line, for port_raster_state_keep) */
	struct port_pixel_state pixel __attribute__((aligned(64)));
	/* what else a draw can depend on, as it was when the draw was queued: the
	   processor's rounding, the fog's color, the stipple pattern, and the
	   numbers of texture mode 6 where a stage is of that mode */
	fenv_t environment;
	unsigned int sse_control;
	unsigned short x87_control;   /* the x87 control word, synthesized on other hosts */
	DWORD fog_word;
	struct port_raster_holes holes;
	DWORD push[PORT_TEXTURE_STAGES][4];
	DWORD clear_color;
	BYTE *rows;
	/* The visibility test's serial number for a count to come, or 0 otherwise. */
	unsigned long visibility;
	/* When ANSWERED is set, the device thread waits for this draw and
	   returns its pixel count from PIXELS. Otherwise the count goes into
	   port_raster_queue_written. */
	int answered;
	unsigned long pixels;
	/* HALO2_PORT_RASTER_QUEUE=check hashes each stage's texture and palette
	   at queue time. Zero means no texture. PORT_STAGE_HASH_SKIPPED
	   means an earlier queued draw may change the texture or palette. */
	unsigned long long hashes[PORT_TEXTURE_STAGES];
};

/* Draw N occupies slot N modulo PORT_RASTER_QUEUE_DRAWS. The queue runs
   from drawn_count up to but excluding queued_count.
   Only the device thread advances queued_count. Drawing threads and a
   waiting helper advance drawn_count in order under the lock. Use an acquire load
   to read another thread's count without the lock. */
extern struct port_raster_queued port_raster_queue[PORT_RASTER_QUEUE_DRAWS];
extern unsigned long port_raster_queued_count, port_raster_drawn_count;
extern pthread_mutex_t port_raster_queue_lock;

extern int port_raster_queue_notes;             /* HALO2_PORT_RASTER_QUEUE=notes or check */
extern unsigned long port_raster_queue_written; /* the drawn draws' pixels not yet counted (the lock held) */

/* a draw's state out of its place into a band's own copy */
void port_raster_state_take(struct port_pixel_state *to, struct port_pixel_state const *from);
/* Checks whether a draw's stage data or fog color changed while it waited
   in the queue. Runs at handover with HALO2_PORT_RASTER_QUEUE=check.
   For a draw with pixel state, the check releases the thread's hold on
   the fog color before reading the current color. */
void port_raster_queue_checks(struct port_raster_queued const *q, unsigned long number);
/* The stage hash or one of the special values in port_pipe_draw.hashes. */
unsigned long long port_pipe_stage_hash(struct port_raster_queued const *q, unsigned stage);
/* a visibility test's draw is done, with so many pixels (the lock held) */
void port_raster_visibility_done(unsigned long pixels);
/* the threads that sleep until a draw is done, called (the lock held) */
void port_raster_drawn_told(void);

/* ---- a draw in flight ----

   A draw is in flight from its setup (port_pipe_prepare in graphics_bands.c)
   until it is counted done. Setup finds its plan, its bands and the memory
   it reads and writes. */

/* These ranges tell the queue which draws must wait for one another.
   Writes describe the layout of the target and depth buffer. Reads
   include textures and palettes. A frame copy counts its source as a
   write. A depth buffer used only for tests stays with the writes so
   the queue knows its layout. Copies between swizzled pixels and rows
   describe the layout on both sides. */
enum port_range_kind
{
	PORT_RANGE_READ, PORT_RANGE_TARGET, PORT_RANGE_DEPTH, PORT_RANGE_CLEAR_OR_COPY,
	PORT_RANGE_SWIZZLED   /* a swizzled target's own memory, each band the pixels of its rows */
};
struct port_pipe_range
{
	BYTE const *from, *to;
	DWORD pitch, width, height, format;
	enum port_range_kind kind;
	int swizzled;       /* a swizzled texture or target, including the target's row copy */
	/* A read made band by band in the layout given here, as a write is.
	   If both BANDED and SOURCED are zero, any band may read any part of it. */
	int banded;
	/* a stage's read whose rows are known for each band: the stage's number
	   plus one (the draw's SOURCES has them: port_pipe_sources) */
	int sourced;
	/* a depth buffer the draw tests but never stores a word in: read only,
	   though kept with the writes for its layout */
	int tested_only;
};

/* each band's counts on cache lines of their own: a count goes up at every
   pixel, and two threads would take a shared line from each other */
struct port_raster_counts
{
	struct port_pixel_counts c;
} __attribute__((aligned(64)));

struct port_pipe_draw
{
	/* Setup publishes NUMBER + 1 in PREPARED once the draw is ready.
	   The queue lock keeps this slot from retiring during range comparisons. */
	unsigned long number, prepared;
	int empty;       /* the rectangle is empty after clipping to the target */
	struct port_raster_queued *q;
	struct port_pixel_plan *plan;
	struct port_raster_corners *list;     /* the draw's list of its triangles' corners, or none */
	struct port_raster_corners *memory;   /* the place's list memory, kept from draw to draw */
	size_t room;                          /* its bytes */
	DWORD x1, y1;    /* the rectangle's end within the target */
	unsigned long long bands;   /* one bit per band assigned to this draw */
	int remaining;              /* how many of those bands have yet to finish */
	/* DONE means all bands have finished. BLOCKED counts earlier draws
	   this draw must wait for in full. FOLLOWERS has one bit per slot
	   holding a later draw that waits for this one.
	   Setup clears all three while it owns the slot. Once setup makes
	   the draw available, the queue lock protects changes to all three.
	   port_pipe_next also reads BLOCKED without the lock. */
	int done, blocked;
	unsigned long long followers[PORT_PIPE_DRAWS / 64];
	struct port_pipe_range writes[2], reads[2 * PORT_TEXTURE_STAGES];
	unsigned write_count, read_count;
	/* for port_pipe_apart: the ends of all it reads and of all it writes,
	   and a number that two draws share only when they write the same
	   memory laid out alike, no write of theirs over another (0: none) */
	BYTE const *read_from, *read_to, *write_from, *write_to;
	unsigned long same_writes;
	/* For a read with SOURCED set, sources[stage][band] marks the bands
	   whose rows this band may read through that stage. */
	unsigned long long sources[PORT_TEXTURE_STAGES][PORT_RASTER_BANDS];
	/* When WAITS is set, band B waits for the other bands in needs[B]
	   to finish all draws before UNTIL (port_pipe_behind). */
	unsigned long long needs[PORT_RASTER_BANDS];
	unsigned long until;
	int waits;
	/* HALO2_PORT_RASTER_PIPE=check hashes each stage when the draw has
	   finished waiting. Zero means nothing to check. PORT_STAGE_HASH_SKIPPED
	   means the texture or palette overlaps this draw's target or depth buffer. */
	unsigned long long hashes[PORT_TEXTURE_STAGES];
	/* the triangles weighed through 1/w, and with the census the processor
	   time spent on the draw so far, in ns */
	unsigned long weighed;
	unsigned long long spent __attribute__((aligned(8)));
	unsigned long written[PORT_RASTER_BANDS];
	struct port_raster_counts counts[PORT_RASTER_BANDS];
};

/* ---- graphics_bands.c ---- */

extern unsigned port_pipe_band_count;
extern int port_pipe_check;   /* HALO2_PORT_RASTER_PIPE=check */

/* the bands made ready for THREADS threads, before the first of them starts */
void port_pipe_bands_start(unsigned threads);
/* Release the corner lists after draining the queue. */
void port_pipe_lists_empty(void);
/* Returns 1 when there is work that no thread has taken: an open band, or a
   draw to hand over or to set up. Returns 0 otherwise. */
int port_pipe_work_waits(void);
/* Hands ready draws to the bands, then looks for an open band starting
   at FROM. It draws up to LIMIT draws there (0 for no limit). It stops
   drawing when all draws before *FIRST finish. NULL means no cutoff.
   Returns the number handed out before looking for a band plus the
   number drawn. It also hands out work between draws without counting it.
   If it hands out nothing and finds no open band, it tries to prepare
   queued draws and returns the number prepared. Zero means this thread
   did no work.
   The draw's rounding, fog color, texture mode 6 values and stipple
   pattern may remain on this thread. See port_pipe_wait. */
unsigned port_pipe_work(unsigned from, unsigned limit, unsigned long const *first);
/* Makes NUMBER the number of the next draw to set up and to hand over. It is
   for a test, before the drawing threads start (port_raster_number_from). */
void port_pipe_number_from(unsigned long number);
/* the lines of the queue's notes about the bands */
void port_pipe_note(void);

/* whether the draws before *FIRST are done (NULL: no such end to a thread's
   work) */
static inline int port_pipe_reached(unsigned long const *first)
{
	return first && (long)(__atomic_load_n(&port_raster_drawn_count, __ATOMIC_SEQ_CST) - *first) >= 0;
}

/* ---- graphics_meets.c ---- */

/* Fill D's read and write ranges, then give it the preceding draw's
   SAME_WRITES number if their writes match. Overlapping writes within D
   leave the number at zero. BEFORE may be NULL. */
void port_pipe_ranges_of(struct port_pipe_draw *d);
void port_pipe_same_writes(struct port_pipe_draw *d, struct port_pipe_draw const *before);

/* Must N wait for all of the earlier draw M? Returns 1 for conflicting
   write layouts, 2 if M reads what N writes, 3 if N reads what M writes,
   or 0 otherwise. With NEEDS supplied and *PASSES initially 0, a return
   of 0 with *PASSES set means needs[band] names the bands of M to wait for. */
int port_pipe_meets(struct port_pipe_draw const *n, struct port_pipe_draw const *m,
	unsigned long long *needs, int *passes);
/* Whether a draw may wait for individual bands of an earlier draw. */
int port_pipe_passes(void);
/* A quick test. A nonzero result rules out both kinds of wait. */
int port_pipe_apart(struct port_pipe_draw const *n, struct port_pipe_draw const *m);

/* ---- graphics_threads.c ---- */

extern unsigned port_pipe_threads;   /* the drawing threads started; 0 until the queue first asks for them */

/* Start the drawing threads. Returns 1 if at least one starts, 0 otherwise. */
int port_pipe_start(void);
/* Count the processors whose pace is at least half that of the fastest. */
long port_raster_fast_ones(long const *pace, long count);
/* Wakes idle workers for PIECES new pieces of work. Each worker already
   looking for work reduces the number to wake by one. */
void port_pipe_call(unsigned pieces);
/* Wakes one idle worker if work remains and nobody is looking for it. */
void port_pipe_call_on(void);
/* The device thread helps draw until all draws before FIRST finish. */
void port_pipe_wait(unsigned long first);
/* With the queue lock held, wake the device thread if its wait is over. */
void port_pipe_device_told(void);
/* Adjusts how many drawing threads run when the queue hands draw NUMBER
   to its bands. The setting and the time since the last check determine
   when to reconsider the count. */
void port_pipe_follow_look(unsigned long number);
void port_threads_note(void);

/* the host's steady clock, and the calling thread's processor time, in ns */
unsigned long long port_steady_ns(void);
unsigned long long port_thread_ns(void);

/* ---- graphics_census.c ---- */

int port_census_on(void);
/* a completed draw, with the number of pixels that pass its tests and its counts */
void port_census_draw(struct port_pipe_draw const *d, unsigned long written, struct port_pixel_counts const *counts);

#endif
