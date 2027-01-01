/* port: the console's graphics device as the game uses it (third part):
   the push buffer the game writes into directly, the push buffer callback
   interface, the vertical blank callback, depth clip planes, vertex shader
   inputs, the shader constant mode, and the device's own state tables the
   game writes directly on the console. Included by graphics_device.h (the first
   part). port/graphics has the device pointer and the state tables as plain
   data, and reads the push buffer (graphics_push.c there).

   Every value below was read from the game's own compiled code (the
   game function that shows it is named beside it). Where the game's build folds a value
   away, the value is the port's own choice and says so. */
#ifndef PORT_GRAPHICS_PUSH_H
#define PORT_GRAPHICS_PUSH_H

/* ---- push buffer words ---- */

/* Builds a method word, which starts a command in the push buffer. A method
   is the address in the graphics unit that takes the words after it.
   The count says how many words follow.
   The word is the count from bit 18 up, added to the method's address
   (effect_sprite_draw_quad builds 0x1a00 + slot * 16 with a count of 4 as
   (slot + 0x101a0) << 4, an add; immediate_draw_line_strip writes 0x41964 for one
   word at 0x1964) */
#define D3DPUSH_ENCODE(method, count) ((DWORD)((((DWORD)(count)) << 18) + (DWORD)(method)))

/* the begin/end method: immediate_primitive_end writes 0x417fc, one word */
#define D3DPUSH_SET_BEGIN_END 0x17fc

/* The inline vertex array method takes the words of vertices one after
   another. With the no-increment flag every word goes to the same address.
   Without it each word goes 4 bytes further on. effect_sprite_draw_quad
   writes 0x40201818 for eight words; the method sits below the count
   (bit 18), and bit 30 is the flag */
#define D3DPUSH_INLINE_ARRAY 0x1818
#define D3DPUSH_NOINCREMENT_FLAG 0x40000000

/* ---- the device object and its state tables ---- */

#ifdef __cplusplus
extern "C" {
#endif

/* the device: the game reads its push pointer +0, the push limit +4 and
   its flag word +8 as dwords (immediate_primitive_end, immediate_draw_line_strip), and casts
   it to its own view of the device (push_buffer_reserve); kept untyped here,
   since game files declare that view differently */
extern PORT_ADDRESS(void *) D3D__pDevice;

/* the state tables' sizes, so that the port's definitions and any
   stand-in for them have one size: room for every render state the game
   names (the highest is D3DRS_DXT1NOISEENABLE, 0x9f; 0x100 is the port's
   own round figure), and the four texture stages the game sets textures on
   (texture_stages_apply_all loops over stages 0 to 3) */
#define PORT_RENDER_STATE_COUNT 0x100
#define PORT_TEXTURE_STAGES 4

/* the render state table: a dword per state, indexed by the render state
   (sprite_set_default_states clears D3DRS_ALPHATESTENABLE's at +0xf0) */
extern DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];

/* the texture state table: a row of 32 dwords per stage (sprite_set_default_states
   clears stage 0's D3DTSS_COLORSIGN at +0x28 and D3DTSS_ALPHAKILL's at +0x2c;
   the highest texture state the game names is D3DTSS_COLORKEYCOLOR, 0x1e) */
extern DWORD D3D__TextureState[PORT_TEXTURE_STAGES][32];

/* the dirty flags: stage 0's texture state is bit 0 (sprite_set_default_states ORs 1
   in for it) */
extern DWORD D3D__DirtyFlags;
#define D3DDIRTYFLAG_TEXTURE_STATE_0 0x1

/* The method words that D3DDevice_SetRenderState_Simple takes to name a
   render state, indexed by the render state. The game's build folds
   D3DRS_ALPHATESTENABLE's entry (sprite_set_default_states passes
   0x40300). The port chooses the other entries (graphics_state.c). */
extern DWORD const D3DSIMPLERENDERSTATEENCODE[PORT_RENDER_STATE_COUNT];

#ifdef __cplusplus
}
#endif

/* ---- values ---- */

/* the depth buffer's w mode: render_device_initialize sets the z enable to 2 */
#define D3DZB_USEW 2

/* the shader constant mode: render_device_initialize passes 0x11 for the two
   together, the only use; the split between the two bits is the port's
   own */
