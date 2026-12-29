/* port/graphics/graphics_test_calls.h declares the device functions that tests use to inspect
   memory, read counters and change settings. The notes beside a frame file print most counters.
   The game calls none of these functions. The device and the program use some of them for their own
   work too, among them port_video_alloc, port_stop_begin, port_level_passes, port_vulkan_on,
   port_vulkan_again and port_vulkan_end.

   Start at the section for the part of the device you want to test. Memory and waits come first,
   followed by the drawing stages, frames, visibility tests and other counters. The last section
   covers Vulkan.

   graphics_core.h and test.h share these declarations so the compiler checks both sides.
   test.h includes them through test_looks.h, which waits for queued calls before a test
   reads the device's state. */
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

/* a block of video memory, at its cached view; NULL when the window is
   full or could not be mapped */
void *__cdecl port_video_alloc(size_t size, size_t alignment);
void __cdecl port_video_free(void *block);
/* the physical address the game keeps for a pointer into either view (the
   pointer itself when it is in neither) */
DWORD __cdecl port_video_physical(void const *pointer);
/* the cached view of a physical address */
void *__cdecl port_video_pointer(DWORD physical);
/* whether a range of physical addresses lies inside the device's window */
int __cdecl port_video_contains(DWORD physical, size_t bytes);
/* bytes of the window in use and free (for the tests) */
void __cdecl port_video_usage(size_t *used, size_t *free_bytes);
/* whether the write-combined view could be mapped */
int __cdecl port_video_has_write_combined_view(void);
/* Returns what port_host_fault_stack (port/runtime/host_faults.h) gave the
   vertical blank's thread (graphics_device.c), for the tests: 1 an alternate
   signal stack, 0 none, -1 the thread has not run yet. The device's own host
   threads call it first, so a stack overflow on them is reported. The other
   one is the frame file's writer (port_frame_writer_fault_stack) */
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
	unsigned long sleeps; /* times the program did not run (port_vblank_missed) */
};
void __cdecl port_stop_counts_get(struct port_stop_counts *out);
/* Reports what the busy tests in graphics_resources.c's port_busy_memory mark for checking.
   [0] Tests that mark only a texture's or surface's own memory.
   [1] Vulkan textures newly marked because their pixels or palette overlap that memory.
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
	unsigned long slept;     /* times the second thread fell asleep */
	unsigned long most;      /* the most bytes the queue held */
};
void __cdecl port_second_counts_get(struct port_second_counts *out);
/* every queued call run: a test that reads what the device counts asks this first, as the game's calls
   for an answer do. Only the thread that queues the calls can wait */
void __cdecl port_calls_finish(void);
extern int port_calls_away;      /* queued calls may still run */
/* with the check, the pieces of the game's memory compared after the draws that needed them, and those
   that had changed */
void __cdecl port_calls_check_counts(unsigned long counts[2]);

/* ---- the vertex stage and the vertex streams (graphics_program.c, graphics_streams.c) ---- */

/* the draws from vertex streams: those through the vertex stage, their
   vertices including those reused, and those that failed (no table, a
   buffer word the device cannot read, an attribute type it does not know) */
void __cdecl port_stream_counts(unsigned long *drawn, unsigned long *vertices, unsigned long *undrawn);
/* port_program_code_choose selects how the next vertex blocks run and returns
   the previous mode for host/program_test.c. Mode 0 runs loops over the plan.
   Mode 1 uses host instructions generated once per program. Mode 2 runs both
   and compares the results. HALO2_PORT_VERTEX_CODE selects the initial mode.
   The setting 0 selects the loops and check selects the comparison.

   port_program_code_counts reports six counts.
   [0] Blocks run by generated code.
   [1] Programs compiled into host instructions.
   [2] Programs found again when loaded.
   [3] Programs the code generator refuses. The loops run these.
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
   [1] Those of them that got their other results later (port_vertices_finish).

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
   are read both ways and how many differ.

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

/* the draws' numbers start at NUMBER (asked before the first draw: the
   queue's thread keeps the next one while it sleeps) */
void __cdecl port_raster_number_from(unsigned long number);
/* the bytes of triangles the queue's places have room for, now and at most */
void __cdecl port_raster_lists_bytes(unsigned long bytes[2]);

