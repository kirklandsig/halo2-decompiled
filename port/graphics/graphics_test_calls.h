/* port/graphics/graphics_test_calls.h declares the device functions that tests use to inspect
   memory, read counters and change settings. The notes beside a frame file print most counters.
   The game calls none of these functions. The device and the program use some of them for their own
   work too, among them port_video_alloc, port_stop_begin, port_level_passes, port_vulkan_on,
   port_vulkan_again and port_vulkan_end.

   Start at the section for the part of the device you want to test. Memory and waits come first,
   followed by the drawing stages, frames, visibility tests and other counters. The last section
   covers Vulkan.

   graphics_core.h and test.h share these declarations so the compiler checks both sides.
   test.h includes them through test_looks.h, whose macros wait for queued calls before a test
   reads the device's state. Calls without a macro get no such wait. */
#ifndef PORT_GRAPHICS_TEST_CALLS_H
#define PORT_GRAPHICS_TEST_CALLS_H

#include "pixel_counts.h"

/* the tests are compiled as the game is, with another convention for a
   call that names none */
#ifdef __cplusplus
extern "C" {
#elif !defined(_WIN32) && !defined(__cdecl)
#define __cdecl
#endif

/* ---- the device's memory and its waits ---- */

/* a block of video memory at its cached view. NULL for zero size, no
   mapping, a full block table or no aligned gap large enough */
void *__cdecl port_video_alloc(size_t size, size_t alignment);
void __cdecl port_video_free(void *block);
/* the physical address the game keeps for a pointer into either view.
   Clears the top four bits of an address starting with 0x8 or 0xf.
   Other addresses stay unchanged. */
DWORD __cdecl port_video_physical(void const *pointer);
/* the cached view of a physical address */
void *__cdecl port_video_pointer(DWORD physical);
/* whether a range of physical addresses lies inside the device's window */
int __cdecl port_video_contains(DWORD physical, size_t bytes);
/* bytes of the window in use and free (for the tests) */
void __cdecl port_video_usage(size_t *used, size_t *free_bytes);
/* whether the write-combined view could be mapped */
int __cdecl port_video_has_write_combined_view(void);
/* Returns the result of port_host_fault_stack (port/runtime/host_faults.h)
   for the vertical blank's thread (graphics_device.c), or -1 before it runs.
   On Linux, 1 means an alternate signal stack is available.
   The call returns 0 if disabled or unsuccessful.
   On Windows, 1 means the startup code that requests stack space is present.
   It does not say whether the request succeeded.
   port_frame_writer_fault_stack reports the frame file writer's result.
   Both threads call port_host_fault_stack first so the runtime can report a stack overflow. */
int __cdecl port_vblank_fault_stack(void);
/* around a call in which the game's thread may wait for the host (a draw, a
   present, a wait for the drawing): the vertical blanks that come meanwhile
   reach the game up to a quarter of a second's worth from one present to the
   next, so that a stop of seconds in the host's driver is not handed to the
   game's next frame whole (graphics_device.c). They pair up and may be nested. */
#define PORT_STOP_NANOSECONDS 250000000L
void __cdecl port_stop_begin(void);
void __cdecl port_stop_end(void);
struct port_stop_counts
{
	unsigned long stops; /* frames with blanks held back */
	unsigned long held;  /* the blanks held back */
	unsigned long sleeps; /* times the blank thread was over 250 ms late (port_vblank_missed) */
};
void __cdecl port_stop_counts_get(struct port_stop_counts *out);
/* Reports what the busy tests in graphics_resources.c's port_busy_memory mark for checking.
   [0] Tests that mark the pages a texture or surface occupies.
   [1] Vulkan textures newly marked because their pixels or palette overlap those pages.
   [2] Tests of type 0 headers for the geometry cache's vertex data.
   [3] Other tests without a known range in video memory.
   The last two groups advance the global memory counter, so the change can affect any texture. */
void __cdecl port_busy_counts(unsigned long long counts[4]);
/* the locks' and the vertex blocks' waits for their own memory
   alone (HALO2_PORT_RESOURCE_WAITS), and with its check those compared
   after a wait for every queued draw and those that differed */
void __cdecl port_resource_wait_counts(unsigned long counts[3]);

/* ---- the second thread (graphics_second.h) ---- */

struct port_second_counts
{
	unsigned long calls;     /* queued */
	unsigned long waits;     /* times the game's thread asked to wait until all had run, */
	unsigned long full;      /* and until there was room */
	unsigned long slept;     /* times the second thread prepared to sleep */
	unsigned long most;      /* the most bytes the queue held */
};
void __cdecl port_second_counts_get(struct port_second_counts *out);
/* Waits until every queued call has run. Only the thread that queues the calls can wait.
   The macros in test_looks.h ask for this wait. The game can read a completed visibility
   test without waiting when port_visibility_counted supplies the answer. */
void __cdecl port_calls_finish(void);
extern int port_calls_away;      /* queued calls may still run */
/* with the check, the pieces of the game's memory compared after the draws that needed them, and those
   that changed without overlapping a recorded target range */
void __cdecl port_calls_check_counts(unsigned long counts[2]);

/* ---- the vertex stage and the vertex streams (graphics_program.c, graphics_streams.c) ---- */

/* the draws from vertex streams: those through the vertex stage, their
   vertices including those reused, and those that failed (missing program,
   table or indices, no room, or a stream or vertex the device cannot use) */
void __cdecl port_stream_counts(unsigned long *drawn, unsigned long *vertices, unsigned long *undrawn);
/* port_program_code_choose selects how the next vertex blocks run and returns
   the previous mode for host/program_test.c. Mode 0 runs loops over the plan.
   Mode 1 uses cached host instructions for a whole program or a part of it.
   Mode 2 runs both ways and compares the results. A block the generated code rejects
   counts as a match because the check substitutes the loops' results.
   HALO2_PORT_VERTEX_CODE selects the initial mode.
   The setting 0 selects the loops and check selects the comparison.

   port_program_code_counts reports six counts.
   [0] Blocks run by generated code.
   [1] Whole programs or parts compiled into host instructions.
   [2] Whole programs or parts found again in the cache.
   [3] Whole programs or parts the code generator refuses. The loops run these when needed.
   [4] Blocks compared in check mode.
   [5] Blocks whose results differ in check mode. */
int __cdecl port_program_code_choose(int mode);
void __cdecl port_program_code_counts(unsigned long counts[6]);
/* the runs of four lanes, and the vertices they ran */
void __cdecl port_program_four_counts(unsigned long *runs, unsigned long *lanes);
/* Reports how many scalar steps the plan assigns to all four lanes at once
   and how many it assigns to one lane at a time. The first group includes
   moves, reciprocals, clamped reciprocals and reciprocal square roots.
   It also includes powers and logarithms when the result's z component
   is not needed. */
void __cdecl port_program_wide_counts(unsigned long *wide, unsigned long *lane_steps);
/* of a draw's vertices through indices, those taken from the
   draw's own earlier run of the same index; with the vertex plan's check,
   those also run again and compared, and those that differed */
void __cdecl port_stream_reuse_counts(unsigned long *reused, unsigned long *checked, unsigned long *different);
/* port_stream_parts_counts reports two counts.
   [0] Vertices for which only x, y, z and w were worked out at first.
   [1] Those finished later by port_vertices_finish or port_vertices_finish_all.

   port_stream_parts_choose turns this way of running a draw on (1) or off (0),
   as HALO2_PORT_VERTEX_PARTS does, and returns the setting before. */
void __cdecl port_stream_parts_counts(unsigned long counts[2]);
int __cdecl port_stream_parts_choose(int mode);
/* the draws from the streams whose reads were worked out once
   (HALO2_PORT_STREAM_PLAN); with its check, the vertices read both ways
   and compared, and those that differed */
void __cdecl port_stream_plan_counts(unsigned long *draws, unsigned long *checked, unsigned long *different);
/* port_stream_rows_counts reports how many blocks supply attributes directly to the vertex
   stage's rows (HALO2_PORT_STREAM_ROWS). In check mode it also reports how many vertices
   are read both ways and how many lanes differ. Only the difference count includes padding
   lanes that repeat the first vertex.

   port_stream_rows_try compares both ways of reading the caller's attributes and returns
   the number of vertices whose registers differ. host/stream_test.c supplies the inputs.
   For each register with a format, first gives the first vertex's attribute address and
   stride gives the vertex size in bytes. The low four bits of format give the type and
   the next four give the component count. index selects the vertices.
   lanes must be a multiple of four and at most PORT_PROGRAM_BLOCK. */
void __cdecl port_stream_rows_counts(unsigned long *blocks, unsigned long *checked, unsigned long *different);
unsigned __cdecl port_stream_rows_try(BYTE const *const first[16], DWORD const stride[16], DWORD const format[16],
	UINT const *index, int lanes);

/* ---- triangles (graphics_triangles_cut.c) ---- */

/* the counts of the eye's cut, for the tests: triangles cut, and left out
   with a corner of no finite place */
void __cdecl port_eye_counts(unsigned long counts[2]);

/* ---- the software path's queue (graphics_queue.c) ---- */

/* Starts the draw numbers at NUMBER. Ask before the drawing threads start.
   A queued clear or copy can start them before the first draw. */
void __cdecl port_raster_number_from(unsigned long number);
/* current and peak triangle buffer capacity in bytes, including the queue slots
   and the buffer for immediate draws */
void __cdecl port_raster_lists_bytes(unsigned long bytes[2]);

/* ---- the software pixel stage (graphics_samplers.c, graphics_pixel.c) ---- */

/* Reports seven texture sampling counts in array order.
   [0] Flat textures read as cube maps.
   [1] Volumes read as flat textures.
   [2] Flat textures and cube maps read as volumes, apart from depth textures.
   [3] Volume lookups.
   [4] Volumes read as cube maps.
   [5] Stages set up with a depth texture.
   [6] Shadow lookups. */
void __cdecl port_pixel_kind_counts(unsigned long counts[7]);
enum { PORT_LAYER_SIDE = 64, PORT_LAYER_SAMPLES = PORT_LAYER_SIDE * PORT_LAYER_SIDE };
/* Install the device callbacks and reset the automatic layer offset.
   on returns true while the device is available. misses draws a square
   twice over a base layer and counts misses for each pass.
   misses returns the total missed by the two tests, or -1 on an incomplete draw.
   A negative offset requests the control with both comparisons set to always.
   Pass NULL for misses to disable the check on a device that needs none. */
void __cdecl port_pixel_layers_device(int (__cdecl *on)(void), int (__cdecl *misses)(int steps, int *equal, int *less_equal));
/* Set the fewest steps by which later layers move nearer on that device, whatever the check finds.
   The number stays until the next call. HALO2_PORT_LAYERS_NEARER comes before it, also as 0. */
void __cdecl port_pixel_layers_least(int steps);
/* Override the number of steps for later layers. Restore the returned value after the test,
   including a negative value (unread setting or automatic choice). */
float __cdecl port_pixel_layers_nearer_choose(float steps);
/* triangles with a calculated texture level above 0.25, even if they cover no pixels.
   The wide software path skips this count when port_raster_counts is off. */
unsigned long __cdecl port_pixel_past_level0_count(void);

/* ---- targets and frames (graphics_target.c, graphics_target_draw.c, graphics_present.c, graphics_frame_file.c) ---- */

/* calls to the window's answer made and left out on the game's thread.
   The device calls the window if its last check says the window is wanted.
   It checks on the first request and again when it handles a frame for the window.
   Calls on the second thread count in neither group. */
void __cdecl port_target_window_answer_counts(unsigned long long counts[2]);
/* port_vblank_fault_stack's answer for the frame file's writer */
int __cdecl port_frame_writer_fault_stack(void);
/* the triangles removed by port_target_inside or port_places_inside and
   the draws with none left. The check can still draw them in memory.
   port_outside_choose sets the HALO2_PORT_OUTSIDE switch (0 or 1)
   and returns what it was */
void __cdecl port_outside_counts_of(unsigned long counts[2]);
int __cdecl port_outside_choose(int mode);
/* the draws and clears counted under a swizzled target's
   shape, for the tests (graphics_target.c) */
void __cdecl port_swizzled_shape_counts(DWORD width, DWORD height, unsigned long counts[2]);
/* Reports seven counts for swizzled targets, for the tests.
   [0] Draws by the drawing backend on its image of one.
   [1] Clears by the drawing backend on its image of one.
   [2] Other draws.
   [3] Other clears.
   With the check, the backend's images of them at a presented frame:
   [4] Images compared with the memory.
   [5] Those more than one step apart in a byte.
   [6] Images that differ in at least one byte, with no byte more than one step apart. */
void __cdecl port_swizzled_counts(unsigned long counts[7]);
/* for the tests: the copies of a swizzled target into rows that
   went into the software path's queue, the frame file's frames copied in
   the queue's order, and with the check the swizzled target copies
   compared and those that differed */
void __cdecl port_queued_copy_counts(unsigned long counts[4]);
/* for the tests: 1 taken as a depth target, 2 as a color target in rows. Swizzled color targets give 0 */
int __cdecl port_surface_taken(void const *surface);
/* Returns the name of what draws, for the tests and a run's notes: "headless" with the backend off, else
   "vulkan: " or "vulkan, checked against the device's memory: " and the host device's name */
char const *__cdecl port_backend_name(void);
/* the back buffer's pixels in rows of width * 4 bytes with no padding.
   Reads the backend's image, or the device's memory where the backend has none
   or is off. Returns the bytes written, or 0 for NULL pixels, no usable back buffer,
   too little room or a card that was lost during the read. */
unsigned __cdecl port_backend_read_back_buffer(unsigned char *pixels, unsigned room);
/* Reports eight counts for targets and frames.
   [0] Color clears in memory.
   [1] Color clears by the backend.
   [2] No color requested or color clear failed.
   [3] Copies to the backend's color or depth image.
   [4] Copies back to memory.
   [5] Frames counted for file output, including notes-only frames and pending writes.
   [6] Frames checked against the memory.
   [7] Those more than one step apart in a byte. */
void __cdecl port_backend_counts(unsigned long counts[PORT_BACKEND_COUNTS]);
/* the depth and stencil buffer's words, width words a row.
   Reads the backend's image, or the device's memory where the backend has none
   or is off. Returns the bytes written, or 0 for NULL words, no usable depth buffer,
   too little room or a card that was lost during the read. */
unsigned __cdecl port_backend_read_depth_buffer(unsigned char *words, unsigned room);
/* clears of depth buffers in memory, by the backend, and not done; depth buffers checked against the
   memory, and those with depths more than one step apart or different stencils */
void __cdecl port_backend_depth_counts(unsigned long counts[5]);
/* Reports ten counts for draws.
   [0] Software draws, including backend checks and failed swizzled allocations.
   [1] Draws by the backend.
   [2] Draws with no supported target, no triangles assembled or no memory.
   [3] Triangles after culling, before guard clipping and the outside test.
   [4] Pixels drawn in memory.
   [5] Vertex runs. A vertex processed in two parts counts twice.
   [6] Operations the vertex stage did not know.
   [7] Frames the check found one step apart in a few pixels.
   [8] Push words read.
   [9] Push words passed over. */
void __cdecl port_backend_draw_counts(unsigned long counts[10]);
/* Draws that identify each triangle by the indices of its three vertices. */
enum
{
	PORT_PLACES_DRAWS,
	PORT_PLACES_TRIANGLES,
	PORT_PLACES_SOFTWARE,    /* the backend declined the draw, so software got the same list */
	PORT_PLACES_COMPARED,    /* with HALO2_PORT_PLACES=check, compared with written-out triangles */
	PORT_PLACES_DIFFERENT,   /* the triangles or the clipping and culling counts differed */
	PORT_PLACES_COUNTS
};
void __cdecl port_target_places_counts(unsigned long counts[PORT_PLACES_COUNTS]);
/* the frames neither the window nor the frame file got because a
   device was lost in them (graphics_present.c) */
unsigned long __cdecl port_frames_kept_back(void);

/* ---- frames left out (graphics_frames.c) ---- */

/* Counts drawn and skipped frames. In skipped frames, draws and clears count
   the operations skipped. kept counts the draws and clears selected to run. */
struct port_frames_counts
{
	unsigned long drawn, left_out;   /* frames */
	unsigned long draws, clears;     /* passed over in them */
	unsigned long kept;
};
void __cdecl port_frames_counts_of(struct port_frames_counts *out);
/* Sets the frame interval and visibility wait as HALO2_PORT_DRAW_FRAMES and
   HALO2_PORT_VISIBILITY_WAIT do. A visibility_wait of -1 uses the default.
   The current frame is marked for drawing and starts the new interval. */
void __cdecl port_frames_choose(char const *value, int visibility_wait);

/* ---- the visibility tests (graphics_visibility.c) ---- */

/* Reports ten visibility counts for the notes.
   [0] Tests ended in drawn frames.
   [1] Reads of a recorded test's result, including substitute counts after an incomplete wait.
   [2] Reads where the two counts differ in check mode.
   [3] Largest difference between those counts.
   [4] Queries the backend makes.
   [5] Queries the backend reads.
   [6] Late counts lost because the test for a query or queued draw is gone.
   [7] Tests ended without a preceding clear.
   [8] Tests ended in skipped frames.
   [9] Reads answered from the slot's last known count without waiting. If that count is
       zero or unknown, these reads return one pixel for water and zero for flares. */
#define PORT_VISIBILITY_COUNTS 10
void __cdecl port_visibility_counts(unsigned long counts[PORT_VISIBILITY_COUNTS]);

/* ---- the frame's time (graphics_time.c) ---- */

/* the render passes the backend has begun so far */
unsigned long __cdecl port_time_passes(void);

/* ---- what is passed over (graphics_passed.c) ---- */

/* port_passed_counts_of reports how the device handles a state. A negative stage selects
   a render state. Other stages select texture stage states.
   [0] Settings the device applies.
   [1] Settings the device ignores because it already acts that way.
   [2] Settings the device reads with an unknown value.
   [3] Settings the device does not read.
   [4] Draws with a setting from group 2 or 3.

   port_passed_unset_of returns the number of draws that read the state before its first
   setting. It uses the same stage convention.

   port_passed_totals reports, in order, draws, clears, draws without a pixel program,
   those draws with a texture on stage 0, draws with a compare word and clears with an
   unknown flag bit.

   port_passed_others reports the calls that port_passed_other counts for arguments
   outside the game's usual values. The order is scissor rectangles, back buffer scales
   and constant modes. */
void __cdecl port_passed_counts_of(int stage, DWORD state, unsigned long counts[5]);
unsigned long __cdecl port_passed_unset_of(int stage, DWORD state);
void __cdecl port_passed_totals(unsigned long counts[6]);
void __cdecl port_passed_others(unsigned long counts[3]);
/* the draws with fog on that read the fog register, and of them those for which
   the missing fog output count has increased since the previous reported draw */
void __cdecl port_passed_fog(unsigned long counts[2]);

/* ---- the shapes made ahead (graphics_level.c, graphics_own.c) ---- */

/* What port_level_passes and port_own_passes tell about one pass.
   layer: the layer the game draws it in, or PORT_LEVEL_OWN.
   stipple: whether it is drawn through a stipple pattern with holes.
   uses: how many passes of the loaded materials come to this one.
   rank: how far it is from the likeliest way (0).
   surfaces: the stages that read what the game has drawn (a bit each).
   one_level: whether each of its textures is known to have one level
   alone (a level's bitmaps are not) */
struct port_level_pass
{
	int layer, stipple;
	unsigned uses, rank, surfaces;
	int one_level;
	unsigned chance;                     /* estimated percent (port_level_chance), 35 for trails, 0 from port_own_passes */
};
/* the pixel program and the four textures as the device has them set, in these places */
void __cdecl port_level_state_of(D3DPIXELSHADERDEF *program, struct D3DBaseTexture *textures[4]);
/* calls pass for trails first, then the material passes in their different ways,
   with the device's states and textures set as the game would for each, until it answers 0.
   Ranks below 4 come before the rest. Within each group the likeliest come first.
   The states are restored. Returns the material ways counted before the calls */
int __cdecl port_level_passes(int (__cdecl *pass)(struct port_level_pass const *, void *), void *context);
/* port_own_passes visits the passes the game draws without a material.
   when selects the menus, the levels or both. It visits passes in order
   of increasing rank through most_rank. Rank 0 covers passes drawn in
   nearly every run. Rank 1 covers the rest. Their layer is PORT_LEVEL_OWN.
   It sets the device for each call to pass and restores the original
   state afterward. The callback must not call port_own_passes again.
   It returns the number of calls, including the call that returns 0 to stop.

   port_own_count returns the number of passes through most_rank across
   both menus and levels, without calling a callback. */
#define PORT_OWN_MENUS 1
#define PORT_OWN_LEVELS 2
#define PORT_OWN_ALWAYS 3
#define PORT_LEVEL_OWN (-1)
int __cdecl port_own_passes(int when, int most_rank, int (__cdecl *pass)(struct port_level_pass const *, void *), void *context);
int __cdecl port_own_count(int most_rank);

/* ---- the Vulkan backend (graphics_vulkan.c and vulkan/) ---- */

/* whether the backend is on (the first call tries to start it if Vulkan is selected) */
int __cdecl port_vulkan_on(void);
/* End the backend before exit-time functions run (graphics_vulkan.c
   says why). The program and tests can call it. Only the first call acts. */
void __cdecl port_vulkan_end(void);
/* Returns true when Vulkan is on with HALO2_PORT_GRAPHICS_CHECK enabled.
   The device keeps the software rendering in memory alongside the Vulkan
   image and compares the two when it presents a drawn frame. */
int __cdecl port_vulkan_checking(void);
/* the images dropped, their pixels not copied back, when the game handed their memory on
   (vulkan/handed_on.h), since the program started */
unsigned long __cdecl port_vulkan_images_dropped(void);
/* The entries of port_vulkan_carry_counts, in vulkan/carried_ranges.h order. They track how targets
   share memory. An image is parked when another target takes over its memory. Its pixels are carried
   when they wait in a buffer shared by the processor and the card instead of going back to game memory. */
enum
{
	CARRY_PARKED,       /* color images parked with their pixels carried */
	CARRY_FILLED,       /* images filled from carried bytes */
	CARRY_TO_MEMORY,    /* times carried bytes came to memory */
	CARRY_REUSED,       /* parked images taken up again */
	CARRY_FULL_CLEARS,  /* full clears that skip an upload from memory or the carry buffer */
	CARRY_SELF_COPIES,  /* copies for draws that read their own target */
	CARRY_TURNS,        /* attempts to submit without waiting when a ring runs out of room */
	CARRY_COUNTS
};
void __cdecl port_vulkan_carry_counts(unsigned long counts[CARRY_COUNTS]);
/* the corner bytes counted at the last drawn frame's present and the size
   of the largest piece in bytes. Counts from skipped frames carry over to
   the next drawn frame. With a shared ring, only a flush counts the bytes. */
void __cdecl port_vulkan_corner_pieces(unsigned long counts[2]);
/* depth buffers made color bytes on the host device for a draw that reads the
   depth buffer's memory as a color texture, and such reads left to the way
   through the memory */
void __cdecl port_vulkan_depth_colour_counts(unsigned long counts[2]);
/* shadow maps' raw depths made on the host device for a draw that reads a depth
   target through the shadow compare, such reads left to the way through the
   memory, reads of raw depths made at an earlier draw (the map unchanged
   since), and the same of a depth buffer's words */
void __cdecl port_vulkan_shadow_raw_counts(unsigned long counts[4]);
/* depth images parked with their words carried on the host
   device (no copy back) */
unsigned long __cdecl port_vulkan_depth_carried(void);
/* whether the host device's queue runs compute shaders */
int __cdecl port_vulkan_computes(void);
/* the textures compared at a draw with the copy kept from their last filling, of them found
   changed (a refill attempted), not compared as they were already in the memory's epoch, and
   the bytes the copies hold now */
void __cdecl port_vulkan_texture_compare_counts(unsigned long counts[4]);
/* the textures' images of bytes (HALO2_PORT_VULKAN_TEXTURE_BYTES):
   the images made of bytes, those made of four floats (not a render
   target's own), the fillings of bytes, and the attempts to switch to
   four floats after byte encoding fails */
void __cdecl port_vulkan_texture_byte_counts(unsigned long long counts[4]);
/* the blocks of the card's memory that the textures' images lie in
   (HALO2_PORT_VULKAN_TEXTURE_BLOCKS): obtained from the driver, given back,
   reservations for images, and how many blocks there are now */
void __cdecl port_vulkan_block_counts(unsigned long counts[4]);
/* Reports how many packed texture images Vulkan creates and how many times
   it fills them (HALO2_PORT_VULKAN_TEXTURE_FOURS). Each image texel holds
   the bytes of four neighboring texture texels used for a filtered read. */
void __cdecl port_vulkan_texture_four_counts(unsigned long long counts[2]);
/* the textures kept (HALO2_PORT_VULKAN_TEXTURE_ROOM): how many
   the backend has room for, the highest slot reached plus one, the most bytes of
   their images, those let go to make room for another */
void __cdecl port_vulkan_texture_room_counts(unsigned long long counts[4]);
/* port_vulkan_merge_counts reports how the pixel stage combines consecutive
   draws with the same state. In order, it counts draw commands sent to the
   card, draws added to the preceding draw and triangles in the added draws.

   port_vulkan_merge_choose enables merging when merging is nonzero and
   disables it otherwise. It returns the previous setting so merge_test.cpp
   can restore it. */
void __cdecl port_vulkan_merge_counts(unsigned long long counts[3]);
int __cdecl port_vulkan_merge_choose(int merging);
/* 1 when first-lane reads are enabled for the exact pixel shaders
   (HALO2_PORT_VULKAN_FIRST_LANE). The lighter shaders do not use them. */
int __cdecl port_vulkan_first_lane(void);
/* the host device's subgroup size when first-lane reads are enabled
   for the exact pixel shaders, else 0 (the notes) */
unsigned long __cdecl port_vulkan_subgroup_lanes(void);
/* the presents of frames left out whose commands went to the host device there (port_vulkan_give) */
unsigned long __cdecl port_vulkan_given_left_out(void);
/* recovery after device loss, a timeout or a shortage of host or device memory.
   port_vulkan_lost: 1 while the backend plans to reopen the device.
   The backend is off then and the software path draws.
   port_vulkan_on_other_card: 1 when a replacement card is selected.
   A failed switch back to the first card clears this flag.
   The first may still be asked for. port_vulkan_again: a present's end, by the game's
   thread: opens the device again when it is time to try.
   port_vulkan_loss_counts: losses including timeouts and memory shortages,
   successful reopenings and failed tries */
int __cdecl port_vulkan_lost(void);
int __cdecl port_vulkan_on_other_card(void);
void __cdecl port_vulkan_again(void);
void __cdecl port_vulkan_loss_counts(unsigned long counts[3]);
/* Reports five counts for pipeline preparation (vulkan/shapes_ahead.h).
   [0] Shapes read from the list of earlier runs.
   [1] Shapes from that list the worker threads prepare in advance.
   [2] Prepared shapes from that list that a draw uses.
   [3] Shapes from any list that a draw waits for.
   [4] Attempts to build a pipeline at a draw, including failed attempts. */
void __cdecl port_vulkan_shapes_counts(unsigned long counts[5]);
/* Combined counts for shaders and pipelines at a draw: lookups, entries skipped
   for a different hash, and entries with a matching hash. */
void __cdecl port_vulkan_lookup_counts(unsigned long long counts[3]);
/* a level's shapes worked out from its materials and made ahead, some after its first frame */
struct port_vulkan_level_counts
{
	unsigned long levels;        /* since the start, as is unused. All but standing below that are for the last level. */
	unsigned long shapes;        /* the passes told of, each with a shape's key */
	unsigned long had;           /* of them already in the pipeline table, including entries using a substitute */
	unsigned long told;          /* different shapes put on the list */
	unsigned long over;          /* passes left out: the list full */
	unsigned long made, in_time; /* prepared, including reused ones, and those ready by the end of the wait */
	unsigned long walk, waited;  /* Both times start when level preparation begins, in microseconds.
	                                walk ends after the device builds the list of shapes.
	                                waited includes the wait for priority pipelines. */
	unsigned long met, taken;    /* the shapes a draw then wanted that were on the list, and found made */
	unsigned long own;           /* attempts to build pipelines at draws in this level, including failures */
	unsigned long stood;         /* entries that began using an open pipeline as a substitute */
	unsigned long standing;      /* entries still using an open pipeline across the whole table */
	unsigned long unused;        /* made for an earlier level and given back undrawn */
	unsigned long own_ready;     /* the game's own passes ready when the level wait ended */
	unsigned long own_for_level; /* of those, the ones included in in_time */
};
void __cdecl port_vulkan_level_counts(struct port_vulkan_level_counts *out);
/* For pipelines prepared but unused at a level's end, count how often
   the next level takes one or the port keeps one for later, over all levels. */
void __cdecl port_vulkan_level_handed(unsigned long counts[2]);
/* port_vulkan_room handles the window's requests for host device memory.
   The window's address space monitor selects an operation from port/window/window.h.
   PORT_WINDOW_ROOM_FITS asks whether the requested number of megabytes fits.
   PORT_WINDOW_ROOM_HOLD reserves that much memory. PORT_WINDOW_ROOM_LET_GO releases it.
   Without an open CPU device, port_vulkan_room returns 1 for all three operations.

   port_vulkan_room_asks reports the number of fit requests, those retried after
   freeing memory and those that fail, in that order. */
int __cdecl port_vulkan_room(int what, unsigned megabytes);
void __cdecl port_vulkan_room_asks(unsigned long counts[3]);
/* Counts shapes on the game's own list (graphics_own.c).
   The counts are entries added at the first eligible clear with a depth
   target or scheduled again for a level, pipelines made and pipelines taken by a draw. */
void __cdecl port_vulkan_own_counts(unsigned long counts[3]);
/* draw table entries given back, including those using a substitute,
   pipelines given back unused, repeated shape hashes recorded at a draw,
   pipelines held in the draw table, and prepared pipelines still waiting
   for a draw to take them */
void __cdecl port_vulkan_pipeline_counts(unsigned long counts[5]);
/* Returns 1 if the last draw state sent to the card still names a released
   pipeline. The test expects 0. */
int __cdecl port_vulkan_state_stale(void);
/* Counts prepared shapes with a later turn than the earliest turn marked gone.
   Both searches cover the entries after the file's and the game's own passes.
   A draw that takes a pipeline also marks its entry gone.
   The test loads the level without drawing it and expects 0. */
int __cdecl port_vulkan_out_of_turn(void);
/* what the backend counted of its pixel stage: pixel_counts.h names each place */
void __cdecl port_vulkan_pixel_counts(unsigned long counts[PORT_VULKAN_PIXEL_COUNTS]);
/* new shader table entries, failures to generate or create fragment shader modules
   for pipelines built at a draw, and shapes that exceed the table's capacity */
void __cdecl port_vulkan_shader_counts(unsigned long counts[3]);
/* shader modules made at a draw, even if building the pipeline then fails. None for a pipeline made ahead */
unsigned long __cdecl port_vulkan_shaders_written(void);
/* of the new shader table entries, how many blend the pixel with the target's in
   their own shader (port_shader_key's blend) */
unsigned long __cdecl port_vulkan_blending_shapes(void);
/* of the new shader table entries, how many test the depth early (port_shader_key's depth_read) */
unsigned long __cdecl port_vulkan_depth_reading_shapes(void);
/* Reports how Vulkan waits for visibility results and for room to reuse
   texture memory. It also groups waits for all submitted work by cause.

   settles counts requests to settle a visibility test while Vulkan has queries outstanding.
   Index 0 means no wait is needed. Index 1 means the request waits for the submission
   containing the test's last outstanding query. Index 2 means it asks to wait for all work.

   lets counts textures released for any reason. The same indices
   apply, with 0 meaning no draw still reads the texture. Index 3 counts
   textures an unfinished draw may still read. This count must stay zero.

   For each cause, names gives its name, drains counts attempts to wait
   for all submitted work and milliseconds gives the total time of successful attempts.
   The time is zero when timing is off (graphics_time.c). */
#define PORT_VULKAN_SETTLES 3
#define PORT_VULKAN_DRAINS 11
struct port_vulkan_waits
{
	unsigned long settles[PORT_VULKAN_SETTLES], lets[PORT_VULKAN_SETTLES + 1];
	char const *names[PORT_VULKAN_DRAINS];
	unsigned long drains[PORT_VULKAN_DRAINS], milliseconds[PORT_VULKAN_DRAINS];
};
void __cdecl port_vulkan_waits_of(struct port_vulkan_waits *out);
/* whether the active host device supports precise occlusion queries, for the notes.
   Visibility draws use software if the feature is absent or the query pool
   cannot be created. */
int __cdecl port_vulkan_queries_precise(void);

#ifdef __cplusplus
}
#endif
#endif
