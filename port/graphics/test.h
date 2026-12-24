/* port/graphics/test.h: what the headless graphics device's test programs
   share. The tests are compiled the way the game's objects are (Microsoft
   ABI, the platform layer's <xtl.h>), so every call goes through the
   game's own declaration and symbol. Each check prints one line,
   "PASS <call> <what>" or "FAIL <call> <what>", which
   port/graphics/test.py counts per call. */
#ifndef PORT_GRAPHICS_TEST_H
#define PORT_GRAPHICS_TEST_H

#include <xtl.h>

extern "C" int __cdecl printf(const char *format, ...);
extern "C" int __cdecl usleep(unsigned int microseconds);

static int test_failures;

/* the end of a test's main: the backend gives its device back here, as the
   game's exit has it do, before any exit-time function runs (graphics.h) */
extern "C" void __cdecl port_vulkan_end(void);
static inline int test_end(void)
{
	port_vulkan_end();
	return test_failures != 0;
}

#define TEST_CHECK(call, what, condition) \
	do { \
		if (condition) \
			printf("PASS %s %s\n", call, what); \
		else \
		{ \
			printf("FAIL %s %s (line %d)\n", call, what, __LINE__); \
			test_failures++; \
		} \
	} while (0)

/* writes a pattern over a block and reads it back (memory the game will
   write must be real) */
static inline bool test_writable(void *block, unsigned long size, unsigned char seed)
{
	unsigned char *bytes = (unsigned char *)block;
	unsigned long i;
	if (!block)
		return false;
	for (i = 0; i < size; i++)
		bytes[i] = (unsigned char)(seed + i * 7);
	for (i = 0; i < size; i++)
		if (bytes[i] != (unsigned char)(seed + i * 7))
			return false;
	return true;
}

/* the namespace the game declares itself (push_buffer_reserve.cpp,
   render_filters_and_visibility.cpp, render_device.cpp, fullscreen_passes.cpp) */
namespace D3D
{
	struct CDevice
	{
		void LazySetStateVB(DWORD value);
		static DWORD m_PushSegmentSize;
	};

	DWORD WINAPI SetFence(DWORD flags);
	DWORD volatile *WINAPI MakeRequestedSpace(DWORD fallback_size, DWORD requested_size);
	void __stdcall BlockOnResource(D3DResource *resource);
	namespace PixelJar
	{
		void __stdcall FindSurfaceWithinTexture(D3DPixelContainer *container, D3DCUBEMAP_FACES face, unsigned int level,
			BYTE **bits, DWORD *pitch, DWORD *width, DWORD *height, DWORD *slice);
	}
}

/* texture_creation.cpp */
extern "C" VOID WINAPI XGSetPaletteHeader(D3DPALETTESIZE, IDirect3DPalette8 *, UINT);

/* the device's video memory in use (a host C call of the device's own) */
extern "C" void __cdecl port_video_usage(unsigned int *used, unsigned int *free_bytes);
extern "C" int __cdecl port_video_has_write_combined_view(void);
/* a block of the device's video memory at its cached view, and the
   physical address the game keeps for it (graphics.h) */
extern "C" void *__cdecl port_video_alloc(unsigned int size, unsigned int alignment);
extern "C" unsigned long __cdecl port_video_physical(void const *pointer);
/* the draws from vertex streams: drawn, vertices read, not drawn */
extern "C" void __cdecl port_stream_counts(unsigned long *drawn, unsigned long *vertices, unsigned long *undrawn);
/* round 352: vertices of draws through indices taken from the draw's own
   earlier run of the same index, those run again by the vertex plan's
   check, those that differed */
extern "C" void __cdecl port_stream_reuse_counts(unsigned long *reused, unsigned long *checked,
	unsigned long *different);
/* round 357: runs of four vertices at once, and the vertices they ran */
extern "C" void __cdecl port_program_four_counts(unsigned long *runs, unsigned long *lanes);
/* round 358: the four-lane runs' scalar steps on all lanes at once and
   lane by lane; the stream draws whose reads were worked out once, the
   vertices the stream plan's check read both ways, those that differed */
extern "C" void __cdecl port_program_wide_counts(unsigned long *wide, unsigned long *lanes);
extern "C" void __cdecl port_stream_plan_counts(unsigned long *draws, unsigned long *checked,
	unsigned long *different);
/* round 368: the vertex blocks whose attributes were read straight into the
   vertex stage's rows; with its check, the vertices read both ways, those
   that differed */
extern "C" void __cdecl port_stream_rows_counts(unsigned long *blocks, unsigned long *checked,
	unsigned long *different);
/* round 368: the blocks run by their program's own code, the programs
   written, found again, refused, and with its check the blocks compared
   with the loops and different */
extern "C" void __cdecl port_program_code_counts(unsigned long counts[6]);