/* ---- the software pixel stage (graphics_samplers.c, graphics_pixel.c) ---- */

/* Reports seven texture sampling counts in array order.
   [0] Flat textures read as cube maps.
   [1] Volumes read as flat textures.
   [2] Flat textures read as volumes.
   [3] Pixels read from volumes.
   [4] Volumes read as cube maps.
   [5] Stages set up with a depth texture.
   [6] Pixels read through the shadow comparison. */
void __cdecl port_pixel_kind_counts(unsigned long counts[7]);
/* lays a surface's later layers so many depth steps nearer than it (HALO2_PORT_LAYERS_NEARER); returns the number
   before, which is less than 0 while the setting is not read yet */
float __cdecl port_pixel_layers_nearer_choose(float steps);
/* how many triangles read a texture past level 0 */
unsigned long __cdecl port_pixel_past_level0_count(void);

/* ---- targets and frames (graphics_target.c, graphics_target_draw.c, graphics_present.c, graphics_frame_file.c) ---- */

/* the calls of the window's answer within a long frame: made (the window was wanted at the last
   present), and left out */
void __cdecl port_target_window_answer_counts(unsigned long long counts[2]);
/* port_vblank_fault_stack's answer for the frame file's writer */
int __cdecl port_frame_writer_fault_stack(void);
/* the triangles left out as they lie outside the draw's
   rectangle, and the draws not made as all of theirs do
   (graphics_target_draw.c's port_target_inside); and for the test the switch
   HALO2_PORT_OUTSIDE set (0 or 1), returning what it was */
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
   the queue's order, and with the copies' check those compared and those
   that differed */
void __cdecl port_queued_copy_counts(unsigned long counts[4]);
/* for the tests: 1 taken as a depth target, 2 as a color target in rows. Swizzled color targets give 0 */
int __cdecl port_surface_taken(void const *surface);
/* Returns the name of what draws, for the tests and a run's notes: "headless" with the backend off, else
   "vulkan: " or "vulkan, checked against the device's memory: " and the host device's name */
char const *__cdecl port_backend_name(void);
/* the back buffer's pixels as the backend holds them (the drawing
   backend's image when it is on, the device's memory when not), rows of
   width * 4 bytes with no padding; the bytes written, 0 when there is no
   back buffer or the room is too small */
unsigned __cdecl port_backend_read_back_buffer(unsigned char *pixels, unsigned room);
/* Reports eight counts for color targets and frames.
   [0] Clears in memory.
   [1] Clears by the backend.
   [2] Clears not done.
   [3] Copies to the backend's image.
   [4] Copies back to memory.
   [5] Frame files written.
   [6] Frames checked against the memory.
   [7] Those more than one step apart in a byte. */
void __cdecl port_backend_counts(unsigned long counts[8]);
/* the depth and stencil buffer's words as the backend holds them (the
   drawing backend's image when it has one, the device's memory when not),
   width words a row; the bytes written, 0 when there is no depth buffer
   the device works on or the room is too small */
unsigned __cdecl port_backend_read_depth_buffer(unsigned char *words, unsigned room);
/* clears of depth buffers in memory, by the backend, and not done; depth buffers checked against the
   memory, and those with depths more than one step apart or different stencils */
void __cdecl port_backend_depth_counts(unsigned long counts[5]);
/* Reports ten counts for draws.
   [0] Primitives drawn in memory.
   [1] Primitives drawn by the backend.
   [2] Primitives not drawn.
   [3] Triangles.
   [4] Pixels drawn in memory.
   [5] Vertices through the vertex stage.
   [6] Operations the vertex stage did not know.
   [7] Frames the check found one step apart in a few pixels.
   [8] Push words read.
   [9] Push words passed over. */
void __cdecl port_backend_draw_counts(unsigned long counts[10]);
/* Reports five counts for draws that identify each triangle by the indices
   of its three vertices.
   [0] Draws made from these indices.
   [1] Triangles in those draws.
   [2] Draws the backend declines. The software path gets the same triangle list.
   With HALO2_PORT_PLACES=check, the device also counts
   [3] Draws compared with the same draws made from written-out triangles.
   [4] Draws whose triangles or clipping and culling counts differ. */
