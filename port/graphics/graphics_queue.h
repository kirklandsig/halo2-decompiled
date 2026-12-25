/* port/graphics/graphics_queue.h: what the files of the software drawing's
   queue share with each other and with no one else:

     graphics_queue.c     draws, clears and copies put into the queue by the
                          device's thread, and that thread's waits
     graphics_bands.c     the queued draws drawn, band by band
     graphics_meets.c     which memory a draw reads and writes, and which
                          earlier draws it has to wait for
     graphics_threads.c   the threads that draw: how many, asleep or called
     graphics_census.c    the draws counted by their shape, for measuring */

#ifndef PORT_GRAPHICS_QUEUE_H
#define PORT_GRAPHICS_QUEUE_H

#include <fenv.h>
#include <pthread.h>
#include "graphics_stages.h"

#define PORT_RASTER_QUEUE_DRAWS 256   /* the queue's places */
#define PORT_PIPE_DRAWS 128           /* the most draws in flight: graphics_plan.h's PORT_PLAN_POOL */
#define PORT_PIPE_THREADS_AT_MOST 32

/* ---- one place in the queue ---- */

enum port_queued_kind
{
	PORT_QUEUED_DRAW,
	PORT_QUEUED_CLEAR,        /* the mask's bits of each pixel of the rectangle set to CLEAR_COLOR's */
	PORT_QUEUED_COPY,         /* the rectangle's rows copied out to ROWS, one after the other */
	PORT_QUEUED_UNSWIZZLE,    /* a swizzled target's pixels put into rows, at ROWS */
	PORT_QUEUED_SWIZZLE       /* and back into the swizzled order */
};

struct port_raster_queued
{
	enum port_queued_kind kind;
	struct port_target target;
	struct port_triangle *triangles;
	unsigned count, room;
	DWORD x0, y0, x1, y1, mask;
	int pixel_on;
	/* (at the start of a cache line, for port_raster_state_keep) */
	struct port_pixel_state pixel __attribute__((aligned(64)));
	/* what else a draw can depend on, as it was when the draw was queued: the
	   processor's rounding, the fog's colour, the stipple pattern, and the
	   numbers of texture mode 6 where a stage is of that mode */
	fenv_t environment;
	unsigned int sse_control;
	unsigned short x87_control;   /* ENVIRONMENT's control word */
	DWORD fog_word;
	struct port_raster_holes holes;
	DWORD push[PORT_TEXTURE_STAGES][4];
	DWORD clear_color;
	BYTE *rows;
	/* the visibility test the draw's pixels are counted for
	   (port_visibility_serial when it was queued; 0 none) */
	unsigned long visibility;
	/* the device's thread waits for this draw and answers its pixels itself:
	   they are left in PIXELS */
	int answered;
	unsigned long pixels;
	/* with HALO2_PORT_RASTER_QUEUE=check: each stage's texture and palette
	   bytes hashed when the draw was queued */
	unsigned long long hashes[PORT_TEXTURE_STAGES];
};

/* the draws queued and drawn so far. Draw N is in place N modulo
   PORT_RASTER_QUEUE_DRAWS; the queue holds those from drawn to queued. The
   device's thread alone moves the first on, and the second moves with the
   queue's lock held; both are read without it */
extern struct port_raster_queued port_raster_queue[PORT_RASTER_QUEUE_DRAWS];
extern unsigned long port_raster_queued_count, port_raster_drawn_count;
extern pthread_mutex_t port_raster_queue_lock;

extern int port_raster_queue_notes;             /* HALO2_PORT_RASTER_QUEUE=notes or check */
extern unsigned long port_raster_queue_written; /* the drawn draws' pixels not yet counted (the lock held) */

/* a draw's state out of its place into a band's own copy */
void port_raster_state_take(struct port_pixel_state *to, struct port_pixel_state const *from);
/* the check of a draw as it is handed over (HALO2_PORT_RASTER_QUEUE=check) */
void port_raster_queue_checks(struct port_raster_queued const *q, unsigned long number);
/* the bytes a stage reads, hashed: 0 for a stage that is off */
unsigned long long port_raster_stage_hash(struct port_pixel_state const *pixel, unsigned stage);
/* a visibility test's draw is done, with so many pixels (the lock held) */
void port_raster_visibility_done(unsigned long pixels);
/* the threads that sleep until a draw is done, called (the lock held) */
void port_raster_drawn_told(void);

/* ---- a draw in flight ---- */

/* memory a draw writes (its target, its depth buffer) or reads (a stage's
   texture or palette); for what it writes, how its pixels lie */
