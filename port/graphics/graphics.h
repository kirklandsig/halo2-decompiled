/* port/graphics/graphics.h: what the headless graphics device's own files
   share (host code only, never included by a game file): the export macro
   that gives each call the game's symbol and calling convention, the
   device object the game reaches through D3D__pDevice, the video memory
   window, the resource bookkeeping and the state the calls keep.

   The device includes the platform layer's graphics headers, so every call
   it defines is checked against the declaration the game is compiled with
   (PORT_GFX_EXPORT declares port_<name> with the type of the header's
   <name>). The few calls the game declares itself (the D3D scope in
   push_buffer_reserve.cpp and render_filters_and_visibility.cpp, the palette header call in
   texture_creation.cpp) are declared below as the game writes them. */
#ifndef PORT_GRAPHICS_H
#define PORT_GRAPHICS_H

#include <stddef.h>
#include <stdint.h>

#include "system_types.h"
#include "graphics_device.h"
#include "../compat/symbol_names.h"

/* PORT_GFX_EXPORT(Name, "_Name@N"): the game's objects (Microsoft ABI)
   call a standard-call C function by its Microsoft name; the host's
   linker sees that spelling as an ordinary symbol, so the device's
   function takes it as its assembler name */
#define PORT_GFX_EXPORT(name, symbol) __typeof__(name) port_##name PORT_SYMBOL(name, symbol)

/* ---- calls the game declares itself ---- */

/* namespace D3D (push_buffer_reserve.cpp, texture_creation.cpp,
   render_filters_and_visibility.cpp, render_device.cpp, fullscreen_passes.cpp): C++
   names, so each is defined under its Microsoft name directly */
DWORD volatile *__stdcall port_MakeRequestedSpace(DWORD fallback_size, DWORD requested_size)
	__asm__("?MakeRequestedSpace@D3D@@Y" PORT_CC("G") "PCKKK@Z");
DWORD __stdcall port_SetFence(DWORD flags) __asm__("?SetFence@D3D@@Y" PORT_CC("G") "KK@Z");
void __thiscall port_LazySetStateVB(void *device, DWORD value) __asm__("?LazySetStateVB@CDevice@D3D@@QA" PORT_CC("E") "XK@Z");
void __stdcall port_BlockOnResource(struct D3DResource *resource)
	__asm__("?BlockOnResource@D3D@@Y" PORT_CC("G") "XPAUD3DResource@@@Z");
void __stdcall port_FindSurfaceWithinTexture(struct D3DPixelContainer *container, DWORD face, UINT level,
	PORT_ADDRESS(BYTE *) *bits, DWORD *pitch, DWORD *width, DWORD *height, DWORD *slice)
	__asm__("?FindSurfaceWithinTexture@PixelJar@D3D@@Y" PORT_CC("G") "XPAUD3DPixelContainer@@KIPAPAEPAK222@Z");
/* the push segment size the game reads (static member of D3D::CDevice) */
extern DWORD port_push_segment_size __asm__("?m_PushSegmentSize@CDevice@D3D@@2KA");

/* texture_creation.cpp: extern "C" VOID WINAPI XGSetPaletteHeader(D3DPALETTESIZE, IDirect3DPalette8 *, UINT) */
void __stdcall port_XGSetPaletteHeader(D3DPALETTESIZE size, IDirect3DPalette8 *palette, UINT data)
	PORT_SYMBOL(XGSetPaletteHeader, "_XGSetPaletteHeader@12");

/* ---- the device object ---- */

/* the words of the device the game reads and writes itself:
   +0 the push pointer and +4 the push limit (immediate_primitive_end,
   immediate_draw_line_strip, push_buffer_reserve: a write of n words needs push + n + 1 <
   limit + 0x80 words, so 0x200 bytes past the limit must be writable),
   +8 the state flags (immediate_primitive_end clears 0x1800 and asks for a fence
   when 0x1000 was set), and the depth clip planes at +0x1c10 and +0x1c14
   with their flag word at +0x1c18 (depth_range_apply_parameters's inline form) */
#define PORT_DEVICE_SIZE 0x2000
#define PORT_DEVICE_CLIP_NEAR 0x1c10
#define PORT_DEVICE_CLIP_FAR 0x1c14
#define PORT_DEVICE_CLIP_FLAGS 0x1c18
#define PORT_PUSH_SLACK_WORDS 0x80

struct port_device_words
{
	PORT_ADDRESS(DWORD *) push;
	PORT_ADDRESS(DWORD *) push_limit;
	DWORD flags;
};

/* ---- video memory: the console's physical memory as the game sees it ---- */

/* The game keeps a resource's data word as a physical address and reads it
   at data | 0x80000000 (decal_vertex_cache_get_vertices, lightmap_palette_get_color's palette),
   or write-combined at | 0xf0000000 (back_buffer_swap's and
   screen_overlay_draw's read-backs), and stores its own data as address & 0xfffffff
   (texture_cache_bitmap_build_texture). Its own physical memory runs from 0x61000 to
   0x3145000 (physical_memory_reserve_game_range, kept by port/runtime); the device takes
   what lies above it, up to the console's 64 MB, for the resources it
   creates: 0x3145000 to 0x4000000, mapped at 0x83145000 and again at
   0xf3145000 (one memory, two views). */
#define PORT_VIDEO_PHYSICAL_START 0x3145000u
#define PORT_VIDEO_PHYSICAL_END 0x4000000u
#define PORT_VIDEO_CACHED 0x80000000u
#define PORT_VIDEO_WRITE_COMBINED 0xf0000000u

/* a block of video memory, at its cached view; NULL when the window is
   full or could not be mapped */
void *port_video_alloc(size_t size, size_t alignment);
void port_video_free(void *block);
/* the physical address the game keeps for a pointer into either view (the
   pointer itself when it is in neither) */
DWORD port_video_physical(void const *pointer);
/* the cached view of a physical address */
void *port_video_pointer(DWORD physical);
/* whether a range of physical addresses lies inside the device's window */
int port_video_contains(DWORD physical, size_t bytes);
/* bytes of the window in use and free (for the tests) */
void port_video_usage(size_t *used, size_t *free_bytes);
/* whether the write-combined view could be mapped */
int port_video_has_write_combined_view(void);

/* ---- resources ---- */

/* the common word: a reference count in the low 16 bits, the type in bits
   16-18 (screen_overlay_draw masks 0x70000: 3 a palette, 4 a texture, 5 a
   surface; the game's own headers write 0x30001, 0x40001 and 0x50001),
   and bit 24 for a resource the device created (the game's inlined
   creation writes 0x1040001, texture_create_2d) */
#define PORT_COMMON_REFCOUNT_MASK 0xffffu
#define PORT_COMMON_TYPE_PALETTE 0x30000u
#define PORT_COMMON_TYPE_TEXTURE 0x40000u
#define PORT_COMMON_TYPE_SURFACE 0x50000u
#define PORT_COMMON_TYPE_MASK 0x70000u
#define PORT_COMMON_CREATED 0x1000000u

/* the format word (the game's own texture headers,
   texture_cache_bitmap_build_texture and texture_cache_level_build_texture): bit 2 a cube map, bits 4-7 the dimensions (2 or 3),
   bits 8-15 the format, bits 16-19 the levels, bits 20-31 the log2
   width, height and depth; a linear (unswizzled) one is (format << 8) |
   0x10029 with its size word holding the width - 1 (bits 0-11), the
   height - 1 (12-23) and the pitch / 64 - 1 (24-31) */
#define PORT_FORMAT_CUBEMAP 0x4u
#define PORT_FORMAT_BASE 0x9u

/* what a format code holds, from the game's own tables */
int port_format_bits(DWORD format);         /* bits per pixel */
int port_format_compressed(DWORD format);   /* 4x4 blocks */
int port_format_linear(DWORD format);       /* unswizzled (bitmap_format_from_surface_format's list) */
/* the offset, in texels, of a texel in a swizzled level of width x height
   (bitmap_get_swizzled_offsets's order; graphics_pixel.c): the textures' reads and,
   since round 346, the swizzled colour targets' copies (graphics_target.c) */
DWORD port_swizzle(DWORD x, DWORD y, DWORD width, DWORD height);
DWORD port_format_linear_of(DWORD format);  /* the linear twin of a swizzled format, or itself */

/* a level of a pixel container as the device lays it out */
struct port_level
{
	DWORD width, height, depth;
	DWORD pitch;      /* bytes from one row (of blocks, compressed) to the next */
	DWORD slice;      /* bytes of one depth slice */
	DWORD offset;     /* from the container's data */
	DWORD size;       /* bytes of the level */
};

/* the level's place and size; 0 when the header does not describe it */
int port_container_level(struct D3DPixelContainer const *container, DWORD face, UINT level, struct port_level *out);
/* the bytes of a whole container, every face and level */
DWORD port_container_bytes(struct D3DPixelContainer const *container);
/* the size word of a linear container */
DWORD port_linear_size_word(DWORD width, DWORD height, DWORD pitch);

/* a header the device made (its bookkeeping sits after the header, which
   the game sees); NULL for a header the game made itself */
struct port_resource
{
	union
	{
		struct D3DResource resource;
		struct D3DPixelContainer container;
		struct D3DSurface surface;
	} header;
	unsigned magic;
	void *memory;                   /* the video memory it owns, or NULL */
	struct D3DPixelContainer *parent; /* a level's surface: the texture it holds a reference on */
	struct port_resource *next;
};
struct port_resource *port_resource_lookup(void const *header);
/* a header and its video memory; the common word gets the type, the
   created bit and one reference */
struct port_resource *port_resource_new(DWORD type, size_t bytes);
/* frees a header the device made */
void port_resource_free(struct port_resource *resource);
/* lane 7's round 348 (graphics_resources.c): a texture stage was given
   another texture or palette than this header: it goes now where the game
   has released its last reference and no other stage has it set */
void port_resource_unset(void *header);

/* ---- the device's state (one device, as on the console) ---- */

/* PORT_RENDER_STATE_COUNT and PORT_TEXTURE_STAGES: graphics_push.h */
#define PORT_VERTEX_CONSTANTS 192    /* addresses -96 to 95 (render_projection_set_constants writes at -96) */
#define PORT_VERTEX_REGISTERS 16

struct port_graphics_state
{
	/* the device object, the game's view of it first */
	unsigned char *device;
	int exists;
	/* the push buffer */
	DWORD push_buffer_size;    /* Direct3D_SetPushBufferSize's first argument */
	DWORD *push_start;         /* the buffer the device writes into */
	DWORD push_words;          /* its length in words (slack included) */
	unsigned long push_wraps;
	DWORD fence;
	/* the frame buffers */
	D3DPRESENT_PARAMETERS parameters;
	struct port_resource *back_buffer;
	struct port_resource *front_buffer;
	struct port_resource *depth_buffer;
	struct D3DSurface *render_target;
	struct D3DSurface *depth_target;
	D3DVIEWPORT8 viewport;
	D3DGAMMARAMP gamma;
	int gamma_set;               /* a ramp was sent */
	DWORD flicker_filter;
	BOOL soft_display_filter;
	float back_buffer_scale[2];
	/* presentation */
	unsigned long swaps;
	unsigned long flips;       /* round 349: the back and front buffers' memory exchanged (graphics_device.c) */
	unsigned long persist_requests;
	/* states */
	DWORD shader_constant_mode;
	DWORD pixel_shader;
	D3DPIXELSHADERDEF pixel_shader_program;
	int has_pixel_shader_program;
	/* the final combiner's two constants: the program's
	   (PSFinalCombinerConstant0 and 1), or the render states
	   D3DRS_PSFINALCOMBINERCONSTANT0 and 1 when set after it (shader_submit_changed_pixel_constants) */
	DWORD final_constants[2];
	float vertex_constants[PORT_VERTEX_CONSTANTS][4];
	DWORD const *vertex_program;
	DWORD vertex_program_address;
	void *vertex_attributes;
	DWORD *stipple;
	DWORD scissor_count;
	BOOL scissor_exclusive;
	struct D3DBaseTexture *textures[PORT_TEXTURE_STAGES];
	struct D3DPalette *palettes[PORT_TEXTURE_STAGES];
	struct D3DResource *indices;
	UINT index_base;
	/* the vertex streams D3DDevice_SetVertexShaderInputDirect last gave:
	   per stream the buffer word, the stride and the offset (vertex_stream_add
	   keeps them in that order, 12 bytes a stream, in s_shader_cache) */
	DWORD streams[16][3];
	UINT stream_count;
	/* immediate drawing */
	int in_begin;
	D3DPRIMITIVETYPE primitive;
	float vertex_registers[PORT_VERTEX_REGISTERS][4];
	unsigned long vertices;
	unsigned long primitives_begun;
	unsigned long draws;
	unsigned long clears;
	unsigned long callbacks;
};

extern struct port_graphics_state port_graphics;

/* the device's words as the game sees them */
static inline struct port_device_words *port_device_words(void)
{
	return (struct port_device_words *)port_graphics.device;
}

/* the push buffer (push.c): a pointer with room for that many words, which
   the game fills and hands back through the device's push pointer */
DWORD *port_push_reserve(DWORD words);
/* the push buffer at the size the game asked for (or the default) */
int port_push_create(void);
void port_push_destroy(void);

/* the push words the game wrote itself (graphics_draw.c): those written
   since the device last read them, up to the push pointer, are run (the
   device's calls do this first whenever they get control); after a space
   request or a new buffer the reading goes on from the pointer. The
   attribute table the game passes with its vertex program (vertex_shader_build_inputs's)
   lays out the inline vertex array. */
void port_push_run(void);
void port_push_resync(void);
void port_inline_attributes(void const *table);
/* push words read, and those passed over (methods not run) */
void port_push_counts(unsigned long *read, unsigned long *passed);
/* the draws from vertex streams: drawn, vertices read, and those not
   drawn (no table, a buffer word the device cannot read, an attribute
   type it does not know) */
void port_stream_counts(unsigned long *drawn, unsigned long *vertices, unsigned long *undrawn);

/* the push recorder (record.c): with HALO2_PORT_PUSH_RECORD naming a
   file, every space request goes through it, so each block of words the
   game writes is read and counted under the game function that asked */
#define PORT_RECORD_HEADROOM_WORDS 0x80
void port_record_open(void);
int port_record_active(void);
void port_record_start(void);
DWORD *port_record_reserve(void *writer, DWORD words);
void port_record_frame(void);
void port_record_close(void);

/* the vertical blank (device.c) */
void port_vblank_start(void);
void port_vblank_stop(void);

/* ---- the vertex stage (graphics_program.c) ---- */

/* a vertex as the vertex program leaves it: its position output (x and y
   in the window, z in 24-bit depth steps, w), its two colour outputs
   (each part kept within 0 to 1), its four texture coordinate outputs and
   its fog output's first part (the fog factor: 1 leaves the pixel as it
   is; 1 too when the program wrote none) */
struct port_vertex_out
{
	float x, y, z, w;
	float color[4];
	float specular[4];
	float texture[4][4];
	float fog;
	float point_size;            /* a point's size in pixels: the point size output's first part, else 1 */
	/* the back's two colour outputs (7 and 8), each part kept within 0 to
	   1: written only while D3DRS_TWOSIDEDLIGHTING is on (port_two_sided) */
	float back[2][4];
};
/* the game turns it on for the small plants alone (placement_draw_models), whose
   program writes output 7 */
#define port_two_sided() (D3D__RenderState[D3DRS_TWOSIDEDLIGHTING] != 0)
/* the bytes of a vertex a check compares: the back's colours only while
   they are written */
