/* port/graphics/graphics_target.h declares color targets, depth buffers and the clear (graphics_target.c), a draw's way
   to the path that draws it (graphics_target_draw.c) and the present (graphics_present.c).

   It also declares what keeps the game's memory, the queued software draws and the drawing backend's images in step.
   port_raster_wait waits for the queued draws. port_memory_epoch moves on when the memory under a texture may change.
   port_target_memory_access brings the backend's pixels to the memory. port_target_counts holds the counts for the
   notes and the tests. */
#ifndef PORT_GRAPHICS_TARGET_H
#define PORT_GRAPHICS_TARGET_H

#include "graphics_pixel.h"

/* ---- the waits for the queued software draws ---- */

/* the steps of the device that wait until every queued draw is drawn. The waits are counted by step, for the notes */
enum
{
	PORT_STEP_LOCK,         /* a lock of a texture, a cube map's face or a volume */
	PORT_STEP_PALETTE,      /* a palette's lock */
	PORT_STEP_BUSY_VERTEX,  /* a busy test through a header of kind 0 (the geometry cache's blocks) */
	PORT_STEP_BUSY,         /* a busy test of a header whose memory the device cannot size */
	PORT_STEP_BLOCK,        /* the waits for a resource */
	PORT_STEP_DEVICE,       /* the device's own busy test */
	PORT_STEP_CALLBACK,     /* a callback the game put among its draws */
	PORT_STEP_FREE,         /* a resource's memory given back */
	PORT_STEP_CLEAR,        /* a software clear the queue did not take */
	PORT_STEP_SWIZZLED,     /* a swizzled target's copies the queue did not take */
	PORT_STEP_VISIBILITY,   /* a visibility test's draw drawn at once */
	PORT_STEP_FRAME,        /* frame file and window copies the queue does not take, and the app's pause */
	PORT_STEP_CHECK,        /* checks and buffer reads for tests, frame captures and the window */
	PORT_STEP_BACKEND,      /* the drawing backend, before it reads or writes the memory */
	PORT_STEPS
};
void port_raster_wait(int step);
/* each step's waits, those of 20 microseconds or more (one that finds nothing queued takes less), and their nanoseconds
   in all. The time is read where graphics timing is on, including for slow frames and the Android app's report, but never
   for PORT_STEP_BACKEND, whose waits are several a draw with nothing queued */
struct port_step_counts
{
	unsigned long waits[PORT_STEPS], longer[PORT_STEPS];
	unsigned long long ns[PORT_STEPS];
};
void port_raster_wait_counts(struct port_step_counts *out);
/* the window answers its waiting events within a long frame (port/window's port_window_answer): asked by the device's
   draws and push runs, and done only where the window was wanted at the last present (graphics_present.c) */
void port_target_window_answer(void);

/* ---- the memory's epoch ---- */

/* A count that moves on wherever the game's memory under a texture may change: where the game may write it (a lock or
   an unlock, a busy test of the device or of a resource whose memory is not known, a block on a resource, a callback
   run), and where the device does (a software draw or clear, a swizzled copy given back, the backend's images and
   carried bytes brought to the memory).

   Between two of these a busy test can mark individual textures for comparison again (port_memory_changes_of).
   Otherwise the Vulkan backend compares a texture's bytes with its kept copy once an epoch, not at every draw.
   Presenting a frame does not by itself move the epoch. A successful call to port_vk_download does.
   The game locks textures for direct pixel updates. The texture cache loads new levels into reserved
   memory and checks whether old textures are busy before reusing their memory. */
extern unsigned long port_memory_epoch;
void port_memory_changes(void);
/* the same for some memory alone, by a busy test of the resource it belongs to (graphics_resources.c's
   port_busy_memory): the kept textures whose bytes or palette lie there are compared again at their next draw, and the
   others keep their epoch. How many were marked. A mark stays until that compare, so a write of the game's at any time
   before the draw is seen */
unsigned port_memory_changes_of(void const *bits, size_t bytes);

/* ---- targets ---- */

/* whether the draw (clear 0) or the clear (1) the game asks for now is passed over, as the frame is left out
   (graphics_target.c). It is asked in a drawn frame too while port_frames_fewer is set. The answer is 0.
   It records requests for supported color targets except the linear front and back buffers. */
