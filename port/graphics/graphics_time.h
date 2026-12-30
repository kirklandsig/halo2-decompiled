/* port/graphics/graphics_time.h: where a frame's time goes (graphics_time.c), and the log's line for
   a slow frame (graphics_slow.c).

   Pair port_time_enter(part) with port_time_leave() around each part.
   Time goes to the innermost part being timed. A nested part takes time
   from its enclosing part only if timing is on for the nested part.
   Outside all timed parts, the game thread's time counts toward the game.
   The second thread runs the device's calls beside the game
   (graphics_second.h). Its time outside timed parts does not count.
   port_time_frame() reports the frame once the pace wait and the swap are both over. */
#ifndef PORT_GRAPHICS_TIME_H
#define PORT_GRAPHICS_TIME_H

#include "graphics_core.h"
#include "../runtime/host_waits.h"

enum port_time_part
{
	PORT_TIME_GAME,     /* in no part: the game's own code and the device's small calls */
	PORT_TIME_PUSH,     /* the push words the game wrote itself, run (their draws apart) */
	PORT_TIME_VERTEX,   /* the vertex stage: the streams read, the game's vertex programs run */
	PORT_TIME_DRAW,     /* a draw's triangles: put together, cut and culled (graphics_target_draw.c) */
	PORT_TIME_RECORD,   /* the backend's recording of a draw (its corners, its commands) */
	PORT_TIME_COMPARE,  /* checking whether a texture changed and saving its source bytes for later checks */
	PORT_TIME_TEXTURE,  /* a texture's texels decoded into the staging ring for the backend */
	PORT_TIME_PIPELINE, /* the backend's shaders and pipelines made (the host device compiles them) */
	PORT_TIME_MEMORY,   /* the game's memory to the backend's images and back */
	PORT_TIME_WAIT,     /* waits for the host device's commands, including earlier submissions */
	PORT_TIME_RASTER,   /* the software rasterizer (headless, draws the backend declines, or the check's twin of a draw) */
	PORT_TIME_CLEAR,    /* clears */
	PORT_TIME_PRESENT,  /* the present: the back buffer's image brought up to date */
	PORT_TIME_CHECK,    /* the check's comparisons at a present */
	PORT_TIME_FILE,     /* the frame file and its notes, and the frame for the window */
	PORT_TIME_PACE,     /* D3DDevice_Swap's wait for the presentation interval, and the game's own for a blank (blank_wait.cpp) */
	PORT_TIME_SECOND,   /* the game's thread waiting for the second one's calls (graphics_second.h) */
	PORT_TIME_PARTS
};

/* Rare parts can take a long time but occur infrequently enough to time on every frame. */
static inline __attribute__((always_inline)) int port_time_is_rare(int part)
{
	unsigned const rare = 1u << PORT_TIME_TEXTURE | 1u << PORT_TIME_PIPELINE | 1u << PORT_TIME_MEMORY |
		1u << PORT_TIME_WAIT | 1u << PORT_TIME_PRESENT | 1u << PORT_TIME_CHECK | 1u << PORT_TIME_FILE |
		1u << PORT_TIME_PACE | 1u << PORT_TIME_SECOND;
	return part >= 0 && (rare >> part & 1);
}

enum port_time_counted
{
	PORT_COUNT_PASSES,
	PORT_COUNT_SWITCHES,
	PORT_COUNT_BARRIERS,
	PORT_COUNT_COPIES,
	PORT_COUNT_KINDS
};

struct port_time_totals
{
	uint64_t ns[PORT_TIME_PARTS];      /* each part's own time */
	uint64_t beside_ns[PORT_TIME_PARTS]; /* of it, on the second thread, beside the game */
	uint64_t wait_ns[PORT_TIME_PARTS]; /* waits for the host device, by the innermost timed part around the wait, or GAME if none */
	unsigned long waits[PORT_TIME_PARTS];
	unsigned long frames;              /* frames ended */
	uint64_t frame_ns, slowest_ns;     /* their time, and the longest one's */
	unsigned long draws, triangles;    /* at frame's end in port_time_at_frame only; zero in port_time_totals_get */
	unsigned long other_threads;       /* parts entered on a thread not measured */
	/* what the backend recorded (port_time_pass and port_time_count):
	   render passes begun, framebuffer switches (the first framebuffer
	   counts), pipeline barriers, copies of buffers and images */
	unsigned long counts[PORT_COUNT_KINDS];
};

/* a render pass begun on this framebuffer (a handle's bits), a barrier or
   a copy recorded (graphics_vulkan.c) */
