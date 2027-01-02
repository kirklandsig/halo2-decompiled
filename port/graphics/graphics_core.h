/* port/graphics/graphics_core.h: what every file of the device shares: how a call gets the game's name, the
   device object the game reaches through its pointer, the video memory, the resources'
   bookkeeping, the state the calls keep, the push buffer's functions, the log, the device's
   own files and the hashes. Start at struct port_graphics_state: most calls store into it.

   The device includes the platform layer's graphics headers, so every call it defines is checked
   against the declaration the game is compiled with (PORT_GFX_EXPORT declares port_<name> with the
   type of the header's <name>). The few calls the game declares itself are declared below as the
   game writes them. */
#ifndef PORT_GRAPHICS_CORE_H
#define PORT_GRAPHICS_CORE_H

#include <stddef.h>
#include <stdint.h>

#include "system_types.h"
#include "graphics_device.h"
#include "../compat/symbol_names.h"
#include "graphics_test_calls.h"

/* PORT_GFX_CALL(Name): port_<Name>, the device's function for a call of the game's. The game's own
   calls come to it through graphics_calls.c and graphics_calls_after.c, under the names the game's objects call by.

   PORT_GFX_EXPORT(Name, "_Name@N"): a function the game's objects call directly (the push buffer's,
   graphics_push.c). On x86 the function takes its Microsoft standard-call name as its assembler
   name. On ARM it takes the plain C name (symbol_names.h). */
#define PORT_GFX_CALL(name) __typeof__(name) port_##name
#define PORT_GFX_EXPORT(name, symbol) __typeof__(name) port_##name PORT_SYMBOL(name, symbol)

/* ---- calls the game declares itself ---- */

/* MakeRequestedSpace returns writable space in the push buffer for the game's commands.
   The first three D3D calls have C++ names, so they are defined directly
   under their Microsoft names. */
DWORD volatile *__stdcall port_MakeRequestedSpace(DWORD fallback_size, DWORD requested_size)
	__asm__("?MakeRequestedSpace@D3D@@Y" PORT_CC("G") "PCKKK@Z");
DWORD __stdcall port_SetFence(DWORD flags) __asm__("?SetFence@D3D@@Y" PORT_CC("G") "KK@Z");
void __thiscall port_LazySetStateVB(void *device, DWORD value) __asm__("?LazySetStateVB@CDevice@D3D@@QA" PORT_CC("E") "XK@Z");
/* (these two come through graphics_calls_after.c) */
void __stdcall port_BlockOnResource(struct D3DResource *resource);
void __stdcall port_FindSurfaceWithinTexture(struct D3DPixelContainer *container, DWORD face, UINT level,
	PORT_ADDRESS(BYTE *) *bits, DWORD *pitch, DWORD *width, DWORD *height, DWORD *slice);
/* the push segment size the game reads (static member of D3D::CDevice) */
extern DWORD port_push_segment_size __asm__("?m_PushSegmentSize@CDevice@D3D@@2KA");
/* texture_creation.cpp: extern "C" VOID WINAPI XGSetPaletteHeader(D3DPALETTESIZE, IDirect3DPalette8 *, UINT) */
void __stdcall port_XGSetPaletteHeader(D3DPALETTESIZE size, IDirect3DPalette8 *palette, UINT data)
	PORT_SYMBOL(XGSetPaletteHeader, "_XGSetPaletteHeader@12");

/* D3DRS_COLORWRITEENABLE uses the low bit of each byte, with alpha in the top byte. */
#define PORT_WRITE_RGB 0x00010101u
#define PORT_WRITE_RGBA 0x01010101u

/* ---- the device object ---- */

