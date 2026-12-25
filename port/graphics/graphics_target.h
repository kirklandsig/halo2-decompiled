/* port/graphics/graphics_target.h: colour targets, depth buffers and the clear (graphics_target.c), a draw's way to
   the path that draws it (graphics_target_draw.c) and the present (graphics_present.c), with what keeps the game's
   memory and the drawing backend's images in step. */
#ifndef PORT_GRAPHICS_TARGET_H
#define PORT_GRAPHICS_TARGET_H

#include "graphics_pixel.h"

/* the wait with the step that asks for it, so the notes say which of the
   device's steps still wait for every queued draw, how many of those waits were
   long, and what they cost (port_raster_wait_counts; the time is read only
   where the frame times' file or the frame file's notes are asked for, and
   never for the drawing backend's own waits, several a draw with nothing
   queued) */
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
	PORT_STEP_FRAME,        /* the frame file's and the window's frames the queue did not take */
	PORT_STEP_CHECK,        /* the checks, and the tests' own reads */
	PORT_STEP_BACKEND,      /* the drawing backend, before it reads or writes the memory */
	PORT_STEPS
};
void port_raster_wait(int step);
/* each step's waits, those of 20 microseconds or more (a wait that finds
   nothing queued takes less), and their nanoseconds in all */
struct port_step_counts
{
	unsigned long waits[PORT_STEPS], longer[PORT_STEPS];
	unsigned long long ns[PORT_STEPS];
};
void port_raster_wait_counts(struct port_step_counts *out);
/* the window's answer within a long frame (port/window's
   port_window_answer) from the device's draws and push runs, made only
   while the window was wanted at the last present (graphics_present.c) */
void port_target_window_answer(void);
/* the memory's epoch, a count port_memory_changes moves on at every point where the game's memory
   under a texture may change: where the game may write it (a lock or an unlock, a resource's or the
   device's busy test, a block on a resource, a callback run) and where the device writes it (a
   software draw or clear, the swizzled copy given back, the backend's images and carried bytes
   brought to the memory). A game that writes memory a pending draw reads only after one of those
   waits, as the console needs, changes no texture between two of them, so the Vulkan backend
   compares a texture's bytes with its kept copy once an epoch, not at every draw. A present does
   not move it: every write of the game's own into a texture's memory follows a lock in the same
   function, and memory that gets a new texture was tested for busy when the old one went */
extern unsigned long port_memory_epoch;
void port_memory_changes(void);
/* the epoch moves for the memory from bits for bytes alone: the kept textures over it (their bytes
   or their palette's) are compared again at their next draw, whatever the epoch, and the others
   keep theirs; how many it marked. A resource's busy test calls it for the tested texture's or
   surface's own memory (graphics_resources.c's port_busy_memory). It holds where the game writes,
   after the test, only the tested resource's memory until the next of the other waits; a mark stays
   on a texture until its next compare, so a write made any time after the test and before the
   texture's next draw is seen at that draw */
unsigned port_memory_changes_of(void const *bits, size_t bytes);
/* in a frame left out: whether the draw (clear 0) or the clear (1) the
   game asks for now is passed over (graphics_target.c); counted. Asked in
   a drawn frame too while port_frames_fewer is set: the target is noted as
   one drawn frames draw into, and the answer is 0 */
int port_target_passed(int clear);
/* a target the device can work on: a linear surface of 32-bit pixels in
   the device's video memory: a colour target (the back buffer and the
   game's views of it, frame_buffers_create) or the depth and stencil buffer
   (format 0x2a: a 24-bit depth above an 8-bit stencil in each word) */
struct port_target
{
	DWORD physical;    /* the data word: where its pixels are */
	BYTE *bits;        /* the cached view of them */
	DWORD width, height;
	DWORD pitch;       /* bytes from one row to the next */
	DWORD format;      /* the device format */
	int depth;         /* 1 for the depth and stencil buffer */
	/* a swizzled colour target (graphics_target.c): its memory holds the pixels in
	   bitmap_get_swizzled_offsets's order, and everything else (the drawing
	   backend's image, its buffer and its kept copy, the software path's copy)
	   holds them in rows of pitch (width * 4) */
	int swizzled;
};
/* the depth and stencil format the device works on: 0x2a, the one render_device_create_basic asks for and
   render_device_configure asks for unless g_runtime_device_configuration.flags is set (then 0x2b, the
   floating-point depth, which the device counts only) */
#define PORT_DEPTH_FORMAT 0x2a
/* a depth word: the depth in the top 24 bits, the stencil in the low 8 */
#define PORT_DEPTH_MAX 0xffffffu
#define PORT_DEPTH_WORD(depth, stencil) (((DWORD)(depth) << 8) | ((DWORD)(stencil) & 0xffu))
/* the 24-bit depth of a clear's depth value (0 to 1, the nearest step) */
DWORD port_depth_of(float z);
/* the target a surface header describes; 0 when the device cannot work on
   it (another format, or memory that is not the device's) */
int port_target_describe(struct D3DPixelContainer const *surface, struct port_target *out);
/* the same for the depth and stencil buffer (format 0x2a) */
int port_depth_describe(struct D3DPixelContainer const *surface, struct port_target *out);
/* the triangles of an immediate primitive (D3DDevice_End), into the
   render target within the viewport: in memory, or by the drawing backend
   on its image */
void port_target_draw(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count);
/* the same from the draw's different vertices, USED of them in an array of
   ROOM the call may write to, named in ORDER (NULL: in their own order) */