void __cdecl port_target_places_counts(unsigned long counts[5]);
/* the frames neither the window nor the frame file got because a
   device was lost in them (graphics_present.c) */
unsigned long __cdecl port_frames_kept_back(void);

/* ---- frames left out (graphics_frames.c) ---- */

/* Counts drawn and skipped frames. In skipped frames, draws and clears count
   the operations skipped. kept counts the individual draws and clears performed. */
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
   [1] Reads of a test's own result.
   [2] Reads where the two counts differ in check mode.
   [3] Largest difference between those counts.
   [4] Queries the backend makes.
   [5] Queries the backend reads.
   [6] Late counts lost because the test for a query or queued draw is gone.
   [7] Tests ended without a preceding clear.
   [8] Tests ended in skipped frames.
   [9] Reads answered from the slot's last known count. If that count is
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
/* the draws with fog on that read the fog register, and of them those whose
   vertex program wrote no fog output */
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
	unsigned chance;                     /* of a hundred, how many like it are drawn (port_level_chance); 0 for the game's own */
};
/* the pixel program and the four textures as the device has them set, in these places */
void __cdecl port_level_state_of(D3DPIXELSHADERDEF *program, struct D3DBaseTexture *textures[4]);
/* calls pass for trails first, then the material passes in their different ways, the likeliest first,
   with the device's states and textures set as the game would for each, until it answers 0.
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

/* whether the backend is on (the first call tries to start it) */
int __cdecl port_vulkan_on(void);
/* the backend's end: the program calls it before any exit-time function runs,
   and nothing else does it (graphics_vulkan.c says why) */
void __cdecl port_vulkan_end(void);
/* Returns true when Vulkan is on with HALO2_PORT_GRAPHICS_CHECK enabled.
   The device keeps the software rendering in memory alongside the Vulkan
   image and compares the two when it presents a drawn frame. */
int __cdecl port_vulkan_checking(void);
/* the images dropped, their pixels not copied back, when the game handed their memory on
   (vulkan/handed_on.h), since the program started */
unsigned long __cdecl port_vulkan_images_dropped(void);
/* the targets that share memory (vulkan/shared_memory.h): images
   parked with their pixels carried on the host device, images filled over
   carried bytes, times carried bytes came to the memory (each a wait),
   parked images taken up again, targets not filled because their first
   use cleared all of them, copies of a target made on the host device
   for a draw into it that reads it as a texture, and times a ring's part
   was used up in the middle of a frame and the commands went on to the
   host device without a wait */
void __cdecl port_vulkan_carry_counts(unsigned long counts[7]);
/* the corners of the last frame that was presented, in bytes, and of the
   largest piece they went to the host device in */
void __cdecl port_vulkan_corner_pieces(unsigned long counts[2]);
/* depth buffers made colour bytes on the host device for a draw that reads the
   depth buffer's memory as a colour texture, and such reads left to the way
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
   changed (the image filled again), not compared as they were already in the memory's epoch, and
   the bytes the copies hold now */
void __cdecl port_vulkan_texture_compare_counts(unsigned long counts[4]);
/* the textures' images of bytes (HALO2_PORT_VULKAN_TEXTURE_BYTES):
   the images made of bytes, those made of four floats (not a render
   target's own), the fillings of bytes, and the failed attempts to put
   texels into the staging ring as bytes */
void __cdecl port_vulkan_texture_byte_counts(unsigned long long counts[4]);
/* the blocks of the card's memory that the textures' images lie in
   (HALO2_PORT_VULKAN_TEXTURE_BLOCKS): asked of the driver, given back,
   images put into them, and how many there are now */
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
/* 1 where the pixel stage's shaders read the triangle's flat
   numbers from their subgroup's first lane (HALO2_PORT_VULKAN_FIRST_LANE) */
int __cdecl port_vulkan_first_lane(void);
/* the lanes of the host device's subgroup where the shaders
   read the first lane, else 0 (the notes) */