/* the frame's pixels (host C calls of the device's own, graphics.h):
   "headless" or "vulkan: <host device>"; the back buffer's pixels as the
   backend holds them (width * 4 bytes a row), returning the bytes written;
   and the target layer's eight counts (clears in memory, clears by the
   drawing backend, clears not drawn, copies to its image, copies back,
   frame files written, frames checked against the memory, frames that
   differed); the depth and stencil buffer's words as the backend holds
   them (width words a row) and its five counts (clears in memory, by the
   backend, not done, depth buffers checked against the memory, and
   different); and the draws' seven counts (primitives drawn in memory,
   by the backend, not drawn, triangles, pixels drawn in memory, vertices
   through the vertex stage, program operations it did not know, frames
   the check found one step apart in a few blended pixels, push words read
   and passed over) */
extern "C" char const *__cdecl port_backend_name(void);
/* round 373: 1 with the backend's check on (graphics.h) */
extern "C" int __cdecl port_vulkan_checking(void);
extern "C" int __cdecl port_vulkan_on(void);
/* round 375: the presents of frames left out whose draws went to the host device there */
extern "C" unsigned long __cdecl port_vulkan_given_left_out(void);
/* round 376: the host's device lost: whether it is, and how many were lost,
   opened again, and tries that failed (graphics_vulkan.c) */
extern "C" int __cdecl port_vulkan_lost(void);
extern "C" int __cdecl port_vulkan_away(void);
extern "C" void __cdecl port_vulkan_loss_counts(unsigned long counts[3]);
/* and the frames not shown because one was lost in them (graphics_target.c) */
extern "C" unsigned long __cdecl port_frames_kept_back(void);
/* round 344: whether the device takes a surface's header as a depth target (1) and as a colour target (2) */
extern "C" int __cdecl port_surface_taken(void const *surface);
extern "C" unsigned int __cdecl port_backend_read_back_buffer(unsigned char *pixels, unsigned int room);
extern "C" void __cdecl port_backend_counts(unsigned long counts[8]);
extern "C" unsigned int __cdecl port_backend_read_depth_buffer(unsigned char *words, unsigned int room);
extern "C" void __cdecl port_backend_depth_counts(unsigned long counts[5]);
extern "C" void __cdecl port_backend_draw_counts(unsigned long counts[10]);
/* the drawing backend's images dropped, their pixels not copied back,
   when the game handed their memory on (the page-protection call;
   graphics.h) */
extern "C" unsigned long __cdecl port_vulkan_images_dropped(void);
/* round 343: draws with a flat texture read as a cube map, a volume read
   as flat, a flat texture read as a volume; pixels read from a volume (in
   memory) */
extern "C" void __cdecl port_pixel_kind_counts(unsigned long counts[7]);
/* round 346: with no depth test, the triangles cut at the eye's plane,
   and those left out with a corner of no finite place */
extern "C" void __cdecl port_eye_counts(unsigned long counts[2]);
/* round 347: the draws and clears on a swizzled target the notes count
   under its shape (0 and 0 for a shape not met) */
extern "C" void __cdecl port_swizzled_shape_counts(DWORD width, DWORD height, unsigned long counts[2]);
/* round 348: primitives drawn and clears done on swizzled targets by the
   drawing backend, by the software path alone; with the check, the
   backend's images of them compared with the memory at a presented frame,
   those that differed, those one step apart in a byte at most */
extern "C" void __cdecl port_swizzled_counts(unsigned long counts[7]);
/* round 369: the copies of a swizzled target into rows made in the
   software path's queue, the frame file's frames copied in the queue, and
   with the copies' check those compared and those that differed */
extern "C" void __cdecl port_queued_copy_counts(unsigned long counts[4]);
/* round 370: the locks and busy tests that waited for their memory's queued
   draws alone, compared and different with the check */
extern "C" void __cdecl port_resource_wait_counts(unsigned long counts[3]);
/* round 370: the triangles left out as they lie outside the draw's
   rectangle and the draws not made as all of theirs do; the switch of it
   set (0 or 1), returning what it was */
extern "C" void __cdecl port_outside_counts_of(unsigned long counts[2]);
extern "C" int __cdecl port_outside_choose(int mode);
/* the pixel stage shapes the drawing backend's host device took as
   shaders, refused, and those past its room (graphics.h) */
extern "C" void __cdecl port_vulkan_shader_counts(unsigned long counts[3]);
/* whether the drawing backend is on and its pixel stage weighs a pixel's
   colours in the software path's steps, so every draw goes through that
   stage (graphics.h) */
extern "C" int __cdecl port_vulkan_weighs(void);
/* how many of those shapes blend a pixel with the target's themselves
   (graphics_vulkan.c; 0 where the host device's blend unit blends) */