#define port_vertex_out_bytes() (port_two_sided() ? sizeof(struct port_vertex_out) : \
	offsetof(struct port_vertex_out, back))
/* D3DDevice_LoadVertexShaderProgram's words: the program goes into the
   program memory at that address and is the one selected */
void port_program_load(DWORD const *program, DWORD address);
/* D3DDevice_SelectVertexShaderDirect's address */
void port_program_select(DWORD address);
/* whether a program is loaded where the selected one starts */
int port_program_ready(void);
/* vertices run, and operations the stage did not know */
void port_program_counts(unsigned long *runs, unsigned long *faults);
/* one vertex through the selected program, the vertex registers as its
   inputs; 1 when it ran */
int port_program_run(float const inputs[PORT_VERTEX_REGISTERS][4], struct port_vertex_out *out);
/* round 352: whether the selected program writes a constant (then each
   vertex depends on the vertices run before it, and none is run twice
   nor reused) */
int port_program_writes_constants(void);
/* round 357: whether the selected program can run four vertices at once
   (it writes no constant and knows all its operations; not with
   HALO2_PORT_VERTEX_FOUR=0 nor the words' interpreter), and n vertices (1
   to 4) run so: lane l reads inputs[l] and fills outs[l], the lanes past n
   given lane 0's inputs and a place whose result is not used */
int port_program_four_ready(void);
int port_program_run_four(float const (*const inputs[4])[4], struct port_vertex_out *const outs[4], int n);
/* round 365: up to PORT_PROGRAM_BLOCK vertices (in groups of four)
   through the program at once, each step taken out once for the block and
   run on each group in turn, every lane the same operations in the same
   order as the four-lane run (so every vertex bit for bit the same):
   lane l reads inputs[l] and fills outs[l] for l below n; the caller fills
   the lanes from n up to the next multiple of four with lane 0's inputs
   and places whose results are not used. port_program_block_lanes: the
   vertices a stream draw gathers for a block (PORT_PROGRAM_BLOCK, or
   HALO2_PORT_VERTEX_BLOCK's number of them, a multiple of four from 4 to
   PORT_PROGRAM_BLOCK; 0 gives 4, as before round 365); and the blocks run
   (a block of one group counts as one). Round 365 measured blocks of 32
   and 64 too, in a scratch build: slower than 16 on map C */
#define PORT_PROGRAM_BLOCK 16
int port_program_run_block(float const (*const inputs[])[4], struct port_vertex_out *const outs[], int n);
int port_program_block_lanes(void);
unsigned long port_program_block_count(void);
/* round 366: a block runs in rows (each part of each register one row of
   the block's groups, each step's operands planned once per program and
   read where they lie), each vertex bit for bit as round 365's runner
   gives it; HALO2_PORT_VERTEX_ROWS=0 runs round 365's runner.
   port_program_rows_choose: the runner the next blocks take (1 the rows,
   0 round 365's), the one before returned (for host/program_test.c);
   port_program_row_counts: the blocks each has run, and the rows' plans
   made (one at the first block after a program is loaded or another
   selected) */
int port_program_rows_choose(int rows);
void port_program_row_counts(unsigned long *rows, unsigned long *groups, unsigned long *plans);
/* round 368: a block whose input rows the caller fills itself: fill is
   given the caller's own word, the lanes (n rounded up to a multiple of
   four), the input registers the program reads (a bit each) and the rows:
   part i of register r of lane l goes to
   rows[(4 * r + i) * PORT_PROGRAM_BLOCK + l] (graphics_draw.c reads the
   vertex streams so). Only after port_program_four_ready and
   port_program_rows_ready have said yes; each vertex comes out as
   port_program_run_block gives it for the same inputs */
typedef void port_program_fill(void const *what, int lanes, DWORD wanted, float *rows);
int port_program_rows_ready(void);
int port_program_run_filled(port_program_fill *fill, void const *what, struct port_vertex_out *const outs[], int n);
/* round 368: the rows' plan written as the host's own instructions, once
   a program (HALO2_PORT_VERTEX_CODE: 0 the loops over the plan, check both
   compared). port_program_code_choose: the way the next blocks take (0
   the loops, 1 the code, 2 the check), the one before returned (for
   host/program_test.c); port_program_code_counts: blocks run by the code,
   programs written, programs found again as they were loaded, programs
   the writer refused (the loops run those), and with the check blocks
   compared and different */
int port_program_code_choose(int mode);
void port_program_code_counts(unsigned long counts[6]);
/* lane 7's round 348 (graphics_program.c): the blocks the code gave back
   for the loops to run again, because a product of 0 and an infinity or a
   NaN may be in them */
unsigned long port_program_code_again_count(void);
/* round 357: the runs of four lanes, and the vertices they ran */
void port_program_four_counts(unsigned long *runs, unsigned long *lanes);
/* round 358: the four-lane runs' scalar steps done on all four lanes at
   once (operations 1 to 4) and lane by lane (the others, or all with
   HALO2_PORT_VERTEX_WIDE=0) */
void port_program_wide_counts(unsigned long *wide, unsigned long *lanes);
/* round 352: with HALO2_PORT_VERTEX_PLAN=check, the vertices run both
   ways and compared, and those that differed */
void port_program_check_counts(unsigned long *checked, unsigned long *different);
/* round 352: of a draw's vertices through indices, those taken from the
   draw's own earlier run of the same index; with the vertex plan's check,
   those also run again and compared, and those that differed */
void port_stream_reuse_counts(unsigned long *reused, unsigned long *checked, unsigned long *different);
/* round 358: the draws from the streams whose reads were worked out once
   (HALO2_PORT_STREAM_PLAN); with its check, the vertices read both ways
   and compared, and those that differed */
void port_stream_plan_counts(unsigned long *draws, unsigned long *checked, unsigned long *different);
/* round 368: the blocks whose attributes were read straight into the
   vertex stage's rows (HALO2_PORT_STREAM_ROWS); with its check, the
   vertices read both ways and compared, and those that differed.
   port_stream_rows_try: the check on a caller's own attributes
   (host/stream_test.c): for each register with a format (the attribute
   table's: the type in the low four bits, the count in the next), where
   the first vertex's is and the vertex size; lanes (a multiple of four, at
   most PORT_PROGRAM_BLOCK) vertices by their indices; the lanes that
   differ */
void port_stream_rows_counts(unsigned long *blocks, unsigned long *checked, unsigned long *different);
unsigned port_stream_rows_try(BYTE const *const first[16], DWORD const stride[16], DWORD const format[16],
	UINT const *index, int lanes);

/* ---- triangles (graphics_raster.c) ---- */

struct port_target;

/* a triangle in the window: its corners' places and colours, and what the
   pixel stage reads at them (the second colour, the texture coordinates) */
struct port_triangle
{
	float x[3], y[3];
	float z[3], w[3];            /* the position output's z and w (the depth test) */
	float color[3][4];
	float specular[3][4];
	float texture[3][4][4];
	float fog[3];                /* the fog output's first part */
};
struct port_pixel_state;
/* the triangles of a primitive's vertices (a list, a strip, a fan, a list
   of quads; a list or a strip of lines, each line two triangles a
   stroke_width wide (port_line_triangles); a list of points, each point a
   square of two triangles, with stage 3's texture coordinates across it
   when sprites is set (port_point_triangles)), at most room of them (a
   list of n vertices makes at most 2n) */
unsigned port_assemble(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_triangle *out, unsigned room, float stroke_width, int sprites);
/* the kind of a strip of quads, by the graphics unit's own numbers (points
   1, quads 8), which the game's fog layers are given in (weather_layer_draw) */
#define PORT_PRIMITIVE_QUADSTRIP 9
/* whether the cull mode applies to a primitive's kind: triangles and
   quads; lines and points are drawn whichever way they turn */
int port_primitive_culled(D3DPRIMITIVETYPE primitive);
/* round 373 (lane 2's call of its round 257, graphics_raster.c): the
   triangles port_assemble makes of the list and the cull leaves, in their
   order, as their three vertices' numbers in it (12 bytes for 348), and
   those dropped counted as the cull counts them; made: how many (0: the
   cull dropped them all). 0, and nothing counted, where a cut could touch
   the draw or it is none of triangles: then port_assemble makes it. places
   has room for room of them (a list of n vertices makes at most n) */
int port_assemble_places(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	unsigned (*places)[3], unsigned room, unsigned *made);
/* the same with the cut triangles too, from the draw's different vertices
   and the order it names them in (graphics_raster.c says what is answered) */
int port_assemble_named(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count, struct port_pixel_state const *pixel, int pixel_on, DWORD const rectangle[4],
	unsigned (**places)[3], unsigned made[5]);
unsigned port_named_inside(unsigned made);
int port_named_on(void);
/* the vertices of the primitive being given that are not run yet, run now
   (graphics_draw.c): before the vertex program or its constants change */
void port_draw_held_run(void);
/* the software rasteriser: the triangles into the target's memory, within
   the rectangle x0, y0 to x1, y1 (not included), the colour word's bytes
   that mask covers alone; the pixels written. With a pixel stage (not
   NULL) each pixel goes through it: textures, the pixel program, the
   alpha test and the blend (graphics_pixel.c). */
unsigned long port_raster(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel);
/* the processors the program may run on */
long port_raster_processors(void);
/* round 354 (lane 2's request of its round 239, so the software path
   can draw behind the device's thread): graphics_raster.c's wait until
   every draw port_raster has queued is drawn (lane 2's; round 365: no
   weak stand-in in graphics_target.c any more). The device
   calls it through port_raster_wait before anything reads or writes
   memory a queued draw may still write, or reads what it counts: a
   software clear, the swizzled target's copy in rows (taken and given
   back), a visibility test's count, the present and the frame file, the
   locks of a texture, a cube map's face, a volume, a palette and a
   surface, the device's and a resource's busy calls and the callbacks,
   and the backend's reads and writes of the memory (graphics_target.c,
   graphics_resources.c, graphics_visibility.c, graphics_push.c,
   graphics_vulkan.c) */
void port_raster_finish(void);
/* round 370: the wait with the step that asks for it, so the notes say
   which of the device's steps still wait for every queued draw, how many
   of those waits were long, and what they cost (port_raster_wait_counts;
   the time is read only where the frame times' file or the frame file's
   notes are asked for, and never for the drawing backend's own waits,
   several a draw with nothing queued) */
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
/* round 373 (lane 2's call of its round 257, graphics_raster.c): the
   pixels of the queue's draws already drawn that port_target_counts.pixels
   does not have yet (it takes them at a wait for every draw), without a
   wait, for the notes. The device's thread calls it */
unsigned long port_raster_queued_pixels(void);
/* each step's waits, those of 20 microseconds or more (a wait that finds
   nothing queued takes less), and their nanoseconds in all */
struct port_step_counts
{
	unsigned long waits[PORT_STEPS], longer[PORT_STEPS];
	unsigned long long ns[PORT_STEPS];
};
void port_raster_wait_counts(struct port_step_counts *out);
/* lane 2's round 250 (graphics_raster.c): a software clear taken in the
   queue's order, between the draws queued before and after it (1 when it
   is queued: the device then neither waits nor sets the pixels; 0 when it
   is not: the device waits and clears as before), and the wait for the
   queued draws and clears that read or write some memory alone (a
   resource's, at its busy test) */
int port_raster_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask,
	D3DCOLOR color);
void port_raster_wait_memory(void const *bits, size_t bytes);
/* lane 2's round 250: a target's pixels copied in the queue's order (the
   present's frame for the window, the device's thread going on meanwhile),
   and the wait until the copy is whole */
int port_raster_copy(struct port_target const *target, void *out, unsigned long *ticket);
void port_raster_copy_wait(unsigned long ticket);
/* round 369 (lane 2's request of its round 254; graphics_raster.c defines
   all six): a visibility test's draw left in the queue and a swizzled
   target's two copies made in the queue's order, so that neither stops the
   device's thread until every queued draw is drawn.
   port_raster_visibility_later: 1 says the device takes a test's count
   after the draw (graphics_visibility.c says so at each test's clear,
   while the software path alone draws); 0, a test's draw is drawn at once
   and port_raster answers its count, as before round 369.
   port_raster_visibility_queued: asked right after port_raster, 1 (once)
   when that draw went into the queue with its count still to come.
   port_raster_visibility_read: the next finished count, in the draws'
   order, with the serial of the test it belongs to (1 when it gave one).
   port_raster_visibility_wait: returns when the last queued draw of the
   test with that serial is drawn (0: of any test).
   port_raster_swizzled_open: the copy of a swizzled target into rows,
   queued; ROWS is then the target to draw on (lane 2's own rows).
   port_raster_swizzled_close: the copy back, queued. Each answers 1 when
   queued and 0 when not: the device then waits and copies as before. */
void port_raster_visibility_later(int on);
int port_raster_visibility_queued(void);
int port_raster_visibility_read(unsigned long *serial, unsigned long *pixels);
void port_raster_visibility_wait(unsigned long serial);
int port_raster_swizzled_open(struct port_target const *swizzled, struct port_target *rows);
int port_raster_swizzled_close(struct port_target const *swizzled, struct port_target const *rows);
/* round 365: graphics_raster.c (lane 2's round 250, on main with port
   pull request 23) defines the four calls above and
   port_raster_snap_corners; the weak stand-ins round 364 put in
   graphics_target.c for them are gone, so the device needs lane 2's
   file to link */
/* round 363 (lane 12's request of its round 290): the device's own host
   threads, the vertical blank's (graphics_device.c) and the frame file's
   writer (graphics_target.c), each call port_host_fault_stack
   (port/runtime/host_faults.h) first, so a stack overflow on them is
   reported; what it gave each (1 an alternate signal stack, 0 none, -1
   the thread not run yet), for the tests */
int port_vblank_fault_stack(void);

/* round 375: around a call in which the game's thread may wait for the
   host (a draw, a present, a wait for the drawing): the vertical blanks
   that come meanwhile reach the game up to a quarter of a second's worth
   from one present to the next, so that a stop of seconds in the host's
   driver is not handed to the game's next frame whole (graphics_device.c).
   They pair up and may be nested. */
#define PORT_STOP_NANOSECONDS 250000000L
void port_stop_begin(void);
void port_stop_end(void);
struct port_stop_counts
{
	unsigned long stops; /* frames with blanks held back */
	unsigned long held;  /* the blanks held back */
	unsigned long sleeps; /* round 376: times the program did not run (port_vblank_missed) */
};
void port_stop_counts_get(struct port_stop_counts *out);
/* round 365: the window's answer within a long frame (port/window's
   port_window_answer) from the device's draws and push runs, made only
   while the window was wanted at the last present (graphics_target.c) */
void port_target_window_answer(void);
/* and the calls of the window's answer made and left out, for the tests */
void port_target_window_answer_counts(unsigned long long counts[2]);
int port_frame_writer_fault_stack(void);
/* round 357 (lane 2's request 7 of its round 242): the memory's epoch, a
   count port_memory_changes moves on at every point where the game's
   memory under a texture may change: where the game may write it (a
   lock or an unlock, a resource's or the device's busy test, a block on
   a resource, a callback run; a present only with
   HALO2_PORT_VULKAN_PRESENT_EPOCH=1, round 363) and where the device writes it
   (a software draw or clear, the swizzled copy given back, the
   backend's images and carried bytes brought to the memory). A game
   that writes memory a pending draw reads only after one of those
   waits (as the console needs, the GPU reading it later), changes no
   texture between two of them, so the Vulkan backend compares a
   texture's bytes with its kept copy once an epoch, not at every draw
   (graphics_vulkan.c, HALO2_PORT_VULKAN_TEXTURE_EPOCH) */
