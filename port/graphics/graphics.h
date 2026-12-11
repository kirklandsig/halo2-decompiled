/* port/graphics/graphics.h: what the headless graphics device's own files
   share (host code only, never included by a game file): the export macro
   that gives each call the game's symbol and calling convention, the
   device object the game reaches through D3D__pDevice, the video memory
   window, the resource bookkeeping and the state the calls keep.

   The device includes the platform layer's graphics headers, so every call
   it defines is checked against the declaration the game is compiled with
   (PORT_GFX_EXPORT declares port_<name> with the type of the header's
   <name>). The few calls the game declares itself (the D3D scope in
   unknown_015d00.cpp and unknown_020560.cpp, the palette header call in
   unknown_0158f0.cpp) are declared below as the game writes them. */
#ifndef PORT_GRAPHICS_H
#define PORT_GRAPHICS_H

#include <stddef.h>
#include <stdint.h>

#include "system_types.h"
#include "graphics_device.h"

/* PORT_GFX_EXPORT(Name, "_Name@N"): the game's objects (Microsoft ABI)
   call a standard-call C function by its Microsoft name; the host's
   linker sees that spelling as an ordinary symbol, so the device's
   function takes it as its assembler name */
#define PORT_GFX_EXPORT(name, symbol) __typeof__(name) port_##name __asm__(symbol)

/* ---- calls the game declares itself ---- */

/* namespace D3D (unknown_015d00.cpp, unknown_0158f0.cpp,
   unknown_020560.cpp, unknown_01cf50.cpp, unknown_023540.cpp): C++
   names, so each is defined under its Microsoft name directly */
DWORD volatile *__stdcall port_MakeRequestedSpace(DWORD fallback_size, DWORD requested_size)
	__asm__("?MakeRequestedSpace@D3D@@YGPCKKK@Z");
DWORD __stdcall port_SetFence(DWORD flags) __asm__("?SetFence@D3D@@YGKK@Z");
void __thiscall port_LazySetStateVB(void *device, DWORD value) __asm__("?LazySetStateVB@CDevice@D3D@@QAEXK@Z");
void __stdcall port_BlockOnResource(struct D3DResource *resource)
	__asm__("?BlockOnResource@D3D@@YGXPAUD3DResource@@@Z");
void __stdcall port_FindSurfaceWithinTexture(struct D3DPixelContainer *container, DWORD face, UINT level,
	BYTE **bits, DWORD *pitch, DWORD *width, DWORD *height, DWORD *slice)
	__asm__("?FindSurfaceWithinTexture@PixelJar@D3D@@YGXPAUD3DPixelContainer@@KIPAPAEPAK222@Z");
/* the push segment size the game reads (static member of D3D::CDevice) */
extern DWORD port_push_segment_size __asm__("?m_PushSegmentSize@CDevice@D3D@@2KA");

/* unknown_0158f0.cpp: extern "C" VOID WINAPI XGSetPaletteHeader(D3DPALETTESIZE, IDirect3DPalette8 *, UINT) */
void __stdcall port_XGSetPaletteHeader(D3DPALETTESIZE size, IDirect3DPalette8 *palette, UINT data)
	__asm__("_XGSetPaletteHeader@12");

/* ---- the device object ---- */

/* the words of the device the game reads and writes itself:
   +0 the push pointer and +4 the push limit (function_1ef70,
   function_1ed70, function_015d00: a write of n words needs push + n + 1 <
   limit + 0x80 words, so 0x200 bytes past the limit must be writable),
   +8 the state flags (function_1ef70 clears 0x1800 and asks for a fence
   when 0x1000 was set), and the depth clip planes at +0x1c10 and +0x1c14
   with their flag word at +0x1c18 (function_13450's inline form) */
#define PORT_DEVICE_SIZE 0x2000
#define PORT_DEVICE_CLIP_NEAR 0x1c10
#define PORT_DEVICE_CLIP_FAR 0x1c14
#define PORT_DEVICE_CLIP_FLAGS 0x1c18
#define PORT_PUSH_SLACK_WORDS 0x80

struct port_device_words
{
	DWORD *push;
	DWORD *push_limit;
	DWORD flags;
};

/* ---- video memory: the console's physical memory as the game sees it ---- */

/* The game keeps a resource's data word as a physical address and reads it
   at data | 0x80000000 (function_439d0, function_015cd0's palette),
   or write-combined at | 0xf0000000 (function_13f10's and
   function_13d80's read-backs), and stores its own data as address & 0xfffffff
   (texture_cache_bitmap_build_texture). Its own physical memory runs from 0x61000 to
   0x3145000 (function_12b400, kept by port/runtime); the device takes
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
/* bytes of the window in use and free (for the tests) */
void port_video_usage(size_t *used, size_t *free_bytes);
/* whether the write-combined view could be mapped */
int port_video_has_write_combined_view(void);

/* ---- resources ---- */

/* the common word: a reference count in the low 16 bits, the type in bits
   16-18 (function_13d80 masks 0x70000: 3 a palette, 4 a texture, 5 a
   surface; the game's own headers write 0x30001, 0x40001 and 0x50001),
   and bit 24 for a resource the device created (the game's inlined
   creation writes 0x1040001, function_0158f0) */
#define PORT_COMMON_REFCOUNT_MASK 0xffffu
#define PORT_COMMON_TYPE_PALETTE 0x30000u
#define PORT_COMMON_TYPE_TEXTURE 0x40000u
#define PORT_COMMON_TYPE_SURFACE 0x50000u
#define PORT_COMMON_TYPE_MASK 0x70000u
#define PORT_COMMON_CREATED 0x1000000u

/* the format word (the game's own texture headers,
   texture_cache_bitmap_build_texture and function_12d6d0): bit 2 a cube map, bits 4-7 the dimensions (2 or 3),
   bits 8-15 the format, bits 16-19 the levels, bits 20-31 the log2
   width, height and depth; a linear (unswizzled) one is (format << 8) |
   0x10029 with its size word holding the width - 1 (bits 0-11), the
   height - 1 (12-23) and the pitch / 64 - 1 (24-31) */
#define PORT_FORMAT_CUBEMAP 0x4u
#define PORT_FORMAT_BASE 0x9u

/* what a format code holds, from the game's own tables */
int port_format_bits(DWORD format);         /* bits per pixel */
int port_format_compressed(DWORD format);   /* 4x4 blocks */
int port_format_linear(DWORD format);       /* unswizzled (function_1d4b0's list) */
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

/* ---- the device's state (one device, as on the console) ---- */

/* PORT_RENDER_STATE_COUNT and PORT_TEXTURE_STAGES: graphics_push.h */
#define PORT_VERTEX_CONSTANTS 192    /* addresses -96 to 95 (function_12d50 writes at -96) */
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
	DWORD flicker_filter;
	BOOL soft_display_filter;
	float back_buffer_scale[2];
	/* presentation */
	unsigned long swaps;
	unsigned long persist_requests;
	/* states */
	DWORD shader_constant_mode;
	DWORD pixel_shader;
	D3DPIXELSHADERDEF pixel_shader_program;
	int has_pixel_shader_program;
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

/* a log line on the host's standard error, at most once per message */
void port_graphics_note(char const *message);

#endif