int port_target_passed(int clear);
/* a target the device can work on: a colour target with 32 bits a pixel, or the depth and stencil buffer */
struct port_target
{
	DWORD physical;    /* the surface's data word: where its pixels are */
	BYTE *bits;        /* the cached view of them */
	DWORD width, height;
	DWORD pitch;       /* bytes from one row to the next */
	DWORD format;      /* The format used for drawing. Swizzled colors use their linear format.
                           Shadow maps use PORT_DEPTH_FORMAT. */
	int depth;         /* 1 for the depth and stencil buffer */
	/* A swizzled color target holds its pixels in bitmap_get_swizzled_offsets's order in game memory and
	   the backend's carry buffer. The backend's image, staging buffer and kept copy and the software path's
	   copy use rows of pitch (width * 4). */
	int swizzled;
};
/* the depth and stencil format the device works on, which render_device_create_basic asks for, and
   render_device_configure too unless the low byte of g_runtime_device_configuration.flags is set (then 0x2b,
   the floating-point depth,
   which the device only counts). back_buffer_swap reads it at 4 bytes a pixel */
#define PORT_DEPTH_FORMAT 0x2a
/* a depth word: the depth in the top 24 bits, the stencil in the low 8, as the public register descriptions of the
   graphics unit have it */
#define PORT_DEPTH_MAX 0xffffffu
#define PORT_DEPTH_WORD(depth, stencil) (((DWORD)(depth) << 8) | ((DWORD)(stencil) & 0xffu))
/* the 24-bit depth of a clear's depth value (0 to 1, the nearest step) */
DWORD port_depth_of(float z);
/* the colour target in rows that a surface's header describes; 0 when the device cannot work on it (another format, or
   memory where no target may be) */
int port_target_describe(struct D3DPixelContainer const *surface, struct port_target *out);
/* the same for a depth and stencil buffer: that format, or the game's shadow map (PORT_SHADOW_FORMAT) */
int port_depth_describe(struct D3DPixelContainer const *surface, struct port_target *out);
/* a draw into the render target, within the viewport: in the memory, or by the drawing backend on its image. It has
   COUNT corners, named in ORDER by their numbers among its different vertices, USED of them (NULL: each once, in a row).
   The vertices' array has ROOM for so many, and the call may write to all of it */
void port_target_draw(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count);
/* whether a draw's triangles may be made from its different vertices (HALO2_PORT_PLACES) */
int port_target_places_on(void);
/* Returns 1 if port_target_draw accepts unfinished vertices for a draw of COUNT corners.
   The places check requires complete vertices even though it first assembles triangles by vertex index.
   The vertices may otherwise come with x, y, z and w alone when this returns 1 (port_vertices_unfinished).
   port_target_draw itself works out the other results of those that it needs. */
int port_target_takes_unfinished(D3DPRIMITIVETYPE primitive, unsigned count);
/* D3DDevice_Clear on the render target and the depth target, within the viewport: the colour part (flags 0xf0, or some
   of its bits), the depth (flag 1) and the stencil (flag 2) */
void port_target_clear(DWORD flags, D3DCOLOR color, float z, DWORD stencil);
/* Bring the drawing backend's newer pixels of a resource to its memory. Call it when the game is about to read or write
   that memory itself. The memory then counts as newer than the backend's images over it, except with the check, where
   it is never behind. Does nothing with the backend off. why is PORT_DOWNLOAD_LOCK or PORT_DOWNLOAD_FIND */
void port_target_memory_access(struct D3DPixelContainer const *container, int why);
/* what asked for a copy of an image's pixels back to the memory */
enum port_download_why
{
	PORT_DOWNLOAD_LOCK,     /* a lock of a texture level or surface (graphics_resources.c's port_lock) */
	PORT_DOWNLOAD_FIND,     /* the surface found within a texture (screen_overlay_draw, exposure_histogram_read_back) */
	PORT_DOWNLOAD_CLEAR,    /* a clear of some channels, done in memory */
	PORT_DOWNLOAD_SOFTWARE, /* a draw the software path took (its target, its depth buffer) */
	PORT_DOWNLOAD_SWIZZLED, /* a swizzled target's copy in rows */
	PORT_DOWNLOAD_TEXTURE,  /* a texture read from a target's memory (the software path's, or the backend's) */
	PORT_DOWNLOAD_RETIRED,  /* an image that gives way to another target over its memory, or goes with its card */
	PORT_DOWNLOAD_ROOM,     /* the same, the table full: the image unused for longest */
	PORT_DOWNLOAD_REASONS
};
/* Give the finished picture in the back buffer to the window and the frame file. D3DDevice_Swap calls this
   as a frame ends. A skipped frame has no new picture. It still submits Vulkan work on targets the game
   keeps, answers window events and can deliver pending copies of an earlier picture. */