extern unsigned long port_memory_epoch;
void port_memory_changes(void);
/* round 362: the epoch moves for the memory from bits for bytes alone:
   the kept textures over it (their bytes or their palette's) are
   compared again at their next draw, whatever the epoch, and the others
   keep theirs; how many it marked. A resource's busy test calls it for
   the tested texture's or surface's own memory (graphics_resources.c's
   port_busy_memory; HALO2_PORT_VULKAN_BUSY_OWN=0 moves the whole epoch
   there, as before round 362). It holds where the game writes, after the
   test, only the tested resource's memory until the next of the other
   waits; a mark stays on a texture until its next compare, so a write
   made any time after the test and before the texture's next draw is
   seen at that draw */
unsigned port_memory_changes_of(void const *bits, size_t bytes);
/* round 362: the busy tests (graphics_resources.c's port_busy_memory):
   those of a texture or a surface that marked its own memory, the kept
   textures all marks marked, those of a header of type 0 (the geometry
   cache's vertex words) that moved the whole epoch, those of any other
   kind that did, and those of a header of type 0 that marked its first
   page alone (HALO2_PORT_VULKAN_BUSY_OWN=2) */
void port_busy_counts(unsigned long long counts[5]);
/* round 370: the locks' and the vertex blocks' waits for their own memory
   alone (HALO2_PORT_RESOURCE_WAITS), and with its check those compared
   after a wait for every queued draw and those that differed */
void port_resource_wait_counts(unsigned long counts[3]);
/* round 370: the triangles left out as they lie outside the draw's
   rectangle, and the draws not made as all of theirs do
   (graphics_target.c's port_target_inside); and for the test the switch
   HALO2_PORT_OUTSIDE set (0 or 1), returning what it was */
void port_outside_counts_of(unsigned long counts[2]);
int port_outside_choose(int mode);
/* ---- the frames that are drawn (graphics_frames.c, round 371) ----

   Every presented frame is drawn unless HALO2_PORT_DRAW_FRAMES asks for
   fewer (one in N, or one every so many seconds). In a frame left out the
   device passes over the draws and the clears before their vertices are
   read; the game runs as ever. */
extern int port_frame_left_out;     /* the frame the game is in is not drawn */
extern int port_frames_fewer;       /* the setting asks for fewer frames than every one (round 374) */
/* D3DDevice_Swap, once a frame is counted: whether the next is drawn */
void port_frames_next(void);
/* whether a read of a visibility test's result waits for the count
   (HALO2_PORT_VISIBILITY_WAIT: 1 it does, 0 it never does; not set, it
   does unless frames are left out). Without the wait a count not there
   yet is answered with the last one known for the same flare */
int port_frames_visibility_waits(void);
/* the notes' counts: what 0 a draw passed over, 1 a clear, 2 a draw or a
   clear made in a frame left out, as its target is kept from frame to
   frame (graphics_target.c's port_target_passed) */
void port_frames_passed(int what);
struct port_frames_counts
{
	unsigned long drawn, left_out;   /* frames */
	unsigned long draws, clears;     /* passed over in them */
	unsigned long kept;
};
void port_frames_counts_of(struct port_frames_counts *out);
/* for the test: the setting as if it had been in the environment */
void port_frames_choose(char const *value, int visibility_wait);
/* in a frame left out: whether the draw (clear 0) or the clear (1) the
   game asks for now is passed over (graphics_target.c); counted. Asked in
   a drawn frame too while port_frames_fewer is set: the target is noted as
   one drawn frames draw into, and the answer is 0 */
int port_target_passed(int clear);
/* the triangles the cull mode keeps (D3DRS_CULLMODE: 0 none, 0x901 drops
   those whose corners turn anticlockwise on the screen, 0x900 those that
   turn clockwise), packed to the front; how many are left */
unsigned port_cull(struct port_triangle *triangles, unsigned count, DWORD mode);
/* the triangles cut at the near plane (w at least near): those wholly
   before it dropped, those across it cut into one or two, into out (room
   for twice count); how many are left */
unsigned port_clip_near(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float near);
/* round 346: the draws with no depth test cut at the eye's plane
   (graphics_raster.c): 1 when a triangle has a corner of no finite place
   or one not past PORT_EYE_NEAR; the triangles with such a corner left
   out, the rest cut where w reaches PORT_EYE_NEAR, into out (room for
   twice count); how many are left */
#define PORT_EYE_NEAR (1.0f / 65536.0f)
int port_eye_cut_needed(struct port_triangle const *triangles, unsigned count);
unsigned port_clip_eye(struct port_triangle const *triangles, unsigned count, struct port_triangle *out);
/* the counts of the eye's cut, for the tests: triangles cut, and left out
   with a corner of no finite place */
void port_eye_counts(unsigned long counts[2]);
/* round 347: the draws and clears counted under a swizzled target's
   shape, for the tests (graphics_target.c) */
void port_swizzled_shape_counts(DWORD width, DWORD height, unsigned long counts[2]);
/* round 348: the swizzled targets' counts, for the tests: primitives drawn
   and clears done by the drawing backend on its image of one, by the
   software path in its copy in rows; and with the check, the backend's
   images of them compared with the memory at a presented frame, those
   that differed, and those one step apart in a byte at most */
void port_swizzled_counts(unsigned long counts[7]);
/* round 369: for the tests: the copies of a swizzled target into rows that
   went into the software path's queue, the frame file's frames copied in
   the queue's order, and with the copies' check those compared and those
   that differed */
void port_queued_copy_counts(unsigned long counts[4]);
/* round 345: the triangles cut at the depth range on z, the window z
   from 0 to largest (D3DRS_DEPTHCLIPCONTROL's bit 0 with the depth test
   on z): the cut is made before the division, so every part at or behind
   the eye goes too; those wholly outside dropped, into out (room for four
   times count) through between (room for twice count); how many are left */
unsigned port_clip_depth_range(struct port_triangle const *triangles, unsigned count, struct port_triangle *out,
	struct port_triangle *between, float largest);
/* the guard lines: a triangle with a corner more than PORT_GUARD pixels
   from the window's first pixel in x or in y is cut there (graphics_raster.c),
   so the drawing backend's host device, whose viewport reaches
   PORT_HOST_VIEWPORT_HALF pixels each way, cuts none itself.
   port_guard_count: how many of the triangles are cut (each into five at
   most); port_clip_guard: all of them into out (room for count plus four
   times that number), the cut ones as their pieces; how many are left */
#define PORT_HOST_VIEWPORT_HALF 2048
#define PORT_GUARD 2047.0f
unsigned port_guard_count(struct port_triangle const *triangles, unsigned count, float guard);
unsigned port_clip_guard(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float guard);
/* the check's map of close calls (graphics_raster.c; NULL without the
   check, when nothing is kept): a byte for each pixel of a target's first
   PORT_CLOSE_SIDE columns and rows, with a bit set where the software path
   decided a pixel on values close to the other side: its alpha within a
   step of the alpha test's reference (1) or within four (8), its depth
   within a step of the near plane's test (2) or of the far plane (16),
   its depth a step from the depth it was compared with (4); and where
   it blended a pixel with the target's (32: the host device blends in
   its own steps, so the colour check counts the pixels a step apart
   under it apart). The two
   paths' filtered texels and weighed colours can be one step apart, in
   places up to four, and their depths one, so at such a pixel one path
   can keep what the other drops. A mark is the frame's, not a draw's:
   any draw of the frame may have set it, so the check also counts how
   many pixels carry each mark (how much a mark under a depth that
   differs can say). It notes whether a depth that differs lies on one
   (graphics_vulkan.c), then clears the map. */
#define PORT_CLOSE_SIDE 1024
#define PORT_CLOSE_ALPHA 1u
#define PORT_CLOSE_CLIP 2u
#define PORT_CLOSE_DEPTH 4u
#define PORT_CLOSE_ALPHA_FOUR 8u
#define PORT_CLOSE_FAR 16u
#define PORT_CLOSE_BLEND 32u
extern unsigned char *port_close_map;
/* whether a triangle's colours and texture coordinates are weighed through
   1/w: every corner before the eye and the three w not all the same */
int port_triangle_perspective(struct port_triangle const *triangle);

/* the draws shared between the drawing threads so far, and the threads
   (0 before the first large draw; graphics_raster.c) */
void port_raster_thread_counts(unsigned long *shared, unsigned *threads);

/* ---- the pixel stage (graphics_pixel.c) ---- */

/* one level of a flat texture as the pixel stage reads it: where it starts
   after level 0's first byte, and its shape (a volume's: its depth in
   slices and the bytes of one) */
#define PORT_SAMPLER_LEVELS 16
struct port_sampler_level
{
	DWORD offset, width, height, pitch, size;
	DWORD depth, slice;
};

/* a stage's texture as the pixel stage reads it: level 0 (of each face,
   for a cube map) and the levels after it (within each face, for a cube
   map: a level starts the same number of bytes after its face's first
   byte in all six). The level table is the last member: a copy up to it
   reads one level. */
struct port_sampler
{
	int on;
	int kind;                    /* how a texel is read (graphics_pixel.c) */
	unsigned signs;              /* the parts of a texel that are signed numbers (port_sampler_signs; a pair's
	                                are in its kind) */
	BYTE const *bits;            /* level 0, at the cached view */
	int cube;                    /* a cube map: six faces, face_bytes apart (0: a flat texture
	                                read as every face, round 343) */
	DWORD face_bytes;
	/* a volume (round 343): depth slices of slice bytes (a flat texture
	   read as a volume: one), the third coordinate through address_w
	   (D3DTSS_ADDRESSW) */
	int volume;
	DWORD depth, slice, address_w;
	DWORD format, width, height, pitch, bytes;
	DWORD size;                  /* level 0's bytes (of one face) */
	DWORD levels;                /* the levels the texture's format word gives */
	DWORD physical;              /* level 0's physical address (a render target's image is found by it) */
	int linear;                  /* coordinates in texels (else in fractions of the size) */
	int swizzled;                /* texels in bitmap_get_swizzled_offsets's order */
	DWORD address_u, address_v;  /* D3DTSS_ADDRESSU and V */
	DWORD mag_filter, min_filter;
	DWORD border;                /* D3DTSS_BORDERCOLOR */
	DWORD const *palette;        /* the stage's palette, for the palette format */
	/* round 344: a depth texture (PORT_SHADOW_FORMAT) is read through the
	   shadow compare: D3DRS_SHADOWFUNC (the game's 0x204 in shadow_compare_states_begin,
	   0x200 after it in shadow_compare_states_end) and the reference the read is made
	   at (the stage's third coordinate over q, in depth units) */
	DWORD shadow_function;
	float shadow_reference;
	/* the mip levels: D3DTSS_MIPFILTER (0 level 0 alone, 1 the nearest
	   level, 2 two levels weighed: texture_stage_set_sampler_flags sets 1 or 2, render_filter_depth_of_field
	   0), D3DTSS_MIPMAPLODBIAS and D3DTSS_MAXMIPLEVEL (0 wherever the game's
	   code gives a value; shader_state_apply_samplers passes a material's own); whether
	   the stage reads past level 0 at all (more than one level and a mip
	   filter); and the levels found in the memory (1 for a linear
	   texture) */
	DWORD mip_filter, max_level;
	float lod_bias;
	int mip_reads;
	DWORD mip_levels;
	DWORD spread;                /* the most reads along the slant (port_sampler_spread) */
	struct port_sampler_level mips[PORT_SAMPLER_LEVELS];
};

/* what a draw's pixels go through, taken from the device's state when the
   draw starts */
struct port_pixel_state
{
	int on;                      /* any of the below */
	int program;                 /* a pixel program is set */
	D3DPIXELSHADERDEF definition;
	DWORD final_constants[2];
	DWORD texture_modes[PORT_TEXTURE_STAGES];
	/* the dot-product modes: how each stage maps the texel it reads to a
	   vector (PSDotMapping), and which earlier stage's texel it reads
	   (PSInputTexture) */
	DWORD dot_mappings[PORT_TEXTURE_STAGES];
	DWORD input_textures[PORT_TEXTURE_STAGES];
	/* a bit for each stage with its alpha kill on (D3DTSS_ALPHAKILL 4): a
	   pixel whose texel there has an alpha of 0 is left out */
	unsigned kill;
	struct port_sampler samplers[PORT_TEXTURE_STAGES];
	/* the triangle's level of detail on each stage (port_pixel_lods) */
	float lods[PORT_TEXTURE_STAGES];
	/* for the stages whose place is worked out at the pixel (a cube map,
	   the dot-product reads): each stage's four coordinates at the pixel
	   being drawn and their changes across one pixel in x and in y, from
	   the triangle's planes (port_pixel_lods_at sets them; point_set is 0
	   for a triangle without planes, whose reads take level 0) */
	float point[PORT_TEXTURE_STAGES][3][4];
	int point_set;
	/* fog: D3DRS_FOGENABLE is on and the program reads the fog register,
	   whose alpha is then the vertex program's fog output weighed across
	   the triangle (else 1) */
	int fog;
	int blend;
	DWORD source_factor, destination_factor, operation, blend_color;
	int alpha_test;
	DWORD alpha_function, alpha_reference;
	/* the depth test: 0 off, 1 the window z, 2 w (D3DRS_ZENABLE), its
	   compare function and write, the depth target's words and the depth
	   clip planes (w within them is kept, in the game's 24-bit units) */
	int depth;
	DWORD depth_function;
	int writes_depth;
	BYTE *depth_bits;
	DWORD depth_physical, depth_pitch, depth_width, depth_height;
	float depth_near, depth_far;
	/* the near plane as a pixel is tested against it: a little before the
	   plane the triangles are cut at (graphics_pixel.c) */
	float depth_near_test;
	/* round 345: the depth offset with the depth test on z
	   (D3DRS_SOLIDOFFSETENABLE; graphics_pixel.c): each triangle's depth
	   moved by units plus slope times its depth's largest change across a
	   pixel; with the depth test on w each pixel's w moved by units */
	int depth_offset;
	float depth_offset_units, depth_offset_slope;
	/* the stencil test (D3DRS_STENCILENABLE): the compare function, the
	   reference and the mask both sides go through, the mask of the bits
	   written, and the operations when the stencil test fails, when it
	   passes and the depth test fails, and when both pass; on the depth
	   target's low byte (depth_bits and its size above). late: the alpha
	   test is on and a failing test changes the stencil, so the pixel's
	   alpha is worked out before the tests */
	int stencil, stencil_late;
	DWORD stencil_function, stencil_reference, stencil_mask, stencil_write_mask;
	DWORD stencil_fail, stencil_depth_fail, stencil_pass;
	/* where the per-pixel counts go: port_pixel_counts, or a drawing
	   thread's own (graphics_raster.c adds them up after the draw) */
	struct port_pixel_counts *counts;
};

/* the state of a draw; 1 when its pixels need the pixel stage */
int port_pixel_begin(struct port_pixel_state *state);
/* round 377: the same for a draw that is not made yet: nothing of it is
   counted or noted */
int port_pixel_begin_ahead(struct port_pixel_state *state);
/* lane 2's round 252 (graphics_pixel.c): the device's near and far clip
   planes as the depth test reads them; 1 when it takes them (the far one
   past the near one, the near one not below 0), 0 when it keeps its own.
   The cull at the assembly (graphics_raster.c) reads them through it */