void port_target_draw_named(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count);
/* D3DDevice_Clear on the render target and the depth target, within the
   viewport: the colour part (flags 0xf0, or some of its bits), the depth
   (flag 1) and the stencil (flag 2) */
void port_target_clear(DWORD flags, D3DCOLOR color, float z, DWORD stencil);
/* the game is about to read or write a resource's memory itself (a lock,
   the pixel finder); why: PORT_DOWNLOAD_LOCK or PORT_DOWNLOAD_FIND
   (the copies back are counted by what asked for them) */
void port_target_memory_access(struct D3DPixelContainer const *container, int why);
enum port_download_why
{
	PORT_DOWNLOAD_LOCK,     /* a lock of a texture level or surface (graphics_resources.c's port_lock) */
	PORT_DOWNLOAD_FIND,     /* the surface found within a texture (screen_overlay_draw, exposure_histogram_read_back) */
	PORT_DOWNLOAD_CLEAR,    /* a clear of some channels, done in memory */
	PORT_DOWNLOAD_SOFTWARE, /* a draw the software path took (its target, its depth buffer) */
	PORT_DOWNLOAD_SWIZZLED, /* a swizzled target's copy in rows */
	PORT_DOWNLOAD_TEXTURE,  /* a texture read from a target's memory (the software path's, or the backend's) */
	PORT_DOWNLOAD_RETIRED,  /* an image leaving the table while its memory stays: another target over it */
	PORT_DOWNLOAD_ROOM,     /* the same, the table full: the image unused for longest */
	PORT_DOWNLOAD_REASONS
};
/* a frame ends (D3DDevice_Swap): the back buffer is the frame */
void port_target_present(void);
/* the device's frame buffers go or change (release, reset, creation), or
   one block of video memory goes */
void port_target_forget_all(void);
void port_target_forget(void const *memory);
/* what the target layer has done so far */
struct port_target_counts
{
	unsigned long software_clears;   /* done in the device's memory */
	unsigned long backend_clears;    /* done by the drawing backend on its image */
	unsigned long uncleared;         /* a target the device cannot work on, or no colour asked */
	unsigned long uploads;           /* memory to the backend's image */
	unsigned long downloads;         /* the backend's image to memory */
	unsigned long downloads_by[PORT_DOWNLOAD_REASONS]; /* of them, by what asked */
	unsigned long frames_written;    /* frame files */
	unsigned long frames_checked;    /* the check: frames whose image was compared with the memory */
	unsigned long frames_different;  /* and how many of them differed (more than below) */
	unsigned long frames_near;       /* how many differed by one step in a byte alone, in few pixels (blended
	                                    colours weighed either side of a rounding point) */
	/* the depth and stencil buffer */
	unsigned long depth_software_clears;   /* done in the device's memory */
	unsigned long depth_backend_clears;    /* done by the drawing backend on its image */
	unsigned long depth_uncleared;         /* no depth target, or one the device cannot work on */
	unsigned long depth_checked;           /* the check: depth images compared with the memory */
	unsigned long depth_different;         /* and how many of them differed */
	/* drawing */
	unsigned long software_draws;          /* primitives drawn in the device's memory */
	unsigned long backend_draws;           /* drawn by the drawing backend on its image */
	unsigned long undrawn;                 /* no program, no target the device works on, or a kind not drawn */
	unsigned long triangles;               /* triangles drawn (either way) */
	unsigned long pixels;                  /* pixels the software rasteriser wrote */
	unsigned long line_draws, point_draws; /* draws of lines and of points (each line or point two triangles) */
	/* the game's page-protection calls the drawing backend heard (memory
	   handed on), and its images dropped then, their pixels not copied
	   back (port_vulkan_handed_on) */
	unsigned long memory_handed_on;
	unsigned long images_dropped;
	/* of them, images whose pixels were newer than the memory
	   (what the backend would have written back over the next user's) */
	unsigned long images_dropped_newer;
	/* primitives drawn and clears done on a swizzled colour
	   target (graphics_target.c: through a copy in rows, by the software
	   path) */
	unsigned long swizzled_draws, swizzled_clears;
	/* of them, those the drawing backend did on its image of the target (the
	   rest by the software path); with the check, the backend's images of
	   swizzled targets compared with the memory at a presented frame, those
	   that differed, and those one step apart in a byte at most
	   (port_vulkan_check_swizzled) */
	unsigned long swizzled_backend_draws, swizzled_backend_clears;
	unsigned long swizzled_checked, swizzled_different, swizzled_near;
	/* the swizzled targets drawn or cleared, by their shape (the
	   first eight shapes met: the width and height, the draws, the clears),
	   so a run's notes say which of the game's swizzled targets it used */
	struct port_swizzled_shape
	{
		DWORD width, height;
		unsigned long draws, clears;
	} swizzled_shapes[8];
	/* the device's waits for the software path's queued draws
	   (port_raster_wait: port_raster_finish called) */
	unsigned long raster_waits;
	/* copies of a swizzled target into rows that went into the
	   software path's queue (each with its copy back; the rest were the
	   device's own, each after a wait), and the frame file's frames copied
	   in the queue's order */
	unsigned long swizzled_queued, frames_queued;
	/* and with HALO2_PORT_SWIZZLED_QUEUE=check, the queued copies (into
	   rows and back) compared with the device's own, and those that
	   differed */
	unsigned long swizzled_queue_checked, swizzled_queue_different;
	/* and with HALO2_PORT_FRAME_FILE_QUEUE=check, the frames copied in the
	   queue that were compared with the memory after a wait, and those
	   that differed */
	unsigned long frames_queue_checked, frames_queue_different;
};
extern struct port_target_counts port_target_counts;

#endif