enum port_range_kind
{
	PORT_RANGE_READ, PORT_RANGE_TARGET, PORT_RANGE_DEPTH, PORT_RANGE_CLEARED,
	PORT_RANGE_SWIZZLED   /* a swizzled target's own memory, each band the pixels of its rows */
};
struct port_pipe_range
{
	BYTE const *from, *to;
	DWORD pitch, width, height, format;
	enum port_range_kind kind;
	int swizzled;       /* the pixels lie in the swizzled order */
	/* a read made band by band in the layout given here, as a write is (0:
	   any part of it, by any band) */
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
	/* the draw the place holds (set first thing when a draw is set up in
	   it, so a thread that reads the place's memory for the draw before,
	   already done, sees the number change), and the draw it is set up for,
	   plus one: 0 none yet */
	unsigned long number, prepared;
	int empty;       /* nothing of it lies in its target */
	struct port_raster_queued *q;
	struct port_pixel_plan *plan;
	struct port_raster_corners *list;     /* the draw's list of its triangles' corners, or none */
	struct port_raster_corners *memory;   /* the place's list memory, kept from draw to draw */
	size_t room;                          /* its bytes */
	DWORD x1, y1;    /* the rectangle's end within the target */
	/* a bit for each band with rows the draw may draw, and the bands not
	   done with it yet */
	unsigned long long bands;
	int remaining;
	/* every band done with it (the queue's lock held); the places of the
	   later draws that wait for this one, a bit each, and how many earlier
	   draws this one still waits for: both change with the queue's lock
	   held, and the bands read the second without it (port_pipe_next) */
	int done, blocked;
	unsigned long long followers[PORT_PIPE_DRAWS / 64];
	struct port_pipe_range writes[2], reads[2 * PORT_TEXTURE_STAGES];
	unsigned write_count, read_count;
	/* for port_pipe_apart: the ends of all it reads and of all it writes,
	   and a number that two draws share only when they write the same
	   memory laid out alike, no write of theirs over another (0: none) */
	BYTE const *read_from, *read_to, *write_from, *write_to;
	unsigned long same_writes;
	/* for each stage's read with SOURCED, the bands whose rows each band of
	   the draw may read (a bit each); and what each band waits for
	   (port_pipe_behind): the draws before UNTIL done in the bands of NEEDS,
	   when WAITS is set */
	unsigned long long sources[PORT_TEXTURE_STAGES][PORT_RASTER_BANDS];
	unsigned long long needs[PORT_RASTER_BANDS];
	unsigned long until;
	int waits;
	/* the check's hashes of the stages' bytes when the bands got it (0 a
	   stage off, 1 one passed over) */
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
/* something to do that no thread has taken */
int port_pipe_work_waits(void);
/* what there is to do, for a thread that holds nothing; 0 when there was
   nothing. It looks at the bands from FROM on first, and draws at most LIMIT
   draws of one band (0: all), or until the draws before *FIRST are done */
unsigned port_pipe_work(unsigned from, unsigned limit, unsigned long const *first);
/* the draws' numbers from NUMBER on (port_raster_number_from) */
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

void port_pipe_ranges_of(struct port_pipe_draw *d);
void port_pipe_same_writes(struct port_pipe_draw *d, struct port_pipe_draw const *before);
int port_pipe_meets(struct port_pipe_draw const *n, struct port_pipe_draw const *m, unsigned long long *needs, int *passes);
int port_pipe_passes(void);
int port_pipe_apart(struct port_pipe_draw const *n, struct port_pipe_draw const *m);
unsigned long long port_pipe_stage_hash(struct port_pipe_draw const *d, unsigned stage);

/* ---- graphics_threads.c ---- */

extern unsigned port_pipe_threads;   /* the drawing threads started; 0 before the first draw is queued */

/* the threads started; 0 when the host gives none */
int port_pipe_start(void);
long port_raster_fast_ones(long const *pace, long count);
/* PIECES more to do: so many threads called, less those that look already */
void port_pipe_call(unsigned pieces);
/* one more thread when there is more to do and none looks */
void port_pipe_call_on(void);
/* the device's thread until the draws before FIRST are done, one of the
   drawing threads meanwhile; and that wait ended, when the draws done now
   reach it (the queue's lock held) */
void port_pipe_wait(unsigned long first);
void port_pipe_device_told(void);
/* the hand-over of draw NUMBER, when the count of threads at work is looked at */
void port_pipe_follow_look(unsigned long number);
void port_threads_note(void);

/* the host's steady clock, and the calling thread's processor time, in ns */
unsigned long long port_steady_ns(void);
unsigned long long port_thread_ns(void);

/* ---- graphics_census.c ---- */

int port_census_on(void);
/* a draw that is done, with the pixels it wrote and its counts */
void port_census_draw(struct port_pipe_draw const *d, unsigned long written, struct port_pixel_counts const *counts);

#endif