/* the device words used by the game and the depth clip setter:
   +0 the push pointer and +4 the push limit. immediate_primitive_end and
   immediate_draw_line_strip ask for space at or past the limit. push_buffer_reserve
   tests push + n + 1 < limit + 0x80 words, allowing 0x200 bytes of slack.
   +8 the state flags (immediate_primitive_end clears 0x1800 and asks for a fence
   when 0x1000 was set), and the depth clip planes at +0x1c10 and +0x1c14
   with their flag word at +0x1c18 (D3DDevice_SetDepthClipPlanes in graphics_state.c) */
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
   or accesses it write-combined at | 0xf0000000 (back_buffer_swap reads pixels there
   and screen_overlay_draw writes them), and stores its own data as address & 0xfffffff
   (texture_cache_bitmap_build_texture). Its own physical memory runs from 0x61000 to
   0x3145000 (physical_memory_reserve_game_range, kept by port/runtime); the device takes
   what lies above it, up to the console's 64 MB, for the resources it
   creates. This range runs from 0x3145000 to 0x4000000. The device maps
   the same memory at 0x83145000 and 0xf3145000. If it cannot map both
   views, it tries the cached view at 0x83145000 alone.
   port_video_has_write_combined_view reports whether the second view exists. */
#define PORT_PHYSICAL_START 0x61000u
#define PORT_VIDEO_PHYSICAL_START 0x3145000u
#define PORT_VIDEO_PHYSICAL_END 0x4000000u
#define PORT_VIDEO_CACHED 0x80000000u
#define PORT_VIDEO_WRITE_COMBINED 0xf0000000u
#define PORT_VIDEO_PAGE 0x1000u

/* ---- resources ---- */

/* the common word: a reference count in the low 16 bits, the type in bits
   16-18 (mask 0x70000: 3 a palette, 4 a texture, 5 a surface,
   with 0x30001, 0x40001 and 0x50001 for their headers with one reference),
   and bit 24 for a resource the device creates (port_resource_new
   gives a new texture 0x1040001) */
#define PORT_COMMON_REFCOUNT_MASK 0xffffu
#define PORT_COMMON_TYPE_PALETTE 0x30000u
#define PORT_COMMON_TYPE_TEXTURE 0x40000u
#define PORT_COMMON_TYPE_SURFACE 0x50000u
#define PORT_COMMON_TYPE_MASK 0x70000u
#define PORT_COMMON_CREATED 0x1000000u
/* the format word (the game's own texture headers,
   texture_cache_bitmap_build_texture and texture_cache_level_build_texture): bits 0 and 3 set in every one
   the device makes (PORT_FORMAT_BASE), bit 2 a cube map, bits 4-7 the dimensions (2 or 3),
   bits 8-15 the format, bits 16-19 the levels, bits 20-31 the log2
   width, height and depth; a linear (unswizzled) one is (format << 8) |
   0x10029 with its size word holding the width - 1 (bits 0-11), the
   height - 1 (12-23) and the pitch / 64 - 1 (24-31) */
#define PORT_FORMAT_CUBEMAP 0x4u
#define PORT_FORMAT_BASE 0x9u
/* (graphics_formats.c) the device format of one of the game's bitmap formats, swizzled or linear, -1 for none */
int port_format_of_bitmap(int bitmap_format, int linear);
/* what a format code holds, from the game's own tables */
int port_format_bits(DWORD format);         /* bits per pixel */
int port_format_compressed(DWORD format);   /* 4x4 blocks */
int port_format_linear(DWORD format);       /* unswizzled (bitmap_format_from_surface_format's list) */
/* the offset, in texels, of a texel in a swizzled level of width x height
   (bitmap_get_swizzled_offsets's order; graphics_texel_reads.c): the textures' reads and
   the swizzled color targets' copies (graphics_target.c) */
DWORD port_swizzle(DWORD x, DWORD y, DWORD width, DWORD height);
/* row ROW of a swizzled image of 32-bit texels, both its sides powers of two, copied to PIXELS or, with BACK, from there */
void port_swizzled_row(DWORD *image, DWORD row, DWORD width, DWORD height, DWORD *pixels, int back);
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
/* Returns the number of levels in a header's whole format word, at least 1.
   A zero level count still includes the full-size image. */
static inline __attribute__((always_inline)) DWORD port_container_levels(DWORD format)
{
	DWORD const levels = (format >> 16) & 0xf;
	return levels ? levels : 1;
}