extern "C" unsigned long __cdecl port_vulkan_blending_shapes(void);
/* round 355: how many test the depth early, before the pixel's colours
   (graphics_vulkan.c; 0 on the headless device and with
   HALO2_PORT_VULKAN_DEPTH_READ=0) */
extern "C" unsigned long __cdecl port_vulkan_depth_reading_shapes(void);
/* the backend's pixel stage: its draws, those it left to the software
   path (by reason), its textures, samplers and pipelines, and the check's
   pixels and frames by how far apart (graphics.h; the same count) */
#define PORT_VULKAN_PIXEL_COUNTS 31
extern "C" void __cdecl port_vulkan_pixel_counts(unsigned long counts[PORT_VULKAN_PIXEL_COUNTS]);
/* round 351: the targets that share memory (graphics.h): images parked
   with their pixels carried, images filled over carried bytes, times
   carried bytes came to the memory, parked images taken up again, targets
   not filled because their first use cleared all of them, copies of a
   target made for a draw into it that reads it as a texture, times a
   ring's part was used up and the commands went on without a wait */
extern "C" void __cdecl port_vulkan_carry_counts(unsigned long counts[7]);
/* round 352: depth buffers made colour bytes on the host device for a
   draw that reads them as a texture, such reads left to the memory */
extern "C" void __cdecl port_vulkan_depth_colour_counts(unsigned long counts[2]);
/* round 353: shadow maps' raw depths made on the host device, such reads
   left to the memory, raw depths and depth words read again unchanged */
extern "C" void __cdecl port_vulkan_shadow_raw_counts(unsigned long counts[4]);
extern "C" unsigned long __cdecl port_vulkan_depth_carried(void);
/* what a card may lack: compute shaders on its drawing queue, and the exact count of a visibility test's pixels */
extern "C" int __cdecl port_vulkan_computes(void);
extern "C" int __cdecl port_vulkan_queries_precise(void);
/* round 352: textures compared with their kept copy at a draw, of them
   found changed, textures with no copy (hashed), bytes kept */
extern "C" void __cdecl port_vulkan_texture_compare_counts(unsigned long counts[4]);
/* round 357: the textures' compares the memory's epoch left out, with its
   check (HALO2_PORT_VULKAN_TEXTURE_EPOCH=check) those it would leave out
   and of them with a change, and the epoch (graphics.h) */
extern "C" void __cdecl port_vulkan_texture_epoch_counts(unsigned long long counts[4]);
/* round 362: the busy tests of a texture or a surface that marked its own
   memory, the kept textures all marks marked, the busy tests of a header
   of type 0 and of any other kind that moved the whole epoch, and those
   of a header of type 0 that marked its first page alone (graphics.h) */
extern "C" void __cdecl port_busy_counts(unsigned long long counts[5]);
/* round 363: what port_host_fault_stack gave the device's vertical blank
   thread and its frame file's writer thread (1 an alternate signal stack,
   0 none, -1 the thread not run yet; graphics.h) */
extern "C" int __cdecl port_vblank_fault_stack(void);
/* round 375: around a call that may wait for the host, and what was held back (graphics_device.c) */
extern "C" void __cdecl port_stop_begin(void);
extern "C" void __cdecl port_stop_end(void);
struct port_stop_counts
{
	unsigned long stops, held, sleeps;
};
extern "C" void __cdecl port_stop_counts_get(struct port_stop_counts *out);
extern "C" int __cdecl port_frame_writer_fault_stack(void);
/* round 359: the triangles' levels of detail on the flat stages alone
   (HALO2_PORT_VULKAN_FLAT_LODS) and with its check, compared */
extern "C" void __cdecl port_vulkan_flat_lod_counts(unsigned long long counts[5]);
extern "C" void __cdecl port_vulkan_texture_byte_counts(unsigned long long counts[4]);
extern "C" void __cdecl port_vulkan_texture_four_counts(unsigned long long counts[2]);   /* round 372 */
extern "C" void __cdecl port_vulkan_texture_room_counts(unsigned long long counts[4]);   /* round 374 */
/* round 367: the record's planes for the stages read alone
   (HALO2_PORT_VULKAN_RECORD_PLANES): made, stages made, stages left out,
   handed to lane 2's call, with the check compared and different */
extern "C" void __cdecl port_vulkan_record_plane_counts(unsigned long long counts[6]);
/* round 368: a triangle's corners and record in one pass
   (HALO2_PORT_VULKAN_RECORD_WIDE): written so, one number at a time, with
   the check compared and different */
extern "C" void __cdecl port_vulkan_record_wide_counts(unsigned long long counts[4]);
/* round 373: the draws made from their triangles' places (graphics.h) */
extern "C" void __cdecl port_target_places_counts(unsigned long counts[5]);
/* round 373: the shapes kept from run to run (graphics_vulkan.c) */
extern "C" void __cdecl port_vulkan_shapes_counts(unsigned long counts[5]);
/* round 364: the texture table's hint (HALO2_PORT_VULKAN_TEXTURE_HINT): found
   through it, searched, with the check compared and different */