int port_pixel_clip_planes(float *near_plane, float *far_plane);
/* the depth clip control on z: a pixel outside the range is left out unless
   0x10 (the clamp) is set without bit 0 */
#define port_depth_culled() ((D3D__RenderState[D3DRS_DEPTHCLIPCONTROL] & 0x11) != 0x10)
/* one level of a sampler's texture (level 0 of one face of a cube map) as
   the pixel stage reads its texels: four floats a texel (red, green, blue,
   alpha), the level's width a row, rows from the top (the drawing
   backend's copy of it) */
void port_sampler_decode(struct port_sampler const *sampler, DWORD level, DWORD face, float *out);
/* the same as bytes, a word a texel, red lowest: each channel's step, not its
   value; 0: this kind has none. And the kind a format is read as */
int port_sampler_decode_bytes(struct port_sampler const *sampler, DWORD level, DWORD face, uint32_t *out);
int port_sampler_kind_of(DWORD format);
/* The same steps for the image's divisors. On refusal nothing is written.
   Fours puts each texel with its right, lower and lower right neighbours,
   wrapping at the last column and row. */
int port_sampler_bytes(struct port_sampler const *sampler, DWORD level, DWORD face, float const divisors[4], BYTE *out);
void port_texels_fours(uint32_t const *texels, DWORD width, DWORD height, BYTE *out);
/* a triangle's texture coordinate planes on the screen: each stage's four
   coordinates' change across one pixel (x, then y), taken through the
   three corners as the rasteriser takes its planes (graphics_raster.c) */
void port_triangle_texture_planes(struct port_triangle const *triangle, float dtdx[4][4], float dtdy[4][4]);
/* a triangle's depth plane with the depth on w, as the rasteriser takes
   it: one over w at the first corner, its change across one pixel (x,
   then y), and the first corner's place less a half (x, y). One over w at
   the pixel in a column and a row is
   plane[0] + plane[1] * (column - plane[3]) + plane[2] * (row - plane[4]),
   in single precision and in that order; the drawing backend's fragment
   shader works the same sum from the same five numbers. */
void port_triangle_depth_plane(struct port_triangle const *triangle, float plane[5]);
/* round 346: the same five numbers with the depth on z: the window z at
   the first corner (moved by the depth offset where it is on), its change
   across one pixel, the first corner's place less a half; the depth at a
   pixel is the same sum, held at 0 and the largest and rounded to the
   24-bit word by both paths */
void port_triangle_z_plane(struct port_triangle const *triangle, struct port_pixel_state const *pixel, float plane[5]);
/* a triangle's level of detail on each stage, from those planes: 0 where
   the texture changes by at most one texel a pixel (the magnifying filter,
   level 0); above 0 where it is minified (the minifying filter): 0.25 for
   level 0 alone, a whole number for one later level (the nearest, the mip
   filter 1), or the place between two levels (the mip filter 2), never
   past the last level. The software path and the drawing backend both
   read a triangle at this one number. 1 when a stage reads past level 0. */
int port_pixel_lods(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	float lods[PORT_TEXTURE_STAGES]);
/* the same, kept in the state for the triangle's pixels */
int port_pixel_triangle(struct port_pixel_state *state, float const dtdx[4][4], float const dtdy[4][4]);
/* whether a texture mode works the place it reads out at the pixel: a
   cube map at the stage's coordinates (3), a flat texture at two dot
   products (9), a cube map at three (11) or at the eye's reflection (12) */
int port_pixel_mode_looks_up(DWORD mode);
/* the stages whose coordinates such reads need at the pixel (a bit a
   stage), from the four texture modes and the stages that read a texture
   (a bit a stage): the stage itself for mode 3, stages 1 and 2 for mode
   9, stages 1 to 3 for modes 11 and 12 */
DWORD port_pixel_lookup_needs(DWORD const modes[PORT_TEXTURE_STAGES], DWORD reads);

/* ---- the level of detail per pixel (since round 340) ----

   A triangle weighed through 1/w (port_triangle_perspective) changes its
   texture coordinates by a different amount across each pixel, so its
   level of detail is worked out at each pixel of each stage that is on,
   in both paths with the same single-precision steps from the same
   numbers: the triangle's plane of 1/w (port_triangle_depth_plane's five)
   and its planes of u/w and v/w on each stage, three numbers each (at the
   first corner, the change across one pixel in x and in y), both in the
   rasteriser's arithmetic. At a pixel, q = 1/w and p = u/w from their
   planes (summed as the depth is), then w = 1 / q, once for all stages,
   u = p * w, and u's change across the pixel is (p's change - u * q's
   change) * w, in x and in y; the same for v. The stage's texel scale,
   level bias and levels then give the level of detail as for a triangle,
   through port_log2.

   Since round 341 the planes hold all four coordinates of every stage,
   and a triangle has them too when a stage reads a cube map or through a
   dot-product mode, whatever its w: the place such a stage reads changes
   across a pixel by a different amount at every pixel, so its level of
   detail is worked out at the pixel always (graphics_lod.h; in
   port_pixel_shade, where the vectors of the dot products are known).
   When the corners' w are not all above 0, the planes are the
   coordinates' own (one over w taken as 1). */
struct port_lod_planes
{
	float q[5];                                   /* port_triangle_depth_plane's */
	float p[PORT_TEXTURE_STAGES][4][3];           /* each coordinate over w: at the first corner, across x, across y */
	DWORD stages;                                 /* a bit per flat stage worked out per pixel (weighed through 1/w) */
	DWORD needs;                                  /* a bit per stage whose coordinates a cube map or dot-product
	                                                 read needs at the pixel (port_pixel_lookup_needs) */
};
/* the largest whole number not above x, as the C library's floorf gives
   it, without the call (round 354, lane 2's port_floor of its round 236,
   for every file: on the 32-bit host floorf is a library call, and the
   vertex programs' address and exp and log steps took 12.6% of the main
   thread's time in it on Vulkan). A float of 2^23 or more in size, not a
   number or infinite, is whole already and comes back as it is (written
   as two compares, so that this header needs no math.h); below, the
   truncation is exact, one less when it went up, and x itself when x is
   whole (so -0 stays -0). The one difference from floorf: a signalling
   not-a-number comes back unquieted, so a caller that hands it on
   unchanged sees the signalling bit (every caller in port/graphics
   computes with the result or converts it first). */
static inline float port_floorf(float x)
{
	float f;
	if (!(x < 8388608.0f && x > -8388608.0f))
		return x;
	f = (float)(long)x;
	if (f == x)
		return x;
	return f > x ? f - 1.0f : f;
}
/* the planes of a triangle: for the stages that are on when it is weighed
   through 1/w, and for the stages a cube map or dot-product read needs;
   0 (nothing per pixel) for any other triangle */
int port_triangle_lod_planes(struct port_triangle const *triangle, struct port_pixel_state const *state,
	struct port_lod_planes *planes);
/* a stage's eight numbers for its level of detail: the texel scale in u
   and v (the size, or 1 for a linear texture), the level bias (0 for a
   stage that is off), the last level, the largest level read, and three
   switches as 1 or 0: the stage reads its levels, it holds the largest
   level past 0, the mip filter weighs two levels. The backend hands the
   same eight numbers to its shader. */
void port_stage_lod_numbers(struct port_sampler const *sampler, float numbers[8]);
/* a stage's level of detail from rho (the larger of the squared texture
   coordinate changes across a pixel in x and in y, in texels of level 0),
   half its base 2 logarithm, and the stage's eight numbers */
float port_stage_lod(float rho, float half_log, float const numbers[8]);
/* the base 2 logarithm in fixed single-precision steps the drawing
   backend's shader takes too (its exponent from the bits, the rest from a
   polynomial, with no division), so both paths get the same number; within
   5e-7 of the true one for a normal number, and exact for a power of two */
float port_log2(float x);
/* the polynomial's numbers, first to last (single precision; the shader
   takes the same bits): with x the mantissa less 1, from 0 to 1, x times
   P(x) is nearest to log2(1 + x) at the place where it is farthest from
   it, among those that give 1 at 1, so a logarithm that grows past a
   power of two makes no step there */
#define PORT_LOG2_P0 1.44266641f
#define PORT_LOG2_P1 -0.720554233f
#define PORT_LOG2_P2 0.47332418f
#define PORT_LOG2_P3 -0.325140178f
#define PORT_LOG2_P4 0.193029657f
#define PORT_LOG2_P5 -0.0785349682f
#define PORT_LOG2_P6 0.0152091086f
/* the level of detail at a pixel (its column and row) on the stages the
   planes name; the others keep theirs. And the state's point: the
   coordinates there, with their changes, of the stages the planes say a
   cube map or dot-product read needs. */
void port_pixel_lods_at(struct port_pixel_state *state, struct port_lod_planes const *planes, float column,
	float row, float lods[PORT_TEXTURE_STAGES]);
/* a pixel's colour (red, green, blue, alpha) from its colours, texture
   coordinates and fog factor: the textures and the pixel program */
int port_pixel_shade(struct port_pixel_state const *state, float const diffuse[4], float const specular[4],
	float const texture[4][4], float fog, float out[4]);
/* round 364 (lane 2's request after port pull request 22): the fog
   colour a drawing thread holds for the queued draws it draws (lane 2's
   round 248, graphics_pixel.c). A draw reads the fog register's colour
   from the render state when it is drawn; a queued draw keeps the word as
   it stood when it was queued (port_pixel_fog_word, the held word on a
   thread holding one, the render state's otherwise) and each thread that
   draws it holds that word (port_pixel_fog_hold: 1 and the word, or 0 for
   none), so the draw reads the colour it would have read drawn at once;
   port_pixel_fog_holding gives what the thread holds (1 and the word, or
   0). Declared here for graphics_raster.c; the definitions are lane 2's */
void port_pixel_fog_hold(int held, DWORD word);
int port_pixel_fog_holding(DWORD *word);
DWORD port_pixel_fog_word(void);
/* an alpha nearer to 0 than this (half a step of a byte) is the 0 a stage's alpha kill leaves out */
#define PORT_ALPHA_KILLED (0.5f / 255.0f)
/* the four numbers a stage of texture mode 6 moves its lookup by, as both paths use them (graphics_pixel.c, "the
   water"): the numbers a thread is to hold (none: the device's) and those it holds are there for a queued draw */
void port_pixel_push_words(DWORD words[PORT_TEXTURE_STAGES][4]);
void port_pixel_push_hold(DWORD const (*words)[4]);
DWORD const (*port_pixel_push_holding(void))[4];
/* the alpha test (0: the pixel is not written) and the blend with the
   target's word, into color */
int port_pixel_finish(struct port_pixel_state const *state, float color[4], DWORD destination);
/* round 352, for lane 2's compiled pixel program (graphics_pixel.c, its
   round 237; graphics_raster.c calls it): made once a draw from the
   state, a band's part of it per band (PORT_RASTER_BANDS at most,
   graphics_raster.c's), and a pixel through it as through
   port_pixel_shade, port_pixel_lods_at and port_pixel_finish. The mode is
   HALO2_PORT_PIXEL_PLAN's; port_pixel_rounds_nearest whether the host
   rounds a channel's byte to the nearest, ties to even. Declared here so
   the two files need no declarations of their own; the definitions are
   lane 2's. Round 356 (lane 2's request 6 of its round 241): no thread
   count here any more (nothing read it; since lane 2's round 239 a plan's
   parts are the raster's bands, not its threads). */
struct port_pixel_plan;
int port_pixel_plan_mode(void);
struct port_pixel_plan *port_pixel_plan_begin(struct port_pixel_state const *state);
/* round 364 (lane 2's request after port pull request 22): a queued
   draw's plan, the pool's plan WHICH (modulo the pool's size, lane 2's
   round 248, graphics_pixel.c); NULL as port_pixel_plan_begin's */
struct port_pixel_plan *port_pixel_plan_begin_at(struct port_pixel_state const *state, unsigned which);
void port_pixel_plan_band(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state);
void port_pixel_plan_end(struct port_pixel_plan *plan);
int port_pixel_plan_checking(struct port_pixel_plan const *plan);
int port_pixel_plan_shade(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state,
	float const diffuse[4], float const specular[4], float const texture[4][4], float fog, float out[4]);
void port_pixel_plan_lods_at(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state,
	struct port_lod_planes const *planes, float column, float row, float lods[PORT_TEXTURE_STAGES]);
int port_pixel_plan_finish(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state,
	float color[4], DWORD destination);
void port_pixel_plan_bytes(struct port_pixel_plan *plan, unsigned band, int same);
int port_pixel_rounds_nearest(void);
/* round 354 (lane 2's request of its round 239): the plan's spans, lane
   2's round 238 (graphics_pixel.c's part headed "round 238"): whether the
   plan shades a row's pixels a span at a time; a pixel of the span given
   in its lane (its textures read and its inputs kept), and the span's
   pixels shaded together, each pixel's colour into out by lane. The
   definitions are lane 2's. Round 356 (lane 2's request 3 of its round
   241): with the span's width (PORT_RASTER_SPAN pixels, the same value
   graphics_raster.c defines) and whether spans are on at all
   (port_pixel_span_mode, HALO2_PORT_PIXEL_SPAN's answer), so lane 2's
   two files can drop their own declarations. */
#define PORT_RASTER_SPAN 4
int port_pixel_span_mode(void);
int port_pixel_plan_spans(struct port_pixel_plan const *plan);
void port_pixel_plan_span_pixel(struct port_pixel_plan *plan, unsigned band, unsigned lane,
	struct port_pixel_state const *state, float const diffuse[4], float const specular[4], float const texture[4][4],
	float fog);
void port_pixel_plan_span_shade(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state const *state, float out[][4]);
/* round 354 (lane 2's request of its round 240): the triangle's planes set
   out once a triangle for port_pixel_plan_lods_at (lane 2's round 240;
   graphics_raster.c calls it where it takes the triangle's planes). The
   definition is lane 2's. */
void port_pixel_plan_lods_triangle(struct port_pixel_plan *plan, unsigned band, struct port_lod_planes const *planes);
/* with the alpha test on, how close the colour's alpha, as the byte the
   test compares, is to its reference: PORT_CLOSE_ALPHA within one step,
   PORT_CLOSE_ALPHA_FOUR within four, else 0 */
unsigned port_pixel_alpha_close(struct port_pixel_state const *state, float const color[4]);
/* the depth test of a pixel at a depth (24 bits) against the depth
   target's word there: 1 when it passes */
int port_pixel_depth_passes(struct port_pixel_state const *state, DWORD depth, DWORD word);
/* the counts of textures read as another kind and of volume reads, for
   the tests (round 343) */
void port_pixel_kind_counts(unsigned long counts[7]);
/* the stencil test against the depth target's word there (its low byte):
   1 when it passes */
int port_pixel_stencil_passes(struct port_pixel_state const *state, DWORD word);
/* the word after a stencil operation (D3DRS_STENCILFAIL, ZFAIL or PASS's
   value) on its low byte, the bits the write mask covers alone */
DWORD port_pixel_stencil_word(struct port_pixel_state const *state, DWORD operation, DWORD word);

/* every member an unsigned long (graphics_raster.c adds two up member by
   member) */