unsigned long __cdecl port_vulkan_subgroup_lanes(void);
/* the presents of frames left out whose commands went to the host device there (port_vulkan_give) */
unsigned long __cdecl port_vulkan_given_left_out(void);
/* the host's graphics device lost while the program runs (its driver was
   updated or started again, the PC slept, the card is gone).
   port_vulkan_lost: 1 from the call that said so until the device is open
   again or given up; the backend is off then and the software path draws.
   port_vulkan_on_other_card: 1 when the last card opened is another than the first.
   The first may still be asked for. port_vulkan_again: a present's end, by the game's
   thread: opens the device again when it is time to try.
   port_vulkan_loss_counts: devices lost, opened again, tries that failed */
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
/* Combined counts for shapes and pipelines at a draw: lookups, entries skipped
   for a different hash, and entries with a matching hash. */
void __cdecl port_vulkan_lookup_counts(unsigned long long counts[3]);
/* a level's shapes worked out from its materials and made ahead, some after its first frame */
struct port_vulkan_level_counts
{
	unsigned long levels;        /* since the start, as is unused; the rest are the last level's */
	unsigned long shapes;        /* the passes told of, each with a shape's key */
	unsigned long had;           /* of them on the host device already */
	unsigned long told;          /* different shapes put on the list */
	unsigned long over;          /* passes left out: the list full */
	unsigned long made, in_time; /* made ahead, and of them before the game went on */
	unsigned long walk, waited;  /* Both times start when level preparation begins, in microseconds.
	                                walk ends after the device builds the list of shapes.
	                                waited includes the wait for priority pipelines. */
	unsigned long met, taken;    /* the shapes a draw then wanted that were on the list, and found made */
	unsigned long own;           /* attempts to build pipelines at draws in this level, including failures */
	unsigned long stood;         /* shapes drawn with an open one until their own was made */
	unsigned long standing;      /* and those still drawn so */
	unsigned long unused;        /* made for an earlier level and given back undrawn */
};
void __cdecl port_vulkan_level_counts(struct port_vulkan_level_counts *out);
/* pipelines made ahead of a level and undrawn when the next one
   came: taken by that one, kept behind it for a later one */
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
/* the shapes of the game's own passes (graphics_own.c): put on
   the list at the start, made, taken by a draw */
void __cdecl port_vulkan_own_counts(unsigned long counts[3]);
/* pipelines given back after a draw, given back undrawn, made
   again after they went; those there now that a draw used, and those made
   ahead that none has asked for yet */
void __cdecl port_vulkan_pipeline_counts(unsigned long counts[5]);
/* Returns 1 if the last draw state sent to the card still names a released
   pipeline. The test expects 0. */
int __cdecl port_vulkan_state_stale(void);
/* Counts unused shapes the backend still holds after releasing a shape
   the level is more likely to draw. The test expects 0. */
int __cdecl port_vulkan_out_of_turn(void);
/* what the backend counted of its pixel stage: pixel_counts.h names each place */
void __cdecl port_vulkan_pixel_counts(unsigned long counts[PORT_VULKAN_PIXEL_COUNTS]);
/* the shapes drawn with, the shaders the host device refused, and the shapes past the backend's room for them */
void __cdecl port_vulkan_shader_counts(unsigned long counts[3]);
/* the shaders written for a draw that made its pipeline itself: none for a pipeline made ahead */
unsigned long __cdecl port_vulkan_shaders_written(void);
/* of the shapes drawn with, how many blend the pixel with the target's in
   their own shader (port_shader_key's blend) */
unsigned long __cdecl port_vulkan_blending_shapes(void);
/* of the shapes drawn with, how many test the depth early (port_shader_key's depth_read) */
unsigned long __cdecl port_vulkan_depth_reading_shapes(void);
/* Reports how Vulkan waits for visibility results and for room to reuse
   texture memory. It also groups waits for all submitted work by cause.

   settles counts visibility query reads. Index 0 means the result is ready.
   Index 1 means the read waits for just the submission that contains the query.
   Index 2 means it waits for all submitted work.

   lets counts textures released to make room for others. The same indices
   apply, with 0 meaning no draw still reads the texture. Index 3 counts
   textures an unfinished draw may still read. This count must stay zero.

   For each cause, names gives its name, drains gives the number of waits
   for all submitted work and milliseconds gives their total time.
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
/* whether the backend counts its draws' pixels exactly (the host device's
   precise occlusion queries; without them a query may give any number
   above 0 for a draw with a pixel that passed), for the notes */
int __cdecl port_vulkan_queries_precise(void);

#ifdef __cplusplus
}
#endif
#endif