#define D3DSCM_192CONSTANTS 0x1
#define D3DSCM_NORESERVEDCONSTANTS 0x10

/* the depth clip planes: the call is inline (depth_range_apply_parameters stores the
   near and far planes at the device's +0x1c10 and +0x1c14 and sets bit 1
   of its +0x1c18 word), so the flag's value is folded away; the port uses
   that bit's value, 2 */
#define D3DSDCP_SET_VERTEXPROGRAM_PLANES 0x2

/* a push buffer callback: the game's is a cdecl function taking the
   context word (exposure_histogram_read_back). The type says __cdecl
   since the port's x86 clang build defaults to fastcall */
typedef void (__cdecl *D3DCALLBACK)(DWORD context);

/* The inline insert in exposure_update writes the function and context
   at method 0x1d8c, then two fixed method words. The only caller uses
   reset mode, which skips the insert. The kind is folded away, so the
   port chooses its value */
typedef enum port_d3dcallbacktype
{
	D3DCALLBACK_WRITE = 1
} port_d3dcallbacktype;

/* what the vertical blank callback gets: how many blanks there were, and how
   many swaps the device completed, which is the only word the game reads
   (render_device_count_vblanks compares it with the one it saw last) */
typedef struct port_d3dvblankdata
{
	DWORD port_vblanks;
	DWORD port_swaps;
} D3DVBLANKDATA;

/* a C call: the game's main_vblank_callback is __cdecl (main_frame_timing.cpp) */
typedef void (__cdecl *port_d3dvblankcallback)(D3DVBLANKDATA *data);

/* the vertex shader input descriptions: the game passes its own buffers
   to the calls below, cast to these types. It reads the stream entries
   through its own type. */
typedef struct port_d3dvertexattributeformat D3DVERTEXATTRIBUTEFORMAT;
typedef struct port_d3dstream_input D3DSTREAM_INPUT;

#ifdef __cplusplus
extern "C" {
#endif

/* MakeSpace returns room for at least one segment of push buffer words.
   Direct3D_SetPushBufferSize sets the segment size. After MakeSpace,
   immediate_primitive_end and immediate_draw_line_strip write their words
   and set the device's push pointer to the word just past the last one.
   BeginPush returns room for count words. Write the words there and pass
   EndPush the pointer just past the last word written. EndPush runs or
   queues the completed block.
   Both MakeSpace and BeginPush return NULL if there is no device or no memory.
   SelectVertexShaderDirect and SetVertexShaderInputDirect keep the address
   of the attribute table. It must stay valid while draws read it.
   The game compiles these four calls out of line with the argument
   counts shown here. */
DWORD *WINAPI D3DDevice_MakeSpace(void);
DWORD *WINAPI D3DDevice_BeginPush(DWORD count);
void WINAPI D3DDevice_SetRenderState_Simple(DWORD method, DWORD value);
void WINAPI D3DDevice_SelectVertexShaderDirect(D3DVERTEXATTRIBUTEFORMAT *attributes, DWORD address);

/* inline in the game's build */
/* Sizes are in bytes. A zero segment size keeps the old segment size.
   BeginPush counts 4-byte words. render_device_initialize passes
   0x100000 and 0x8000.
   The next device uses the buffer size. push_buffer_reserve reads the
   segment size from D3D::CDevice::m_PushSegmentSize. */
void WINAPI Direct3D_SetPushBufferSize(DWORD size, DWORD segment_size);
void WINAPI D3DDevice_EndPush(DWORD *push);
void WINAPI D3DDevice_InsertCallback(port_d3dcallbacktype type, D3DCALLBACK callback, DWORD context);
void WINAPI D3DDevice_SetVerticalBlankCallback(port_d3dvblankcallback callback);
void WINAPI D3DDevice_SetDepthClipPlanes(float near_plane, float far_plane, DWORD flags);
void WINAPI D3DDevice_SetIndices(struct D3DResource *indices, UINT base);
void WINAPI D3DDevice_SetVertexShaderInputDirect(D3DVERTEXATTRIBUTEFORMAT *attributes, UINT stream_count,
	D3DSTREAM_INPUT *streams);

#ifdef __cplusplus
}
#endif

#endif