struct port_pixel_counts
{
	unsigned long shaded;               /* pixels through a pixel program */
	unsigned long blended;              /* pixels blended */
	unsigned long alpha_tested_out;     /* pixels the alpha test kept out */
	unsigned long culled;               /* triangles the cull mode dropped */
	unsigned long formats_unknown;      /* draws with a texture of a format the stage does not read */
	unsigned long volume_as_cube;       /* draws with a volume texture where a cube map is read (round 344: its
	                                       first slice as every face; before it, not read) */
	unsigned long texture_modes_unknown;/* draws with a stage in a texture mode the stage does not run */
	unsigned long software_for_backend; /* draws the drawing backend handed to this path */
	unsigned long depth_tested_out;     /* pixels the depth test kept out */
	unsigned long depth_clipped;        /* pixels outside the depth clip planes */
	unsigned long near_cut;             /* triangles the near plane cut (the depth test on w) */
	unsigned long stencil_draws;        /* draws with the stencil test on */
	unsigned long stencil_tested_out;   /* pixels the stencil test kept out */
	unsigned long perspective;          /* triangles whose colours and texture coordinates were weighed through 1/w */
	unsigned long cube_lookups;         /* pixels read from a cube map */
	unsigned long dot_lookups;          /* pixels read through a dot-product texture mode */
	unsigned long fog_reads;            /* draws with fog on whose pixel program reads the fog register */
	unsigned long fog_unwritten;        /* vertices whose program wrote no fog output (the factor read as 1) */
	/* (these two are found by work of their own that no pixel needs: since
	   lane 2's round 263 the software path counts them only with a frame
	   file or HALO2_PORT_RASTER_COUNTS=1, and they are 0 without) */
	unsigned long past_level0;          /* triangles that read a texture past level 0 (its mip levels) */
	unsigned long lod_per_pixel;        /* triangles whose level of detail is worked out at each pixel (in memory) */
	unsigned long lod_biases_unknown;   /* draws with a level bias that is no number within 16 levels (read as 0) */
	unsigned long mip_weighed;          /* pixels read from two levels weighed (the linear mip filter) */
	/* cube map and dot-product reads under the minifying filter (in
	   memory), and those of them past level 0. A read whose level cannot
	   matter (no level but the first read, one filter near and far) is in
	   neither, on any path, where the software path works no level out for
	   it (lane 2's round 261) */
	unsigned long lookups_minified, lookups_past_level0;
	unsigned long cube_faces_flat;      /* draws with a cube map where a flat texture is read (its first face) */
	/* round 343: draws with a flat texture where a cube map is read (as
	   every face), with a volume where a flat texture is read (its first
	   slice), with a flat texture or cube map where a volume is read (as
	   one slice; a cube map's first face); pixels read from a volume */
	unsigned long flat_as_cube, volume_as_flat, flat_as_volume;
	unsigned long volume_lookups;
	unsigned long guard_cut;            /* triangles cut at the guard lines (a corner far outside the window) */
	/* round 344: draws that read a depth texture through the shadow
	   compare, and the pixels so read */
	unsigned long shadow_draws, shadow_lookups;
	/* round 345: triangles cut at the depth range on z (port_clip_depth_range) */
	unsigned long depth_range_cut;
	/* round 346: in the draws with no depth test, the triangles cut at the
	   eye's plane (port_clip_eye: a corner not past PORT_EYE_NEAR) and
	   those left out with a corner of no finite place; the triangles with
	   a corner at or behind the eye (w at or below 0) in the draws on z
	   without the cut at the depth range, which no cut leaves out (both
	   paths draw them at their corners' window places) */
	unsigned long eye_cut, eye_placeless, behind_eye_z;
};
extern struct port_pixel_counts port_pixel_counts;
/* round 344: what the pixel stage does not read yet, by its number (the
   draws a stage's texture mode, 0 to 31, or a texture's format code, 0
   to 255, was counted for), for the frame notes; the draw's own thread
   sets the pixel state, so these are not shared with the drawing
   threads */
struct port_pixel_unread
{
	unsigned long modes[32];
	unsigned long formats[256];
};
extern struct port_pixel_unread port_pixel_unread;
/* a triangle's corner to the fixed-point step both rasterisers work in:
   1/256 of a pixel, the pixel's centre at the whole step (the window's
   coordinate less a half, to the nearest step) */
#define PORT_RASTER_STEP 256
/* a colour part exactly half-way between two bytes goes to the lower:
   each part less 1/1024 of a byte's step (1 / (255 * 1024)) before it is
   rounded, in the software rasteriser and in the drawing backend's
   fragment shader alike, so the two agree where their single-precision
   weighing lands either side of the half (the bits: the same float) */
#define PORT_RASTER_NUDGE (1.0f / (255.0f * 1024.0f))
#define PORT_RASTER_NUDGE_BITS 0x36808081u

/* ---- colour targets and the frame (graphics_target.c) ---- */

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
	/* round 348: a swizzled colour target (graphics_target.c): its memory
	   holds the pixels in bitmap_get_swizzled_offsets's order, and everything else
	   (the drawing backend's image, its buffer and its kept copy, the
	   software path's copy) holds them in rows of pitch (width * 4) */
	int swizzled;
};

/* the depth and stencil format the device works on: 0x2a, the one
   render_device_create_basic asks for and render_device_configure asks for unless g_runtime_device_configuration.flags is
   set (then 0x2b, the floating-point depth, which the device counts only) */
#define PORT_DEPTH_FORMAT 0x2a
/* round 344: the depth surface the game makes itself, 0x2e:
   texture_pack_format gives it for its "alternate" surfaces, and render_targets_initialize
   makes entry 9 so (render_target_create_permanent(9, 512, 512, 1, true): 512 x 512, a
   linear surface of four bytes a pixel). The level's light passes draw a
   shadow map into it (render mode 10, surface_select_with_viewport's target 9: g_render_shadow_map_color_surface,
   format 0x12, over the same memory as the colour target, entry 9 as the
   depth target, the depth cleared to 1.0) and read it back as a texture
   under D3DRS_SHADOWFUNC (render mode 11, shadow_compare_states_begin). The device
   takes its word as 0x2a's: the depth in the top 24 bits, the stencil in
   the low 8 */
#define PORT_SHADOW_FORMAT 0x2e
/* a shadow function no game value takes (round 344): the texel read gives
   the texel's depth itself, a whole number, in all four parts, with no
   compare (the drawing backend's image of a depth texture: its shaders
   compare each texel themselves) */
#define PORT_SHADOW_RAW 0x10000u

/* the most reads a pixel takes of a flat texture along the longer side of
   what it covers, 1 to 4: the stage's largest count (D3DTSS_MAXANISOTROPY)
   under the anisotropic filter, 1 under any other. graphics_pixel.c fills
   the sampler, and may leave the count in the word of the shadow compare,
   which means nothing for a texture that is no depth texture */
#define PORT_SPREAD_READS 4
static inline DWORD port_sampler_spread(struct port_sampler const *s)
{
	DWORD most = s->spread;
	if (!most && s->format != PORT_SHADOW_FORMAT && s->shadow_function <= PORT_SPREAD_READS)
		most = s->shadow_function;
	return most > PORT_SPREAD_READS ? PORT_SPREAD_READS : most > 1 ? most : 1;
}
/* a depth word: the depth in the top 24 bits, the stencil in the low 8 */
#define PORT_DEPTH_MAX 0xffffffu
#define PORT_DEPTH_WORD(depth, stencil) (((DWORD)(depth) << 8) | ((DWORD)(stencil) & 0xffu))
/* the 24-bit depth of a clear's depth value (0 to 1, the nearest step) */
DWORD port_depth_of(float z);
/* a depth word's 24 bits as the fraction a depth buffer of the host
   device holds (graphics_vulkan.c, graphics_shader.c). The shaders, the
   clear and the copies from and to the game's memory must make the same
   fraction of the same word, bit for bit, or a pass that asks for an
   equal depth misses. The interface lets a card round a division two and
   a half steps of the last place off, and many multiply by a reciprocal,
   so no fraction is made by a division: a floating-point depth buffer
   holds the word times PORT_DEPTH_STEP (2 to the power -24: exact in
   every float arithmetic, and the word comes back by the same power); a
   24-bit one is handed the nearest float to the word over the largest
   word, which is that product plus the product times PORT_DEPTH_REST
   (the nearest float to one over the largest word), two exact products
   and one sum (host/fraction_test.c holds both against the division for
   every word) */
#define PORT_DEPTH_STEP 0x1p-24f
#define PORT_DEPTH_REST 0x1.000002p-24f
/* what the processor puts into a depth buffer for a word: a clear's
   value, and a floating-point buffer's copy from the memory */
float port_vulkan_depth_fraction(DWORD depth, int float_depth);
/* a floating-point depth buffer's fraction back to its word: the nearest
   (0 for less than nothing and for no number, the largest from 1 on) */
DWORD port_vulkan_depth_word(float fraction);
/* graphics_shader.c is told the kind of the host device's depth buffer,
   before the first shader is made for it: 1 a floating-point one */
void port_shader_depth_float(int on);
/* and whether the device's own division gives the nearest float to every
   quotient, as the processor's does: 1 for the driver that draws on the
   processor alone. Else the shaders put each quotient they have right
   (port_over) */
void port_shader_divider(int exact);
/* one over a constant in two parts, as a list of two floats: a whole number
   times the first is exact, so that product plus the number times the
   second is the nearest float to the number over the constant, with no
   division: for every whole number up to the constant (127: 128 too; 127.5:
   one and a half to 127.5; 32767: 32768 too), and below nothing
   (graphics_shader.c's port_over_ids; host/fraction_test.c holds each) */
#define PORT_OVER_255 0x1.0p-8f, 0x1.010102p-16f
#define PORT_OVER_63 0x1.04p-6f, 0x1.041042p-18f
#define PORT_OVER_31 0x1.08p-5f, 0x1.08421p-15f
#define PORT_OVER_15 0x1.1p-4f, 0x1.111112p-12f
#define PORT_OVER_127 0x1.0p-7f, 0x1.020408p-14f
#define PORT_OVER_127_5 0x1.0p-7f, 0x1.010102p-15f
#define PORT_OVER_65535 0x1.0p-16f, 0x1.0001p-32f
#define PORT_OVER_32767 0x1.0p-15f, 0x1.0002p-30f

/* the target a surface header describes; 0 when the device cannot work on
   it (another format, or memory that is not the device's) */
int port_target_describe(struct D3DPixelContainer const *surface, struct port_target *out);
/* the same for the depth and stencil buffer (format 0x2a) */
int port_depth_describe(struct D3DPixelContainer const *surface, struct port_target *out);
/* for the tests (round 344): 1 taken as a depth target, 2 as a colour target */
int port_surface_taken(void const *surface);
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
   the pixel finder); why: PORT_DOWNLOAD_LOCK or PORT_DOWNLOAD_FIND (round
   349: the copies back are counted by what asked for them) */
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
	unsigned long downloads_by[PORT_DOWNLOAD_REASONS]; /* round 349: of them, by what asked */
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
	/* round 344: of them, images whose pixels were newer than the memory
	   (what the backend would have written back over the next user's) */
	unsigned long images_dropped_newer;
	/* round 346: primitives drawn and clears done on a swizzled colour
	   target (graphics_target.c: through a copy in rows, by the software
	   path) */
	unsigned long swizzled_draws, swizzled_clears;
	/* round 348: of them, those the drawing backend did on its image of
	   the target (the rest by the software path); with the check, the
	   backend's images of swizzled targets compared with the memory at a
	   presented frame, those that differed, and those one step apart in a
	   byte at most (port_vulkan_check_swizzled) */
	unsigned long swizzled_backend_draws, swizzled_backend_clears;
	unsigned long swizzled_checked, swizzled_different, swizzled_near;
	/* round 347: the swizzled targets drawn or cleared, by their shape (the
	   first eight shapes met: the width and height, the draws, the clears),
	   so a run's notes say which of the game's swizzled targets it used */
	struct port_swizzled_shape
	{
		DWORD width, height;
		unsigned long draws, clears;
	} swizzled_shapes[8];
	/* round 354: the device's waits for the software path's queued draws
	   (port_raster_wait: port_raster_finish called), and of them those at
	   the top of a present */
	unsigned long raster_waits, raster_waits_presenting;
	/* round 369: copies of a swizzled target into rows that went into the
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

/* host calls for the tests and for a run's notes (plain C calls):
   "headless", or "vulkan: " and the host device's name */
char const *port_backend_name(void);
/* the back buffer's pixels as the backend holds them (the drawing
   backend's image when it is on, the device's memory when not), rows of
   width * 4 bytes with no padding; the bytes written, 0 when there is no
   back buffer or the room is too small */
unsigned port_backend_read_back_buffer(unsigned char *pixels, unsigned room);
/* the eight counts above, in their order */
void port_backend_counts(unsigned long counts[8]);
/* the depth and stencil buffer's words as the backend holds them (the
   drawing backend's image when it has one, the device's memory when not),
   width words a row; the bytes written, 0 when there is no depth buffer
   the device works on or the room is too small */
unsigned port_backend_read_depth_buffer(unsigned char *words, unsigned room);
/* the five depth counts above, in their order */
void port_backend_depth_counts(unsigned long counts[5]);
/* the drawing counts above, in their order, then the vertex stage's runs
   and faults, the frames near, the push words read and passed over */
void port_backend_draw_counts(unsigned long counts[10]);

/* ---- the drawing backend (graphics_vulkan.c): off unless
   HALO2_PORT_GRAPHICS is "vulkan" and the host has a Vulkan device ---- */

/* whether the backend is on (the first call tries to start it) */
int port_vulkan_on(void);
/* the backend's end: the program calls it before any exit-time function runs,
   and nothing else does it (graphics_vulkan.c says why) */
void port_vulkan_end(void);
/* whether the backend is on and its pixel stage weighs a pixel's colours,
   texture coordinates and fog in the software path's own steps (unless
   HALO2_PORT_VULKAN_HOST_WEIGHING is set; any host device can since round
   343): then every draw goes through that stage, a plain one too */
int port_vulkan_weighs(void);
/* whether the backend is on with the check (HALO2_PORT_GRAPHICS_CHECK):
   the headless device's memory is kept alongside the backend's image, and
   every presented frame's image is compared with it */
int port_vulkan_checking(void);
/* draws triangles on the target's image, within the rectangle, the
   colour word's bytes that mask covers alone; the results as
   port_vulkan_clear's */
int port_vulkan_draw(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask);
/* the host device's name once the backend is on */
char const *port_vulkan_device_name(void);
/* clears a rectangle of the target's image to a colour (every channel);
   1 when the backend did it, 2 when it did and the caller is to do the
   same clear in the memory too (the check), 0 when it is off or failed */
int port_vulkan_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, D3DCOLOR color);
/* clears a rectangle of the depth and stencil image: aspects 1 the depth,
   2 the stencil (the other is kept), to the parts of a depth word; the
   results as port_vulkan_clear's */
int port_vulkan_clear_depth(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height,
	DWORD aspects, DWORD word);
/* whether the backend keeps the depth buffer as a floating-point depth
   (the host device has no 24-bit one), for the notes */
char const *port_vulkan_depth_format_name(void);
/* the game (or the device's own software path) is about to read or write
   the memory at this physical address: when an image covers it and holds
   newer pixels they are copied to the memory first, and the memory counts
   as newer from here on (with the check the memory is never behind, and
   what the game writes is found by comparing) */
void port_vulkan_memory_access(DWORD physical, int why);
/* round 374 (lane 1's review): the same for BYTES from the address on (a
   texture with all its faces and levels, a container, a target): every
   image over any of them, not the one over the first byte alone. written:
   the memory counts as newer than each from here on; not written (a
   texture read): an image stays as new as the memory, so the next draw
   into it needs no copy back */
