/* port/graphics/graphics_core.h: what every file of the device shares: how a call gets the game's name, the
   device object the game reaches through its pointer, the video memory, the resources'
   bookkeeping and the state the calls keep.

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
   calls come to it through graphics_calls.c, which has the names the game's objects call by.

   PORT_GFX_EXPORT(Name, "_Name@N"): a function the game's objects call directly (the push buffer's,
   graphics_push.c). They (Microsoft ABI) call a standard-call C function by its Microsoft name; the
   host's linker sees that spelling as an ordinary symbol, so the function takes it as its assembler
   name */
#define PORT_GFX_CALL(name) __typeof__(name) port_##name
#define PORT_GFX_EXPORT(name, symbol) __typeof__(name) port_##name PORT_SYMBOL(name, symbol)

/* ---- calls the game declares itself ---- */

/* namespace D3D (push_buffer_reserve.cpp, texture_creation.cpp,
   render_filters_and_visibility.cpp, render_device.cpp, fullscreen_passes.cpp): C++
   names, so each is defined under its Microsoft name directly */
DWORD volatile *__stdcall port_MakeRequestedSpace(DWORD fallback_size, DWORD requested_size)
	__asm__("?MakeRequestedSpace@D3D@@Y" PORT_CC("G") "PCKKK@Z");
DWORD __stdcall port_SetFence(DWORD flags) __asm__("?SetFence@D3D@@Y" PORT_CC("G") "KK@Z");
void __thiscall port_LazySetStateVB(void *device, DWORD value) __asm__("?LazySetStateVB@CDevice@D3D@@QA" PORT_CC("E") "XK@Z");
/* (these two come through graphics_calls.c) */
void __stdcall port_BlockOnResource(struct D3DResource *resource);
void __stdcall port_FindSurfaceWithinTexture(struct D3DPixelContainer *container, DWORD face, UINT level,
	PORT_ADDRESS(BYTE *) *bits, DWORD *pitch, DWORD *width, DWORD *height, DWORD *slice);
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
#define PORT_VIDEO_PAGE 0x1000u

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
/* (graphics_formats.c) the device format of one of the game's bitmap formats, swizzled or linear, -1 for none */
int port_format_of_bitmap(int bitmap_format, int linear);
/* what a format code holds, from the game's own tables */
int port_format_bits(DWORD format);         /* bits per pixel */
int port_format_compressed(DWORD format);   /* 4x4 blocks */
int port_format_linear(DWORD format);       /* unswizzled (bitmap_format_from_surface_format's list) */
/* the offset, in texels, of a texel in a swizzled level of width x height
   (bitmap_get_swizzled_offsets's order; graphics_texel_reads.c): the textures' reads and
   the swizzled colour targets' copies (graphics_target.c) */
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
/* (graphics_resources.c) a texture stage was given another texture or palette than this header: it
   goes now where the game has released its last reference and no other stage has it set */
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

/* (graphics_state.c) the render state a simple state's method word names, -1 for none */
int port_simple_state(DWORD method);
/* the push buffer (graphics_push.c): a pointer with room for that many words, which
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
   lays out the inline vertex array. With a second thread for the
   drawing the words go into its queue (graphics_second.h), which runs
   them by port_push_words. */
void port_push_run(void);
void port_push_words(DWORD const *words, DWORD count);
void port_push_resync(void);
void port_push_vertex_anew(void);
void port_inline_attributes(void const *table);
/* push words read, and those passed over (methods not run) */
void port_push_counts(unsigned long *read, unsigned long *passed);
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
void port_blank_wait(long long const volatile *count, long long until);
void port_vblank_stop(void);
/* the vertices of the primitive being given that are not run yet, run now
   (graphics_draw.c): before the vertex program or its constants change */
void port_draw_held_run(void);

/* ---- the device's log and its own files ---- */

/* a log line on the host's standard error, at most once per message (graphics_log.c) */
void port_graphics_note(char const *message);
/* whether the program has so many megabytes of addresses left (graphics_memory.c) */
int port_addresses_left(unsigned megabytes);
/* (graphics_files.c) the path of a file of this name in the port's own folder; 0 where there is no
   such folder or the path is too long */
int port_own_file(char *out, size_t room, char const *name);
/* a file that was written whole beside another takes its name and its place, so that a run stopped
   before leaves the old one; where it cannot, it goes. 1 when it is there */
int port_file_replace(char const *written, char const *path);
/* sums over bytes, going on from the one given: FNV-1a, a byte at a time, and a faster one of its kind, eight at a time */
#define PORT_HASH32 2166136261u
#define PORT_HASH64 0xcbf29ce484222325ull
uint32_t port_hash32(uint32_t hash, void const *bytes, size_t count);
uint64_t port_hash64(uint64_t hash, void const *bytes, size_t count);

#endif