void port_time_pass(uint64_t framebuffer);
void port_time_count(int what);
void port_time_enter(int part);
void port_time_leave(void);
/* The game calls these around publication and pacing of a queued swap.
   port_time_frame follows when the device is back, or directly after
   pacing if there is no second thread. */
void port_time_queue_swap(void);
void port_time_paced(void);
void port_time_frame(void);
/* the second thread says that it is that one: its parts are timed too */
void port_time_second_thread(void);
/* The game comes to its wait for a blank, including during loading.
   Extra waits between swaps count as pictures held back (graphics_slow.c). */
void port_time_blank_wait(void);
/* the steady clock in nanoseconds where the times are read (the Android
   report, the frame times' file, the frame file's notes, the lines for slow frames), else 0 */
uint64_t port_time_clock(void);
void port_time_totals_get(struct port_time_totals *out);
/* 1: raise timing from the rare parts to all, 0: undo that change (graphics_slow.c, for a rate
   that stays low). Nothing changes where timing is off or all parts are timed anyway */
void port_time_all_parts(int all);
char const *port_time_part_name(int part);
/* ---- why a frame took long (graphics_slow.c) ----

   The backend counts what it does in the rare and long steps of a frame,
   and says before a wait for the card what the wait is for. A frame that
   exceeds the time limit and takes far longer than those before it gets
   a line in the log if the line limit allows it. All of it
   on the thread that has the device: the game's, or the second one while the
   game goes on beside it. */
enum port_slow_counted
{
	PORT_SLOW_SHADERS,         /* attempts to make a pipeline on the drawing thread */
	PORT_SLOW_SHADERS_IN_HAND, /* and those a thread of the port was still making */
	PORT_SLOW_LEVELS,          /* levels that came, with their shaders asked for before their first picture */
	PORT_SLOW_TEXTURES,        /* attempts to create and fill texture images */
	PORT_SLOW_TEXTURES_AGAIN,  /* attempts to refill existing images because the texture's bytes may have changed */
	PORT_SLOW_TEXTURE_BYTES,   /* the initial staging space requested in bytes for both */
	PORT_SLOW_COMPARES,        /* attempts to compare a texture with its saved source bytes */
	PORT_SLOW_COMPARE_BYTES,   /* full sizes of the saved copies in bytes, even when a comparison stops early */
	PORT_SLOW_BROUGHT_BACK,    /* targets' images copied back to the game's memory, a wait each */
	PORT_SLOW_COUNTS
};
#define PORT_SLOW_WHYS 4    /* wait reason slots per frame. The last combines all remaining reasons. */

struct port_slow_why
{
	char const *words;
	uint64_t ns;
	unsigned long times;
};
struct port_slow_frame
{
	uint64_t frame_ns, usual_ns;         /* the frame's time, and about what those before it took */
	uint64_t ns[PORT_TIME_PARTS];        /* its parts' times */
	uint64_t beside_ns[PORT_TIME_PARTS]; /* of them, on the second thread, beside the game */
	uint64_t worked_ns;                  /* processor time outside the rare parts, or the frame's time without a processor clock */
	struct port_game_waits waits;        /* elapsed and processor time waiting for another thread */
	unsigned long held;                  /* pictures the game made and did not show before this one */
	unsigned long second;                /* whole seconds from the first frame's start to this one's end */
	unsigned long draws, triangles;
	int on_card;                         /* the Vulkan backend is on */
	unsigned long left_out;              /* slow frames before it that got no line */
	unsigned long counts[PORT_SLOW_COUNTS];
	struct port_slow_why whys[PORT_SLOW_WHYS];
};
/* How the game's thread spent a frame's time outside the rare parts, in nanoseconds: it worked, it waited for
   another thread, or it stood still because it had no processor. */
struct port_slow_rest
{
	uint64_t worked, waited, still;
};
struct port_slow_rest port_slow_rest(struct port_slow_frame const *frame);
uint64_t port_slow_over(void);           /* the time in ns that a slow frame must exceed; 0: no lines for slow frames */
void port_slow_count(int what, unsigned long number);
/* Sets the reason for the next wait for the graphics card. The timing code
   keeps the pointer, even across frames. Keep the text valid. */
void port_slow_waits_for(char const *words);
void port_slow_waited(uint64_t ns);
/* Returns 1 if the frame takes longer than the limit and more than one and
   a half times the usual time. With *usual at zero, the first frame sets
   the usual time and returns 0. Every frame updates *usual, even a slow one. */
int port_slow_judge(uint64_t *usual, uint64_t frame_ns, uint64_t limit);
void port_slow_text(char *out, size_t room, struct port_slow_frame const *frame);
void port_slow_frame(struct port_slow_frame *frame);

#endif