void port_vulkan_memory_range(DWORD physical, DWORD bytes, int why, int written);
/* brings the target's image up to date with the memory when the memory is
   newer and waits for the host device; 1 when there is an image. With the
   check, the image is then compared with the memory, byte for byte. */
int port_vulkan_settle(struct port_target const *target);
/* brings the target's image up to date with the memory (what the game or
   the software path wrote there since) and waits for the host device, as
   port_vulkan_settle but without the check's comparison; 1 when there is
   an image */
int port_vulkan_sync(struct port_target const *target);
/* the image's pixels as the backend holds them (width * 4 bytes a row);
   0 when there is no image */
int port_vulkan_read(struct port_target const *target, unsigned char *pixels);
/* round 348: with the check, every image the backend keeps of a swizzled
   target is brought up to date with the memory and compared with it
   (unswizzled), at a presented frame */
void port_vulkan_check_swizzled(void);
/* drops the image over this physical address, or every image */
void port_vulkan_forget(DWORD physical);
void port_vulkan_forget_all(void);
/* the game handed the memory from this physical address on, length bytes
   (the runtime's page-protection call says so, port/runtime/host_memory.h):
   every image over any of it goes, its pixels not copied back; the
   images dropped. The backend gives the runtime this call itself when it
   comes on; a plain call for the tests. */
unsigned port_vulkan_handed_on(DWORD physical, DWORD length);
/* the images dropped that way since the program started */
unsigned long port_vulkan_images_dropped(void);
/* round 350: the presents whose commands went to the host device without
   a wait, the command buffers waited for (their fence) before they were
   recorded into again or for the window's frame, and the frames handed
   to the window from its copies (graphics_vulkan.c, port_vk_submit); the
   first none with HALO2_PORT_VULKAN_PRESENT_WAIT or with the check */
void port_vulkan_submit_counts(unsigned long counts[3]);
/* round 351: the targets that share memory (graphics_vulkan.c): images
   parked with their pixels carried on the host device, images filled over
   carried bytes, times carried bytes came to the memory (each a wait),
   parked images taken up again, targets not filled because their first
   use cleared all of them, copies of a target made on the host device
   for a draw into it that reads it as a texture, and times a ring's part
   was used up in the middle of a frame and the commands went on to the
   host device without a wait */
void port_vulkan_carry_counts(unsigned long counts[7]);
/* round 352: depth buffers made colour bytes on the host device for a
   draw that reads the depth buffer's memory as a colour texture, and such
   reads left to the way through the memory */
void port_vulkan_depth_colour_counts(unsigned long counts[2]);
/* round 353: shadow maps' raw depths made on the host device for a draw
   that reads a depth target through the shadow compare, such reads left
   to the way through the memory, reads of raw depths made at an earlier
   draw (the map unchanged since), and the same of a depth buffer's words */
void port_vulkan_shadow_raw_counts(unsigned long counts[4]);
/* round 353: depth images parked with their words carried on the host
   device (no copy back) */
unsigned long port_vulkan_depth_carried(void);
/* whether the host device's queue runs compute shaders */
int port_vulkan_computes(void);
/* round 352: the textures' bytes compared at a draw with the copy kept
   from their last filling, of them found changed (the image filled
   again), textures with no room for a copy (the hash for them), and the
   bytes the copies hold now */
void port_vulkan_texture_compare_counts(unsigned long counts[4]);
/* round 357 (lane 2's request 7 of its round 242): the memory compared
   with the backend's kept copies on the drawing thread: the textures'
   compares at a draw and the bytes they handed to memcmp; the targets'
   compares of their memory with the copy kept when the two were last in
   step (port_vk_upload_changes: at the target's use and at the present),
   of them the depth buffer's (compared whole), of them with a change
   found, and their bytes handed to memcmp */
void port_vulkan_memory_compare_counts(unsigned long long counts[6]);
/* round 357: the shapes' and the pipelines' lookups at a draw, the
   entries passed by their key's hash, and the keys compared whole */
void port_vulkan_lookup_counts(unsigned long long counts[3]);
/* round 357: the textures' compares the memory's epoch left out
   (HALO2_PORT_VULKAN_TEXTURE_EPOCH); with its check, the compares it
   would have left out and of them those that found a change; and the
   epoch now (the epochs so far) */
void port_vulkan_texture_epoch_counts(unsigned long long counts[4]);
/* round 362: the kept textures whose kept copy's memory (from the first
   byte of level 0 to past the last level of the last face) or palette
   lies over the memory from bits for bytes: each compared again at its
   next draw (port_memory_changes_of); how many */
unsigned port_vulkan_memory_marked(void const *bits, size_t bytes);
/* round 359 (lane 2's request 4 of its round 244): the triangles whose
   levels of detail were worked out on the flat stages alone
   (HALO2_PORT_VULKAN_FLAT_LODS), the stages worked out at each pixel
   among them, of those the ones that still took the logarithm for the
   count of triangles past level 0; with its check, the triangles
   compared with the old way and those different */
void port_vulkan_flat_lod_counts(unsigned long long counts[5]);
/* round 367: the record's planes made for the stages the shaders read
   alone (HALO2_PORT_VULKAN_RECORD_PLANES): triangles with planes made so,
   stages made, stages left out, triangles handed to lane 2's call (a
   number not a number); with its check, triangles compared with lane 2's
   call and those different */
void port_vulkan_record_plane_counts(unsigned long long counts[6]);
/* round 368 (graphics_vulkan.c's port_vk_record_wide): the triangles whose
   corners and record were written the wide way, those written one number
   at a time, and with HALO2_PORT_VULKAN_RECORD_WIDE=check those compared
   and those different */
void port_vulkan_record_wide_counts(unsigned long long counts[4]);
/* the same for the host test (host/wide_test.c): a draw of this state's
   triangles into corners, PORT_PIXEL_TRIANGLE_FLOATS each, the first of
   them the buffer's float number first_float; shape_depth the shape's
   depth; wide as the switch's 0, 1 and 2; counts: the triangles past
   level 0, written wide, one at a time, compared, different, then the
   mask of the stages on and of those whose planes a triangle weighed
   through 1/w takes */
void port_vulkan_record_triangles(struct port_pixel_state const *pixel, int shape_depth, int wide,
	struct port_triangle const *triangles, unsigned count, float *corners, size_t first_float, unsigned long counts[7]);
/* round 373: the same from the triangles' places among vertices */
void port_vulkan_record_places(struct port_pixel_state const *pixel, int shape_depth, int wide,
	struct port_vertex_out const *vertices, unsigned const (*places)[3], unsigned count, float *corners, size_t first_float,
	unsigned long counts[7]);
/* round 373: the draws made from their triangles' places, their triangles,
   the draws whose places the backend did not take (written out for the
   software path); with HALO2_PORT_PLACES=check the draws held against
   the written out triangles, and those that differed */
void port_target_places_counts(unsigned long counts[5]);
/* round 360: the textures' images of bytes (HALO2_PORT_VULKAN_TEXTURE_BYTES):
   the images made of bytes, those made of four floats (not a render
   target's own), the fillings of bytes, and the textures made again of
   four floats (a channel not a whole number over its divisor) */
void port_vulkan_texture_byte_counts(unsigned long long counts[4]);
/* the blocks of the card's memory that the textures' images lie in
   (HALO2_PORT_VULKAN_TEXTURE_BLOCKS): asked of the driver, given back,
   images put into them, and how many there are now */
void port_vulkan_block_counts(unsigned long counts[4]);
/* round 372: the textures' images of fours (HALO2_PORT_VULKAN_TEXTURE_FOURS):
   the images made, their fillings */
void port_vulkan_texture_four_counts(unsigned long long counts[2]);
/* One face of a byte image or an image of fours, also for host/decode_test.c.
   Pack selects the pixel stage's readers. On failure the image needs floats. */
int port_vulkan_texture_level(struct port_sampler const *s, DWORD level, DWORD face, float const divisors[4],
	int fours, int pack, BYTE *out);
/* round 374: the textures kept (HALO2_PORT_VULKAN_TEXTURE_ROOM): how many
   the backend has room for, the most kept at one time, the most bytes of
   their images, those let go to make room for another */
void port_vulkan_texture_room_counts(unsigned long long counts[4]);
/* and the four kinds of divisors (red first) their channels may have */
extern unsigned char const port_four_divisors[4][4];
/* round 364: the texture table's hint (HALO2_PORT_VULKAN_TEXTURE_HINT):
   the entries found through it, the searches made, and with the check
   the hints compared with the search and those different */
void port_vulkan_texture_hint_counts(unsigned long long counts[4]);
/* round 365: the pixel stage's descriptor sets
   (HALO2_PORT_VULKAN_SETS_KEPT): the sets made, the kept sets taken again
   for their uniform slot, and the pools' resets (none while the sets are
   kept) */
void port_vulkan_set_counts(unsigned long long counts[3]);
/* round 365: the pixel stage's state commands
   (HALO2_PORT_VULKAN_STATE_KEPT): recorded, and left out because the
   command buffer held the same already */
void port_vulkan_state_counts(unsigned long long counts[2]);
/* round 371: the pixel stage's draws next to each other with the same
   state made as one (HALO2_PORT_VULKAN_MERGE): the draw commands given to
   the host device, the draws added to the one before them, and those
   draws' triangles; and, for the test (merge_test.cpp), the switch set,
   its value before */
void port_vulkan_merge_counts(unsigned long long counts[3]);
int port_vulkan_merge_choose(int mode);
/* round 360: 1 where the pixel stage's shaders read the triangle's flat
   numbers from their subgroup's first lane (HALO2_PORT_VULKAN_FIRST_LANE) */
int port_vulkan_first_lane(void);
/* round 361: the lanes of the host device's subgroup where the shaders
   read the first lane, else 0 (the notes) */
unsigned long port_vulkan_subgroup_lanes(void);
/* round 359: a triangle's levels of detail as port_pixel_lods gives them,
   but on the stages worked out at each pixel (per_pixel, a bit each),
   which take -1 with no logarithm; returns port_pixel_lods' answer (a
   stage reads past level 0). The backend's triangle loop calls it with
   HALO2_PORT_VULKAN_FLAT_LODS at 1 or check (the old way is the
   default); host/lod_test.c checks it against port_pixel_lods. */
int port_vulkan_flat_lods(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	DWORD per_pixel, float lods[PORT_TEXTURE_STAGES]);
/* round 353: a clear of some channels about to be done in the memory
   (counted by kind), and the copies back by kind as the notes' text */
void port_vulkan_clear_kind(DWORD physical, DWORD mask);
void port_vulkan_back_kinds_text(char *text, size_t room);
/* round 353: a clear of some channels (mask: the colour word's bytes it
   writes) drawn on the target's image: 0 not done, 1 done, 2 done with the
   check (the memory is cleared too); and how many were done so */
int port_vulkan_clear_some(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask,
	D3DCOLOR color);
unsigned long port_vulkan_clear_some_done(void);
/* round 350: the present's part of the backend: the memory's newer pixels
   to the back buffer's image, with window set a copy of the image into a
   buffer of host memory for the window recorded with the frame's commands
   (*copied 1 when it was), and the commands given to the host device
   without a wait (with the check: waited for, and the image compared
   with the memory, as port_vulkan_settle); 1 when there is an image */
int port_vulkan_present(struct port_target const *target, int window, unsigned long frame, int *copied);
/* round 375: the commands recorded so far go to the host device without a
   wait, at the present of a frame left out; 1 when there were any; and how
   many such presents had some */
int port_vulkan_give(void);
unsigned long port_vulkan_given_left_out(void);
/* round 376: the host's graphics device lost while the program runs (its
   driver was updated or started again, the PC slept, the card is gone).
   port_vulkan_lost: 1 from the call that said so until the device is open
   again or given up; the backend is off then and the software path draws.
   port_vulkan_away (round 379): 1 while another card than the lost one
   draws; the lost one is still asked for.
   port_vulkan_again: a present's end, by the game's thread: opens the device
   again when it is time to try. port_vulkan_loss_counts: devices lost,
   opened again, tries that failed */
int port_vulkan_lost(void);
int port_vulkan_away(void);
void port_vulkan_again(void);
void port_vulkan_loss_counts(unsigned long counts[3]);
/* round 376: the frames neither the window nor the frame file got because a
   device was lost in them (graphics_target.c) */
unsigned long port_frames_kept_back(void);
/* round 350: the window's next frame among those copied after frame
   `after`: the newest before frame `now` (this present's), its commands
   waited for if need be; else this present's own if its commands were
   waited for at the present (this present's is never waited for here).
   1 with its pixels (width * 4 bytes a row, valid until the next
   present), size, format and number; each frame is handed once, in
   order, and any older one left is dropped */
int port_vulkan_window_frame(unsigned long now, unsigned long after, unsigned char const **pixels, DWORD *width,
	DWORD *height, DWORD *format, unsigned long *frame);

/* ---- the drawing backend's shaders (graphics_shader.c) ---- */

/* a draw's pixel stage by its shape alone (its constants and references
   are a uniform buffer's, filled per draw): the texture modes and the
   stages with a texture to read (a bit each, stage 0 the lowest; a stage
   without one reads zero), the pixel program's combiner words, the alpha
   test's compare function (0 none) and the depth mode (2 on w) */