void port_target_present(void);
/* the device is released: discard all the backend's target images and carried bytes */
void port_target_forget_all(void);
/* Discards every active or parked backend image that covers this address, along with its carried bytes.
   An image is parked when another target takes over its memory. Its newer pixels are then carried in a buffer of the
   backend or copied to the game's memory (vulkan/shared_memory.h).
   The game is freeing the block of video memory. */
void port_target_forget(void const *memory);

/* ---- what the target layer has done so far ---- */

struct port_target_counts
{
	unsigned long software_clears;   /* done in the device's memory */
	unsigned long backend_clears;    /* done by the drawing backend on its image */
	unsigned long uncleared;         /* No color requested, an unsupported target or no memory for its row copy. */
	unsigned long uploads;           /* memory to the backend's image */
	unsigned long downloads;         /* the backend's image to memory */
	unsigned long downloads_by[PORT_DOWNLOAD_REASONS]; /* of them, by what asked */
	unsigned long frames_written;    /* Frame captures, including notes alone and captures waiting for pixels or the writer. */
	unsigned long frames_checked;    /* the check: frames whose image was compared with the memory */
	unsigned long frames_different;  /* and how many of them differed by more than one step in a byte */
	unsigned long frames_one_step_off;       /* Frames with differences of at most one step per byte in at most
	                                    width * height / 10000 + 1 pixels. Blended colors can round in
	                                    opposite directions, but the check counts all such differences. */
	/* the depth and stencil buffer */
	unsigned long depth_software_clears;   /* done in the device's memory */
	unsigned long depth_backend_clears;    /* done by the drawing backend on its image */
	unsigned long depth_uncleared;         /* no depth target, or one the device cannot work on */
	unsigned long depth_checked;           /* the check: depth images compared with the memory */
	unsigned long depth_different;         /* and how many differed by more than one depth step or in the stencil */
	/* drawing */
	unsigned long software_draws;          /* Software draws, including checks of backend draws and
                                           failed swizzled allocations. Excludes checks of draws
                                           dropped outside the rectangle. */
	unsigned long backend_draws;           /* drawn by the drawing backend on its image */
	unsigned long undrawn;                 /* no program, no memory, no target the device works on, or a kind not drawn */
	unsigned long triangles;               /* triangles after culling, before the guard and viewport cuts */
	unsigned long pixels;                  /* pixels that pass the software rasterizer's tests, excluding those
	                                          still counted by port_raster_queued_pixels */
	unsigned long line_draws, point_draws; /* draws of lines and of points (each line or point two triangles) */
	/* memory the game hands on (port_vulkan_handed_on) */
	unsigned long memory_handed_on;        /* its page-protection calls that the backend heard */
	unsigned long images_dropped;          /* the backend's active images dropped then, not copied back */
	unsigned long images_dropped_newer;    /* of them, those whose pixels were newer than the memory */
	/* swizzled colour targets */
	unsigned long swizzled_draws, swizzled_clears;       /* draws requested and clears done on one */
	unsigned long swizzled_backend_draws, swizzled_backend_clears;   /* of them, by the backend on its image */
	/* the check (port_vulkan_check_swizzled): the backend's images of them compared with the memory at a presented
	   frame, those more than one step apart in a byte, and those one step apart at most */
	unsigned long swizzled_checked, swizzled_different, swizzled_near;
	/* the first eight shapes met, so that a run's notes say which of the game's swizzled targets it used */
	struct port_swizzled_shape
	{
		DWORD width, height;
		unsigned long draws, clears;
	} swizzled_shapes[8];
	/* the software path's queue */
	unsigned long raster_waits;            /* the device's waits for every queued draw (port_raster_wait) */
	unsigned long swizzled_queued;         /* swizzled targets' copies into rows made in it */
	unsigned long frames_queued;           /* the frame file's frames copied in it */
	/* HALO2_PORT_SWIZZLED_QUEUE=check counts comparisons of the rows with swizzled memory after a queued
	   copy in either direction. The second count records comparisons that find a difference. */
	unsigned long swizzled_queue_checked, swizzled_queue_different;
	/* HALO2_PORT_FRAME_FILE_QUEUE=check: the queued frames compared with the memory after a wait, and those that
	   differed */
	unsigned long frames_queue_checked, frames_queue_different;
};
extern struct port_target_counts port_target_counts;

#endif