/* Find a level's dimensions, size and byte offset in the device's layout.
   Return 0 if the header does not describe the requested face and level.
   The game packs levels together in its map textures. See graphics_samplers.c
   for their offsets. */
int port_container_level(struct D3DPixelContainer const *container, DWORD face, UINT level, struct port_level *out);
/* Return the bytes for all faces and levels in the device's layout,
   including any padding after the last level. */
DWORD port_container_bytes(struct D3DPixelContainer const *container);
/* The format and size words of a linear resource. Returns its row pitch in bytes. */
DWORD port_linear_layout(DWORD format, DWORD width, DWORD height, DWORD *format_word, DWORD *size_word);
DWORD port_linear_size_word(DWORD width, DWORD height, DWORD pitch);
/* A device-created resource starts with the header the game sees.
   The device keeps its bookkeeping after the header.
   port_resource_lookup returns the enclosing resource for a registered
   device header and NULL for a header the game makes itself. */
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
/* Frees a device-created header and any video memory it owns. The
   function itself first waits for every queued software draw, because
   the draws may still use that memory. NULL does nothing. */
void port_resource_free(struct port_resource *resource);
/* Free a stage's previous device-created texture or palette when its
   reference count is zero and no stage still uses it. The device keeps
   its frame buffers even then. See graphics_resources.c. */
void port_resource_unset(void *header);

/* ---- the device's state (one device, as on the console) ---- */

/* PORT_RENDER_STATE_COUNT and PORT_TEXTURE_STAGES are in port/platform/graphics_push.h */
#define PORT_VERTEX_CONSTANTS 192    /* addresses -96 to 95 (render_projection_set_constants writes at -96) */
#define PORT_VERTEX_REGISTERS 16

/* The three words of a vertex stream, in the order in which vertex_stream_add keeps them in s_shader_cache: the address of
   its buffer's header, the bytes from one vertex to the next and the byte at which the first begins. */
enum { PORT_STREAM_BUFFER, PORT_STREAM_STRIDE, PORT_STREAM_OFFSET, PORT_STREAM_WORDS };