struct port_shader_key
{
	int program;
	int fog;                     /* the fog register's alpha is the fog factor weighed across the triangle */
	int depth;                   /* the depth the shader writes: 2 on w, 1 on z from port_triangle_z_plane (round
	                                346: with the depth offset on), 0 none (the host device's own) */
	DWORD alpha_function;
	DWORD modes[PORT_TEXTURE_STAGES];
	DWORD reads;
	DWORD dot_mappings[PORT_TEXTURE_STAGES];
	DWORD input_textures[PORT_TEXTURE_STAGES];
	DWORD combiners;
	DWORD stage_rgb_in[8], stage_rgb_out[8], stage_alpha_in[8], stage_alpha_out[8];
	DWORD final_abcd, final_efg;
	/* each stage's shadow function where it reads a depth texture through
	   the shadow compare under mode 1 or 2 (round 344): 0x201 to 0x207, or
	   0x200 for every other value (no texel passes); 0 where it does not */
	DWORD shadow_functions[PORT_TEXTURE_STAGES];
	/* 1: the colours and coordinates at a pixel are weighed by the shader
	   itself as the software rasteriser weighs them, from the corners in
	   the storage buffer, in core SPIR-V alone; 0: the host device's own
	   weighing (graphics_vulkan.c sets it) */
	int weigh;
	/* round 352 (lane 2's request): 1 where the host device was opened
	   with 64-bit integers in shaders (its shaderInt64 feature), so a
	   shader may use them; 0 where it has none or
	   HALO2_PORT_VULKAN_WIDE_INTEGERS is 0 (graphics_vulkan.c sets it) */
	int wide_integers;
	/* 1: the shader blends the pixel with the target's itself, in the
	   software path's steps (port_pixel_finish), reading the target's
	   pixel as an input attachment (binding 6) in the order the pixels
	   are drawn; with the game's blend factors and operation. 0: the host
	   device's blend unit, or no blend (graphics_vulkan.c sets it) */
	int blend;
	DWORD blend_source, blend_destination, blend_operation;
	/* round 355 (lane 2's request 1 of its round 240): the early depth
	   test. The draw's depth compare function (0x201 to 0x204 or 0x206)
	   where the shader works out its own depth (depth 1 or 2), reads the
	   depth buffer's stored word at its pixel (an input attachment of the
	   depth part alone, binding 7, in the order the pixels are drawn)
	   and leaves the pixel out before its weighing and its texture reads
	   when the pixel is sure to fail the test (by more than
	   PORT_DEPTH_READ_MARGIN steps: the stored word comes back as a
	   fraction, which the shader takes back to steps). The host device's
	   own test after it then fails the pixel as well, so no pixel
	   changes. 0: no early test. graphics_vulkan.c sets it, in the pass
	   with the colour image, on a host device that reads the depth
	   attachment in order, where the stencil leaves a pixel that fails
	   the depth test as it was (the stencil test off, or keep both when
	   the stencil test fails and when the depth test does) */
	DWORD depth_read;
	/* round 360: 1 where the shader reads the triangle's flat numbers (its
	   place in the corners' buffer among them) from its subgroup's first
	   lane, so the host device reads the corners once for all its lanes:
	   on a host device whose subgroup holds one triangle's pixels alone
	   (llvmpipe), opened for Vulkan 1.1, unless
	   HALO2_PORT_VULKAN_FIRST_LANE is 0 (graphics_vulkan.c sets it) */
	DWORD first_lane;
	/* round 373: 1 where the draw goes through a stipple pattern with a
	   hole in it (graphics_vulkan.c's port_vk_stipple_of): the shader
	   leaves out the pixels whose bit is 0 before anything else */
	DWORD stipple;
	/* round 372: what the draw settles of each stage's texel reads (its
	   filters, its address modes, the kind of its image, whether it has
	   levels: the PORT_FIXED_ bits), so that the shader holds them as
	   constants and the host device's compiler leaves out every way the
	   draw does not take. Before, the shader read them from the uniform
	   buffer at each pixel and held every way behind branches, which
	   llvmpipe works out all the same for eight pixels at a time. 0 for a
	   stage that is not read, or with HALO2_PORT_VULKAN_FIXED_STATE=0: the
	   uniform buffer's (graphics_vulkan.c sets it, port_vk_fixed_of) */
	DWORD fixed[PORT_TEXTURE_STAGES];
	/* round 374: a bit for each stage with its alpha kill on (struct
	   port_pixel_state's kill, which lane 2's round 260 sets): the shader
	   leaves out a pixel whose texel there has an alpha of 0 */
	DWORD kill;
	/* the colour sign of the stages that read an image of bytes, one the
	   game has drawn into (the water's ripples), four bits each
	   (port_sampler_signs): the shader takes those parts as signed numbers.
	   A texture's own image holds them so already */
	DWORD signs;
};
#define PORT_FIXED_SET 1u             /* the stage's numbers below are the key's */
#define PORT_FIXED_MAG_LINEAR 2u
#define PORT_FIXED_MIN_LINEAR 4u
#define PORT_FIXED_TEXELS 8u          /* coordinates in texels */
#define PORT_FIXED_BYTES 0x10u        /* an image of bytes */
#define PORT_FIXED_POWERS 0x20u       /* level 0's sizes are powers of two (port_level_ids' test) */
#define PORT_FIXED_MIP_LINEAR 0x40u
#define PORT_FIXED_MIP_READS 0x80u    /* port_stage_lod_numbers' sixth */
#define PORT_FIXED_HELD 0x100u        /* and its seventh */
#define PORT_FIXED_NO_BIAS 0x200u     /* no level bias */
#define PORT_FIXED_ONE_LEVEL 0x400u   /* one level alone: no other is read */
#define PORT_FIXED_FOURS 0x800u       /* an image of fours: each texel holds its own bytes and its three neighbours' */
#define PORT_FIXED_ADDRESS_U 12       /* the address modes, four bits each from here (1 wrap, 2 mirror, 4 border, 3 clamp) */
#define PORT_FIXED_ADDRESS_V 16
#define PORT_FIXED_ADDRESS_W 20
#define PORT_FIXED_DIVISORS 24        /* an image of fours' divisors, two bits (graphics_shader.c's port_four_divisors) */
/* round 377: an open shape: how its levels of detail are read is the
   draw's, from the uniform buffer, and the bits for it are 0. It draws as
   each of the shapes that settle them does (graphics_vulkan.c,
   port_vk_open_shape) */
#define PORT_FIXED_LEVELS_OPEN 0x4000000u
/* the most reads along the slant, less one, two bits (port_sampler_spread):
   a material's own, so an open shape has it too, and a shape whose other
   numbers are the uniform buffer's */
#define PORT_FIXED_SPREAD 27
#define PORT_FIXED_SPREAD_OF(fixed) (((fixed) >> PORT_FIXED_SPREAD & 3u) + 1u)
#define PORT_FIXED_LEVELS (PORT_FIXED_MIP_LINEAR | PORT_FIXED_MIP_READS | PORT_FIXED_HELD | PORT_FIXED_NO_BIAS | \
	PORT_FIXED_ONE_LEVEL)
/* the steps a stored depth word read back may lie from its own value:
   1 where the host turns it into a fraction by a product with the
   nearest float to one over the largest word (every 24-bit value
   checked), 0 where it divides once; the early test takes 2 */
#define PORT_DEPTH_READ_MARGIN 2
void port_shader_key_of(struct port_pixel_state const *state, struct port_shader_key *key);
/* a pixel stage triangle in the corners' buffer (graphics_vulkan.c writes
   it; the vertex shader reads its corners and its record, and the
   fragment shader its three corners when it weighs them itself). Round
   354: the triangle's three corners of PORT_PIXEL_CORNER_FLOATS each, one
   after another, then its record of PORT_PIXEL_RECORD_FLOATS, the
   numbers that are the whole triangle's, once (before, each corner was 96
   floats with the triangle's numbers in every one: 288 floats a triangle,
   now 160). The triangle's first float is its number in the buffer
   (counted from the part's start), on a whole triangle's step, so the
   vertex shader finds it from the vertex's own number alone.
   A corner: the place (0 to 3, its w at 3), the colour (4), the specular
   colour (8), the four texture coordinates (12), the fog factor (28);
   round 354: for a triangle weighed through 1/w, one over the corner's w
   (29), as the software path works it out once a triangle
   (graphics_raster.c); the corner's x and y in the window as the software
   rasteriser takes them (30 and 31: its place for a triangle with one w,
   its place in steps, port_raster_snap, for one weighed through 1/w). */
#define PORT_PIXEL_CORNER_FLOATS 32
#define PORT_PIXEL_CORNER_W 3
#define PORT_PIXEL_CORNER_COLOR 4
#define PORT_PIXEL_CORNER_SPECULAR 8
#define PORT_PIXEL_CORNER_TEXTURE 12
#define PORT_PIXEL_CORNER_FOG 28
#define PORT_PIXEL_CORNER_OVER_W 29
#define PORT_PIXEL_CORNER_X 30
#define PORT_PIXEL_CORNER_Y 31
/* the record, after the three corners: the triangle's level of detail on
   the four stages (0); its depth plane or its plane of 1/w (4 to 8,
   port_triangle_depth_plane's five); the triangle's first float in the
   buffer (9) and 1 for a triangle weighed through 1/w (10); round 354:
   for one weighed through 1/w, one over its area in steps as the software
   path takes it, with the area's sign (11: the shader turns no edge), for
   one weighed by its planes one over their denominator, as
   graphics_raster.c takes it; its
   planes of each coordinate over w on the four stages (12 to 59,
   port_lod_planes's numbers in order); round 346: with the depth on z,
   the window z at the triangle's first corner (the depth offset in it)
   and its changes across a pixel in x and in y (60 to 62,
   port_triangle_z_plane's first three; the place less a half is the
   plane's at 7 and 8). The vertex shader passes all of it on flat. */
#define PORT_PIXEL_RECORD (3 * PORT_PIXEL_CORNER_FLOATS)
#define PORT_PIXEL_RECORD_FLOATS 64
#define PORT_PIXEL_TRIANGLE_FLOATS (PORT_PIXEL_RECORD + PORT_PIXEL_RECORD_FLOATS)
#define PORT_PIXEL_RECORD_LODS 0
#define PORT_PIXEL_RECORD_PLANE 4
#define PORT_PIXEL_RECORD_FIRST 9
#define PORT_PIXEL_RECORD_THROUGH_W 10
#define PORT_PIXEL_RECORD_OVER_AREA 11
#define PORT_PIXEL_RECORD_LOD_PLANES 12
#define PORT_PIXEL_RECORD_Z_PLANE 60
/* a corner's place in the software rasteriser's steps (PORT_RASTER_STEP
   of a pixel, the pixel's centre on the whole step); 0 for a place too far
   out to have one */
int port_raster_snap(float value, long *out);
/* lane 2's round 250: a triangle's three corners' places in steps at once
   (each as port_raster_snap gives it, the rounding read once for the six);
   a bit for each place that has a step: 1, 2, 4 the corners' x, 8, 16, 32
   their y */
unsigned port_raster_snap_corners(float const x[3], float const y[3], long step_x[3], long step_y[3]);
/* the SPIR-V words (count of them in count), from malloc; NULL when out
   of memory. The vertex shader passes twenty-four vectors on (the
   place, then twenty-three to the fragment shader at locations 0 to 22:
   the colour, the specular colour, the four texture coordinates; flat,
   the triangle's four levels of detail and its depth plane or plane of
   1/w in two vectors; the fog factor in the next one's first part; and
   flat, the planes of the four coordinates over w on the four stages in
   twelve, and since round 346 the plane of the window z in one). */
uint32_t *port_shader_vertex(size_t *count);
uint32_t *port_shader_fragment(struct port_shader_key const *key, size_t *count);
/* whether the shaders pass no more parts from one to the next than every
   device takes (set before the first is made) */
void port_shader_few_parts(int few);
/* makes the draw's pixel stage into a host shader and pipeline once per
   shape (graphics_vulkan.c); 1 when the host device took it */
int port_vulkan_pixel_shader(struct port_pixel_state const *state);
/* a draw through the pixel stage by the drawing backend (graphics_vulkan.c):
   its shader, its textures as host images, the blend, depth and stencil
   tests as the pipeline's state, its constants in a uniform buffer; on the
   target's image and the depth buffer's. 0 when the backend did not draw
   it (the caller draws it in memory, after port_vulkan_memory_range on
   the target and the depth buffer), 1 when it did, 2 when it did and the
   check wants the same draw in memory too (then port_vulkan_software_drew
   after it) */
/* round 373: the same draw from its vertices and its triangles' places in
   them (port_assemble_places) */
int port_vulkan_pixel_draw_places(struct port_target const *target, struct port_vertex_out const *vertices,
	unsigned const (*places)[3], unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask,
	struct port_pixel_state const *pixel);
/* round 373: the draws made through a stipple pattern with a hole */
unsigned long port_vulkan_stipple_draws(void);
/* round 373: the shapes of the run before (graphics_vulkan.c): read from
   the list, made ahead by its thread, of them taken by a draw, waited for
   by one, and pipelines a draw made itself */
void port_vulkan_shapes_counts(unsigned long counts[5]);
/* the driver's code: the bytes this run began with, those written last, how
   often */
void port_vulkan_code_counts(unsigned long counts[3]);
/* round 377: a level's shapes worked out from the materials the game has
   loaded for it and made before its first frame (graphics_vulkan.c). The
   device calls it at a clear and at a present; it looks at three pointers
   unless a level has just come */
void port_vulkan_level(void);
struct port_vulkan_level_counts
{
	unsigned long levels;        /* since the start; the rest are the last level's */
	unsigned long shapes;        /* the passes told of, each with a shape's key */
	unsigned long had;           /* of them on the host device already */
	unsigned long told;          /* different shapes put on the list */
	unsigned long over;          /* passes left out: the list full */
	unsigned long made, in_time; /* made ahead, and of them before the game went on */
	unsigned long walk, waited;  /* microseconds: the materials gone through, all of it */
	unsigned long met, taken;    /* the shapes a draw then wanted that were on the list, and found made */
	unsigned long own;           /* pipelines the level's draws made themselves */
	unsigned long stood;         /* shapes drawn with an open one until their own was made */
	unsigned long standing;      /* and those still drawn so */
	unsigned long unused;        /* made for an earlier level and given back undrawn */
};
void port_vulkan_level_counts(struct port_vulkan_level_counts *out);
/* round 380: pipelines made ahead of a level and undrawn when the next one
   came: taken by that one, kept behind it for a later one */
void port_vulkan_level_handed(unsigned long counts[2]);
/* round 380: whether a piece of so many megabytes fits the host device, one
   is held back, or that one let go (port/window/window.h's three words; the
   window's watch over the addresses asks), and for the notes the questions,
   those that had something let go first, and those answered no */
int port_vulkan_room(int what, unsigned megabytes);
void port_vulkan_room_asks(unsigned long counts[3]);
/* round 378: the shapes of the game's own passes (graphics_own.c): put on
   the list at the start, made, taken by a draw */
void port_vulkan_own_counts(unsigned long counts[3]);
/* round 377: pipelines given back after a draw, given back undrawn, made
   again after they went; those there now that a draw used, and those made
   ahead that none has asked for yet */
void port_vulkan_pipeline_counts(unsigned long counts[5]);
/* whether the state sent last names a pipeline that was given back: never (round 378) */
int port_vulkan_state_stale(void);
/* of a level's shapes no draw took yet, those there though a likelier one was given back: none (round 378) */
int port_vulkan_out_of_turn(void);

/* ---- a level's materials (graphics_level.c, round 377) ---- */

/* one different pass of the loaded materials: the layer the game draws it
   in, how many passes come to it, how far it is from the likeliest way (0),
   the stages that read what the game has drawn (a bit each), whether it
   is drawn through a stipple pattern with holes, and whether each of its
   textures is known to have one level alone (round 378: a level's bitmaps
   are not) */
struct port_level_pass
{
	int layer, stipple;
	unsigned uses, rank, surfaces;
	int one_level;
	unsigned chance;                     /* of a hundred, how many like it are drawn (port_level_chance); 0 for the game's own */
};
/* the device's states that a pass is set in, kept and put back */
struct port_level_saved
{
	DWORD render[PORT_RENDER_STATE_COUNT], stages[PORT_TEXTURE_STAGES][32];
	struct D3DBaseTexture *textures[PORT_TEXTURE_STAGES];
	D3DPIXELSHADERDEF program;
	int has_program;
};
void port_level_save(struct port_level_saved *saved);
void port_level_restore(struct port_level_saved const *saved);
void port_level_state_of(D3DPIXELSHADERDEF *program, struct D3DBaseTexture *textures[PORT_TEXTURE_STAGES]);
/* round 378 (graphics_own.c): the same for the passes the game's own code
   draws, which no material names: those of the menus, of the levels, or
   both (when), up to a rank (0 drawn in nearly every run, 1 the rest);
   their layer is PORT_LEVEL_OWN. How many */
#define PORT_OWN_MENUS 1
#define PORT_OWN_LEVELS 2
#define PORT_OWN_ALWAYS 3
#define PORT_LEVEL_OWN (-1)
int port_own_passes(int when, int most_rank, int (*pass)(struct port_level_pass const *, void *), void *context);
int port_own_count(int most_rank);
/* 0 no level is there, 1 the one of the call before, 2 a new one */
int port_level_arrived(void);
/* whether the level there is the menus' */
int port_level_menus(void);
/* calls pass for each different pass, the likeliest first, with the
   device's states and textures set as the game would for it, until it
   answers 0; the states are as before after it. How many there were */