extern "C" void __cdecl port_vulkan_texture_hint_counts(unsigned long long counts[4]);
/* round 365: the pixel stage's descriptor sets (HALO2_PORT_VULKAN_SETS_KEPT):
   made, kept sets taken again, pools reset */
extern "C" void __cdecl port_vulkan_set_counts(unsigned long long counts[3]);
/* round 365: the pixel stage's state commands (HALO2_PORT_VULKAN_STATE_KEPT):
   recorded, left out as already recorded */
extern "C" void __cdecl port_vulkan_state_counts(unsigned long long counts[2]);
/* round 371: draws made as one with the draw before them
   (HALO2_PORT_VULKAN_MERGE): draw commands given, draws added, their
   triangles; and the switch */
extern "C" void __cdecl port_vulkan_merge_counts(unsigned long long counts[3]);
extern "C" int __cdecl port_vulkan_merge_choose(int mode);
extern "C" int __cdecl port_vulkan_first_lane(void);
extern "C" unsigned long __cdecl port_vulkan_subgroup_lanes(void);
/* the visibility tests: ended, read, read with the check's two counts
   apart, the largest difference, the backend's queries made, read and
   lost, ended with no clear before, and (round 371) ended in a frame
   left out, read with the last count known (graphics.h; the same count) */
#define PORT_VISIBILITY_COUNTS 10
extern "C" void __cdecl port_visibility_counts(unsigned long counts[PORT_VISIBILITY_COUNTS]);
/* round 371: the frames left out (graphics.h, graphics_frames.c) */
extern "C" int port_frame_left_out;
struct port_frames_counts
{
	unsigned long drawn, left_out, draws, clears, kept;
};
extern "C" void __cdecl port_frames_counts_of(port_frames_counts *out);
extern "C" void __cdecl port_frames_choose(char const *value, int visibility_wait);
/* round 372: how the reads of a visibility test's count went on the
   backend (0 found finished, 1 its submission waited for, 2 everything
   given waited for), and the waits for everything by what asked, the
   visibility tests' the third (graphics.h, graphics_vulkan.c) */
#define PORT_VULKAN_SETTLES 3
#define PORT_VULKAN_DRAINS 11
struct port_vulkan_waits
{
	unsigned long settles[PORT_VULKAN_SETTLES], lets[PORT_VULKAN_SETTLES + 1];
	char const *names[PORT_VULKAN_DRAINS];
	unsigned long drains[PORT_VULKAN_DRAINS], milliseconds[PORT_VULKAN_DRAINS];
};
extern "C" void __cdecl port_vulkan_waits_of(port_vulkan_waits *out);

/* round 350: the window (port/window), which the device hands each
   presented frame (graphics_target.c, port_window_frame). A frame test
   prints its state at the end, before its "done" line: "window <state>
   <frames shown> <width> <height> <scale> <loaded>" (state 0 off, 1
   open, 2 failed, 3 closed; loaded 1 when the window library's file is
   in the process's memory map); test.py checks that it is off with no
   frame shown and nothing loaded in every run without the switch, and in
   its window runs (the library's dummy driver, no display) that it
   showed every presented frame */
#include "../window/window.h"
extern "C" void *__cdecl fopen(const char *path, const char *mode);
extern "C" char *__cdecl fgets(char *line, int size, void *file);
extern "C" int __cdecl fclose(void *file);
static inline int test_window_library_loaded(void)
{
	char line[512];
	int loaded = 0;
	void *maps = fopen("/proc/self/maps", "r");
	if (!maps)
		return -1;
	while (fgets(line, sizeof(line), maps))
	{
		const char *at;
		for (at = line; *at; at++)
			if (at[0] == 'l' && at[1] == 'i' && at[2] == 'b' && at[3] == 'S' && at[4] == 'D' && at[5] == 'L' &&
				at[6] == '2')
				loaded = 1;
	}
	fclose(maps);
	return loaded;
}
/* round 365: the device's calls of the window's answer within a long
   frame made (the window wanted at the last present) and left out (not
   wanted): "window answers <made> <left out>" */
extern "C" void __cdecl port_target_window_answer_counts(unsigned long long counts[2]);
static inline void test_window_line(void)
{
	struct port_window_status status;
	unsigned long long answers[2] = {0, 0};
	port_window_read_status(&status);
	printf("window %d %lu %u %u %u %d\n", status.state, status.frames, status.width, status.height, status.scale,
		test_window_library_loaded());
	port_target_window_answer_counts(answers);
	printf("window answers %llu %llu\n", answers[0], answers[1]);
}

#endif