struct port_graphics_state
{
	/* the device object, the game's view of it first */
	unsigned char *device;
	int exists;
	/* the push buffer */
	DWORD push_buffer_size;    /* Direct3D_SetPushBufferSize's first argument */
	DWORD *push_start;         /* the buffer: the game writes its words there and the device reads them */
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
	BOOL soft_picture_filter;
	float back_buffer_scale[2];
	/* presentation */
	unsigned long swaps;
	unsigned long flips;       /* the back and front buffers' memory exchanged (graphics_device.c) */
	unsigned long persist_requests;
	/* states */
	DWORD shader_constant_mode;
	DWORD pixel_shader;
	D3DPIXELSHADERDEF pixel_shader_program;
	int has_pixel_shader_program;
	/* the final combiner's two constants: the program's (PSFinalCombinerConstant0 and 1), or the render
	   states D3DRS_PSFINALCOMBINERCONSTANT0 and 1 when set after it
	   (shader_submit_changed_pixel_constants) */
	DWORD final_constants[2];
	float vertex_constants[PORT_VERTEX_CONSTANTS][4];
	DWORD vertex_program_address;
	DWORD *stipple;
	DWORD scissor_count;
	BOOL scissor_exclusive;
	struct D3DBaseTexture *textures[PORT_TEXTURE_STAGES];
	struct D3DPalette *palettes[PORT_TEXTURE_STAGES];
	struct D3DResource *indices;
	UINT index_base;
	/* up to 16 streams from the last nonempty D3DDevice_SetVertexShaderInputDirect call */
	DWORD streams[16][PORT_STREAM_WORDS];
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

/* Returns the render state index encoded in a simple state's method word.
   Returns -1 if the address is below the first method or falls between
   methods. The caller must check the index against the table size.
   See graphics_state.c. */
int port_simple_state(DWORD method);
/* Reserves room for the requested number of words in the push buffer.
   Returns NULL if the device or buffer is absent or the buffer cannot grow.
   The game writes the words and sets the device's push pointer just past
   them. See graphics_push.c. */
DWORD *port_push_reserve(DWORD words);
/* Creates the push buffer at the requested size or the default size.
   Increases it if needed to hold at least two segments and the extra
   space past the limit. Returns 1 on success and 0 if allocation fails. */
int port_push_create(void);
void port_push_destroy(void);
/* port_push_run processes the words the game writes between the last
   read and the current push pointer. Call it before a device call that
   needs those words. It runs them through port_push_words or sends
   them to the drawing thread's queue for port_push_words to run.
   See graphics_push.c and graphics_second.h.

   After a space request or a new buffer, port_push_resync resumes
   reading at the current push pointer. It also calls or queues
   port_push_vertex_anew, which discards any partial inline vertex.

   port_inline_attributes keeps the table the game passes with its
   vertex program. The table from vertex_shader_build_inputs describes
   the layout of the inline vertex array. NULL leaves the table in place. */
void port_push_run(void);
/* Finish queued calls and the commands the game wrote without EndPush before it reuses memory. */
void port_calls_sync(void);
void port_push_words(DWORD const *words, DWORD count);
void port_push_resync(void);
void port_push_vertex_anew(void);
void port_inline_attributes(void const *table);
/* push words read, and words passed over, including the rest of an unsupported block */
void port_push_counts(unsigned long *read, unsigned long *passed);
/* The device and recorder reject the same command bits and read the same word count.
   The recorder keeps the subchannel bits in its method number. If a command runs past the end of the block,
   the device uses the remaining values. The recorder counts the incomplete command as unread. */
#define PORT_PUSH_UNSUPPORTED 0xa0000003u
static inline DWORD port_push_word_count(DWORD header)
{
	return (header >> 18) & 0x7ff;
}

/* the push recorder (graphics_record.c): with a valid path in HALO2_PORT_PUSH_RECORD,
   each successful space request starts a block under the caller's return address.
   The first block has no caller yet. */
#define PORT_RECORD_HEADROOM_WORDS 0x80
void port_record_open(void);
int port_record_active(void);
void port_record_start(void);
DWORD *port_record_reserve(void *writer, DWORD words);
void port_record_frame(void);
void port_record_close(void);
/* the vertical blank (graphics_device.c) */
void port_vblank_start(void);
void port_blank_wait(long long const volatile *count, long long until);
void port_vblank_stop(void);
/* the vertices of the primitive being given that are not run yet, run now
   (graphics_draw.c): before the vertex program or its constants change */
void port_draw_held_run(void);

/* ---- the device's log and its own files ---- */

/* a log line on the host's standard error, at most once per message address (graphics_log.c) */
void port_graphics_note(char const *message);
/* whether the program has so many megabytes of addresses left, 1 if unknown (graphics_memory.c) */
int port_addresses_left(unsigned megabytes);
/* (graphics_files.c) the path of a file of this name in the port's own folder, which need not exist.
   0 when the path does not fit */
int port_own_file(char *out, size_t room, char const *name);
/* the most pixels that a side of the frame buffers can have */
enum { PORT_FRAME_SIDE_MOST = 4096 };

/* Replaces path with the completed temporary file written beside it.
   Writing that file first keeps the old file intact if the program stops
   before the replacement. Returns 1 on success. If the rename fails,
   tries to remove the temporary file and returns 0. */
int port_file_replace(char const *written, char const *path);
/* the little-endian word of 16 bits at P, wherever it lies */
static inline __attribute__((always_inline)) unsigned port_word16(unsigned char const *p)
{
	return p[0] | (unsigned)p[1] << 8;
}

/* Both functions continue from the supplied hash. port_hash32 uses
   FNV-1a one byte at a time. port_hash64 uses a faster variant that
   mixes eight bytes at a time, then each remaining byte. Each call
   starts a new group of eight, so splitting the input between calls
   can change the 64-bit result. */
#define PORT_HASH32 2166136261u
#define PORT_HASH64 0xcbf29ce484222325ull
uint32_t port_hash32(uint32_t hash, void const *bytes, size_t count);
uint64_t port_hash64(uint64_t hash, void const *bytes, size_t count);

#endif