int port_level_passes(int (*pass)(struct port_level_pass const *, void *), void *context);
struct port_level_counts
{
	unsigned long materials, passes, different, told, over;
};
void port_level_counts_of(struct port_level_counts *out);
/* round 373 (graphics_shapes.c): the list's file. Opened for records of
   size bytes, at most room of them read: how many (0 with no list); a
   record read, those the last run used first; one this run uses for the
   first time; closed (port_shapes_end_file: no more added) */
int port_shapes_open(size_t size, int room);
/* whether a list is wanted at all (HALO2_PORT_SHAPES is not 0) */
int port_shapes_wanted(void);
void const *port_shapes_at(int i);
void port_shapes_add(void const *record);
void port_shapes_end_file(void);
void port_shapes_close(void);
/* graphics_code.c: the driver's finished code, kept from start to start. The
   card and driver it is for, as the interface gives them */
struct port_code_card
{
	uint32_t vendor, device, driver;
	uint8_t mark[16];                    /* the driver's own, another one with each of its versions */
};
/* the driver's own head of its bytes: its length, its version (1), the
   card's maker and number, the driver's mark */
#define PORT_CODE_DRIVER_HEAD 32
#define PORT_CODE_FILE "driver-code.bin"
#if defined(__APPLE__) && !defined(PORT_CODE_BYTES)
/* MoltenVK's cache holds each shader's Metal source: a level's shapes come past 32 MB, and a buffer too small for
   all of it gets nothing at all, so the file stopped growing there and was then forgotten */
#define PORT_CODE_BYTES (256u << 20)
#endif
#ifndef PORT_CODE_BYTES                  /* (a test's build has less) */
#define PORT_CODE_BYTES (32u << 20)      /* the most of the driver's bytes kept in the file */
#endif
#define PORT_CODE_FOLDER "driver-code"
#define PORT_CODE_FOLDER_MOST "256M"     /* and of its own folder, as the driver takes it */
/* whether any is kept at all (HALO2_PORT_DRIVER_CODE is not 0) */
int port_code_wanted(void);
/* the driver's own folder in the port's: called before the loader is opened */
void port_code_folder(void);
int port_code_whole(struct port_code_card const *card, void const *bytes, size_t size);
void *port_code_read(struct port_code_card const *card, size_t *size);
int port_code_write(struct port_code_card const *card, void const *bytes, size_t size);
void port_code_forget(void);
int port_vulkan_pixel_draw(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel);
/* the check: the software path drew the same draw in memory, within the
   rectangle (and on the depth buffer's memory): the kept copies follow,
   so what was drawn is not taken for the game's own writes */
void port_vulkan_software_drew(struct port_target const *target, DWORD x0, DWORD y0, DWORD x1, DWORD y1,
	struct port_pixel_state const *pixel);
/* the backend's pixel stage, for the notes: draws it drew; draws it left to
   the software path because the host device refused the shader, a texture
   it could not take, a border colour it has not, the depth buffer, and
   any other reason; texture images made and texture uploads; samplers;
   pipelines made and refused; and the check's pixels: compared pixels
   that differed by one step in a byte at most, by two to four, by more;
   and the frames whose differing pixels were each one step apart at most
   but too many for the check's few (the pixel stage's filtered and
   weighed colours: not counted as different); the depth buffers whose
   differing depths were each one step apart at most, with the same
   stencils (the depth from 1/w: not counted as different); render
   targets read as textures from their own images (no copy to the memory);
   round 346: of the draws, those drawn in the depth buffer's pass alone
   (no colour written) */
#define PORT_VULKAN_PIXEL_COUNTS 31
void port_vulkan_pixel_counts(unsigned long counts[PORT_VULKAN_PIXEL_COUNTS]);
/* the shapes the host device took, refused, and those past the backend's
   room for them */
void port_vulkan_shader_counts(unsigned long counts[3]);
/* how many of the shapes made weigh a pixel's colours and coordinates
   themselves, in the software rasteriser's steps (port_shader_key's
   weigh) */
unsigned long port_vulkan_weighing_shapes(void);
/* how many blend the pixel with the target's themselves (port_shader_key's
   blend) */
unsigned long port_vulkan_blending_shapes(void);
/* round 355: how many test the depth early (port_shader_key's depth_read) */
unsigned long port_vulkan_depth_reading_shapes(void);

/* ---- the visibility tests (graphics_visibility.c) ----

   The game begins a test with push words of its own (visibility_slots_draw,
   render_filters_and_visibility.cpp: method 0x17c8 with two words, 1 and 1): the first
   clears the pixel count, the second (0x17cc) turns counting on. Its draw
   follows, then D3DDevice_EndVisibilityTest(index), and a frame or two
   later D3DDevice_GetVisibilityTestResult(index) gives the pixels that
   passed. Every draw while counting is on adds the pixels that pass its
   tests (stencil, depth, alpha; written or not, as the colour write mask
   says): the software path's at once, the backend's through a host
   occlusion query read when the host device has finished it. */
#define PORT_PUSH_REPORT_CLEAR 0x17c8   /* 1: the pixel count goes back to 0 */
#define PORT_PUSH_PIXEL_COUNT 0x17cc    /* not 0: draws count their pixels */
/* the push words' two methods (graphics_draw.c's reader) */
void port_visibility_clear(DWORD value);
void port_visibility_enable(DWORD value);
/* the test the draws count for now: a number that is one more at each
   clear, 0 while counting is off */
unsigned long port_visibility_serial(void);
/* the software path drew a draw while counting was on: the pixels that
   passed; answer 1 when they are the test's (the draw was the software
   path's alone), 0 when the backend drew it too and they are the check's
   twin of the backend's count */
void port_visibility_software(unsigned long pixels, int answer);
/* the target layer's draws while a test counts, for the log: what 0 a
   draw given to it, 1 its triangles past the cull (triangles), 2 a draw
   either path drew */
void port_visibility_draw(int what, unsigned long triangles);
/* round 379: a draw given a vertex at a time begins, in a frame left out
   too: whether it is the one whose count says if the game draws its water
   (water_draw_visibility_quad's, which marks the stencil) */
void port_visibility_drawing(void);
/* the backend made a query for the test with this serial, and later read
   its result */
void port_visibility_query_made(unsigned long serial);
void port_visibility_query_read(unsigned long serial, unsigned long pixels);
/* the backend reads the queries of the test with this serial, waiting for
   the host device if it must (graphics_vulkan.c; nothing when it is off
   or has none). Round 372: what is finished is read first, then only the
   test's own commands are waited for */
void port_vulkan_queries_settle(unsigned long serial);
/* round 372, for the notes and the tests: how those reads went (0 the
   count was there, 1 its submission alone was waited for, 2 everything
   given was), the same for the textures let go to make room for others
   (0 nothing read them any more; 3 those a draw not finished may still
   read, of which there are none), and the waits for everything the host device was given, by
   what asked: its name, how many, their time (0 where the times are not
   read, graphics_time.c) */
#define PORT_VULKAN_SETTLES 3
#define PORT_VULKAN_DRAINS 11
struct port_vulkan_waits
{
	unsigned long settles[PORT_VULKAN_SETTLES], lets[PORT_VULKAN_SETTLES + 1];
	char const *names[PORT_VULKAN_DRAINS];
	unsigned long drains[PORT_VULKAN_DRAINS], milliseconds[PORT_VULKAN_DRAINS];
};
void port_vulkan_waits_of(struct port_vulkan_waits *out);
/* round 371: the same for the queries of the commands the host device has
   finished by now, with no wait */
void port_vulkan_queries_look(void);
/* round 371: whether a frame's copy for the window or the frame file
   (port_vulkan_present) is there to take without a wait */
int port_vulkan_window_ready(void);
/* whether the backend counts its draws' pixels exactly (the host device's
   precise occlusion queries; without them a query may give any number
   above 0 for a draw with a pixel that passed), for the notes */
int port_vulkan_queries_precise(void);
/* for the notes: tests ended, results read, results read with the check
   whose two counts differed, the largest difference, the backend's
   queries made, read, and lost (their test's entry went to a later test
   before they were read), tests ended with no clear before them, and
   (round 371) tests ended in a frame left out, reads answered with the
   last count known for the same slot */
#define PORT_VISIBILITY_COUNTS 10
void port_visibility_counts(unsigned long counts[PORT_VISIBILITY_COUNTS]);

/* a log line on the host's standard error, at most once per message */
void port_graphics_note(char const *message);
/* whether the program has so many megabytes of addresses left (graphics_memory.c) */
int port_addresses_left(unsigned megabytes);

/* ---- where a frame's time goes (graphics_time.c, round 349) ----

   The drawing thread's time by the device's parts; the time in no part
   is the game's own. port_time_enter(part) and port_time_leave() pair up
   around a part (nested parts take their time out of the outer one's);
   port_time_frame() ends a frame (D3DDevice_Swap's end). */
enum port_time_part
{
	PORT_TIME_GAME,     /* in no part: the game's own code and the device's small calls */
	PORT_TIME_PUSH,     /* the push words the game wrote itself, run (their draws apart) */
	PORT_TIME_VERTEX,   /* the vertex stage: the streams read, the game's vertex programs run */
	PORT_TIME_DRAW,     /* a draw's triangles: put together, cut and culled (graphics_target.c) */
	PORT_TIME_RECORD,   /* the backend's recording of a draw (its corners, its commands) */
	PORT_TIME_HASH,     /* the bytes of each texture a draw reads, hashed to see whether they changed */
	PORT_TIME_TEXTURE,  /* a texture's texels decoded into the staging ring for the backend */
	PORT_TIME_PIPELINE, /* the backend's shaders and pipelines made (the host device compiles them) */
	PORT_TIME_MEMORY,   /* the game's memory to the backend's images and back */
	PORT_TIME_WAIT,     /* the host device working through the commands recorded (submit and wait) */
	PORT_TIME_RASTER,   /* the software rasteriser (headless, or the check's twin of a draw) */
	PORT_TIME_CLEAR,    /* clears */
	PORT_TIME_PRESENT,  /* the present: the back buffer's image brought up to date */
	PORT_TIME_CHECK,    /* the check's comparisons at a present */
	PORT_TIME_FILE,     /* the frame file and its notes */
	PORT_TIME_PACE,     /* D3DDevice_Swap's wait for the presentation interval */
	PORT_TIME_PARTS
};
struct port_time_totals
{
	uint64_t ns[PORT_TIME_PARTS];      /* each part's own time */
	uint64_t wait_ns[PORT_TIME_PARTS]; /* the waits for the host device, by the part that asked */
	unsigned long waits[PORT_TIME_PARTS];
	unsigned long frames;              /* frames ended */
	uint64_t frame_ns, slowest_ns;     /* their time, and the longest one's */
	unsigned long draws, triangles;    /* at the last frame's end (the per-frame rows) */
	unsigned long other_threads;       /* parts entered on a thread not measured */
	/* what the backend recorded (port_time_count): render passes begun,
	   of them on a framebuffer other than the pass before's, layout
	   changes (pipeline barriers), copies between buffers and images */
	unsigned long counts[4];
	unsigned long counts_at_frame[4];
};
enum port_time_counted
{
	PORT_COUNT_PASSES,
	PORT_COUNT_SWITCHES,
	PORT_COUNT_BARRIERS,
	PORT_COUNT_COPIES
};
/* a render pass begun on this framebuffer (a handle's bits), a barrier or
   a copy recorded (graphics_vulkan.c) */
void port_time_pass(uint64_t framebuffer);
void port_time_count(int what);
void port_time_enter(int part);
void port_time_leave(void);
void port_time_frame(void);
/* the steady clock in nanoseconds where the times are read (the frame
   times' file, the frame file's notes, the lines for slow frames), else 0 */
uint64_t port_time_clock(void);
void port_time_totals_get(struct port_time_totals *out);
char const *port_time_part_name(int part);

/* ---- why a frame took long (graphics_slow.c) ----

   The backend counts what it does in the rare and long steps of a frame,
   and says before a wait for the card what the wait is for; a frame that
   took far longer than those before it gets a line in the log. All of it
   on the game's thread. */
enum port_slow_counted
{
	PORT_SLOW_SHADERS,         /* shaders the card's driver made while the draw waited */
	PORT_SLOW_SHADERS_IN_HAND, /* and those a thread of the port was still making */
	PORT_SLOW_LEVELS,          /* levels that came, with their shaders made before their first picture */
	PORT_SLOW_TEXTURES,        /* textures' images made and filled */
	PORT_SLOW_TEXTURES_AGAIN,  /* images filled once more, as the texture's bytes had changed */
	PORT_SLOW_TEXTURE_BYTES,   /* the bytes written for both */
	PORT_SLOW_COUNTS
};
struct port_slow_why
{
	char const *words;
	uint64_t ns;
};
struct port_slow_frame
{
	uint64_t frame_ns, usual_ns;         /* the frame's time, and about what those before it took */
	uint64_t ns[PORT_TIME_PARTS];        /* its parts' times */
	uint64_t worked_ns;                  /* what the game's thread had a processor for outside the timed parts */
	unsigned long second;                /* since the first frame */
	unsigned long draws, triangles;
	int on_card;                         /* the card draws, not the software path */
	unsigned long left_out;              /* slow frames before it that got no line */
	unsigned long counts[PORT_SLOW_COUNTS];
	struct port_slow_why whys[4];
};
uint64_t port_slow_over(void);           /* the nanoseconds a frame may take, 0 never too many */
void port_slow_count(int what, unsigned long number);
void port_slow_waits_for(char const *words);
void port_slow_waited(uint64_t ns);
int port_slow_judge(uint64_t *usual, uint64_t frame_ns, uint64_t limit);
void port_slow_text(char *out, size_t room, struct port_slow_frame const *frame);
void port_slow_frame(struct port_slow_frame *frame);

/* ---- what the game sets and the device passes over (graphics_passed.c) ----

   HALO2_PORT_PASSED_OVER: the device counts each render state and stage
   state set by what becomes of it, each draw made under a value it does
   not carry out, and each clear by its flags, and writes the list at the
   end of a run. port_passed_on is -1 until the setting is read, then 0 or
   1; the calls below do nothing while it is 0. */
extern int port_passed_on;
int port_passed_read(void);
static inline int port_passed_asked(void)
{
	return port_passed_on < 0 ? port_passed_read() : port_passed_on;
}
void port_passed_render_state(DWORD state, DWORD value);
void port_passed_stage_state(DWORD stage, DWORD state, DWORD value);
void port_passed_draw(D3DPRIMITIVETYPE primitive);
void port_passed_clear(DWORD flags);
/* scissor rectangles, a back buffer scale and a constant mode other than
   the ones the game's source passes */
enum
{
	PORT_PASSED_SCISSORS,
	PORT_PASSED_SCALE,
	PORT_PASSED_CONSTANT_MODE
};
void port_passed_other(int what);
/* for the tests: a render state's (stage below 0) or a stage state's sets
   by kind (done, not read but the device's way, read with a value not
   known, not read) and the draws under a value of the last two kinds; and
   the draws, clears, draws with no pixel program, of them with a texture
   on stage 0, draws with a compare word, clears with a bit not known; and
   the three calls counted by port_passed_other */
void port_passed_counts_of(int stage, DWORD state, unsigned long counts[5]);
unsigned long port_passed_unset_of(int stage, DWORD state);
void port_passed_totals(unsigned long counts[6]);
void port_passed_others(unsigned long counts[3]);
void port_passed_fog(unsigned long counts[2]);

#endif
